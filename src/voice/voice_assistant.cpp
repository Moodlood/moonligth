#include "voice_assistant.h"
#include "db/ContextManager.h"
#include "ocr/OcrEngine.h"
#include "network/MoodlinkBridge.h"
#include <iostream>
#include <thread>
#include <vector>
#include <mutex>
#include <atomic>
#include <algorithm>
#include <cctype>
#include <condition_variable>
#include <functional>
#include <queue>
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "json.hpp"
#include "whisper.h"
#include "../intent/IntentRouter.h"
#include "../llm/LlmEngine.h"

using json = nlohmann::json;

// ─── Audio capture state ─────────────────────────────────────────────────────
static ma_device g_device;
static struct whisper_context* g_ctx = nullptr;
static std::vector<float> g_pcmf32;
static std::mutex g_audioMutex;
static bool g_isRecording = false;
static int g_whisperThreads = 2;

static std::atomic<bool> g_isAssistantBusy{false};
static std::atomic<bool> g_speechDetected{false};
static std::atomic<int> g_silenceSamples{0};
static const float VAD_THRESHOLD = 0.04f;

// ─── Worker thread ─────────────────────────────────────────────────────────────
static std::thread g_workerThread;
static std::mutex g_workMutex;
static std::condition_variable g_workCV;
static std::queue<std::function<void()>> g_workQueue;
static std::atomic<bool> g_workerRunning{false};

static void workerThreadFunc() {
    while (g_workerRunning) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(g_workMutex);
            g_workCV.wait(lock, [] { return !g_workQueue.empty() || !g_workerRunning; });
            if (!g_workerRunning && g_workQueue.empty()) break;
            task = std::move(g_workQueue.front());
            g_workQueue.pop();
        }
        if (task) {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            task();
        }
    }
}

static void enqueueWork(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(g_workMutex);
        g_workQueue.push(std::move(task));
    }
    g_workCV.notify_one();
}

// ─── Native LLM Engine ──────────────────────────────────────────────────────
static LlmEngine g_llmEngine;
static moonlight::db::ContextManager* g_contextManager = nullptr;
static moonlight::ocr::OcrEngine* g_ocrEngine = nullptr;
static moonlight::network::MoodlinkBridge* g_moodlinkBridge = nullptr;

void setContextManager(moonlight::db::ContextManager* db) {
    g_contextManager = db;
}

void setOcrEngine(moonlight::ocr::OcrEngine* ocr) {
    g_ocrEngine = ocr;
}

void setMoodlinkBridge(moonlight::network::MoodlinkBridge* bridge) {
    g_moodlinkBridge = bridge;
}

static const std::string SYSTEM_PROMPT = 
    "You are Moonlight, a concise and smart PC assistant. Always reply in JSON.\n"
    "Format: {\"action\":\"reply\",\"reply\":\"your answer\"} for questions.\n"
    "Format: {\"action\":\"intent\",\"intent\":\"open_application\",\"target\":\"app_name\",\"parameters\":{}} to open apps.\n"
    "Format: {\"action\":\"intent\",\"intent\":\"system_control\",\"target\":\"setting\",\"parameters\":{\"state\":\"value\"}} for system control.\n"
    "Only use intent types: open_application, system_control. For everything else, use reply.\n"
    "Keep replies to 1-2 sentences.\n"
    "User: How are you? -> {\"action\":\"reply\",\"reply\":\"I'm doing great!\"}\n"
    "User: Open Chrome -> {\"action\":\"intent\",\"intent\":\"open_application\",\"target\":\"chrome\",\"parameters\":{}}\n"
    "User: Mute volume -> {\"action\":\"intent\",\"intent\":\"system_control\",\"target\":\"volume\",\"parameters\":{\"state\":\"mute\"}}";

// ─── TTS via Windows SAPI (fixes #2 COM init/uninit) ────────────────────────
#include <objbase.h>
#include <initguid.h>
#include <sapi.h>

// RAII COM initializer
struct ComGuard {
    HRESULT hr;
    ComGuard() {
        hr = ::CoInitializeEx(NULL, COINIT_MULTITHREADED);
        if (hr == RPC_E_CHANGED_MODE) {
            // Already initialized in STA mode — that's fine, don't uninit
            hr = S_FALSE;
        }
    }
    ~ComGuard() {
        if (SUCCEEDED(hr)) {
            ::CoUninitialize();
        }
    }
};

void speakText(const std::string& text) {
    ComGuard com;
    ISpVoice* pVoice = NULL;
    HRESULT hr = CoCreateInstance(CLSID_SpVoice, NULL, CLSCTX_ALL, IID_ISpVoice, (void**)&pVoice);
    if (SUCCEEDED(hr)) {
        int wchars_num = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, NULL, 0);
        std::wstring wstr(wchars_num, 0);
        MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wstr[0], wchars_num);
        
        pVoice->Speak(wstr.c_str(), SPF_DEFAULT, NULL);
        pVoice->Release();
    }
}

void speakProactive(const std::string& text) {
    // Async: enqueue to worker thread so TTS doesn't block the main loop
    std::string textCopy = text;
    enqueueWork([textCopy]() {
        if (g_contextManager) {
            g_contextManager->addConversation("assistant", textCopy);
        }
        speakText(textCopy);
    });
}

// ─── Output post-processing (clean LLM garbage) ────────────────────────────
static std::string cleanLlmOutput(const std::string& raw) {
    std::string output = raw;
    
    // 1. Truncate at the first complete JSON object
    size_t braceStart = output.find('{');
    if (braceStart != std::string::npos) {
        int depth = 0;
        size_t jsonEnd = std::string::npos;
        for (size_t i = braceStart; i < output.size(); ++i) {
            if (output[i] == '{') depth++;
            else if (output[i] == '}') {
                depth--;
                if (depth == 0) {
                    jsonEnd = i;
                    break;
                }
            }
        }
        if (jsonEnd != std::string::npos) {
            output = output.substr(braceStart, jsonEnd - braceStart + 1);
        }
    }
    
    // 2. Strip repetition — if a phrase repeats, keep only the first occurrence
    if (output.size() > 60) {
        size_t half = output.size() / 2;
        std::string firstHalf = output.substr(0, half);
        std::string secondHalf = output.substr(half);
        // Check if the second half starts with a repeat of the beginning
        if (secondHalf.find(firstHalf.substr(0, std::min((size_t)30, firstHalf.size()))) != std::string::npos) {
            output = firstHalf;
        }
    }
    
    // 3. Hard cap: if output exceeds 500 chars, something went wrong
    if (output.size() > 500) {
        output = output.substr(0, 500);
    }
    
    return output;
}

// ─── Robust JSON response parser (fixes #8) ─────────────────────────────────
static bool tryParseJsonResponse(const std::string& responseContent) {
    // Strategy 1: Find the outermost { } pair
    size_t start = responseContent.find("{");
    size_t end = responseContent.rfind("}");
    
    if (start == std::string::npos || end == std::string::npos || end <= start) {
        return false;
    }

    std::string jsonStr = responseContent.substr(start, end - start + 1);
    
    try {
        json cmdJson = json::parse(jsonStr);
        
        // Handle reply action
        if (cmdJson.contains("reply")) {
            std::string replyText = cmdJson["reply"];
            std::cout << "[Voice] Assistant: " << replyText << std::endl;
            speakText(replyText);
            
            // Store conversation in DB if available
            if (g_contextManager) {
                g_contextManager->addConversation("assistant", replyText);
            }
            return true;
        }
        
        // Handle intent action
        if (cmdJson.contains("action") && cmdJson["action"] == "intent") {
            std::string intent = cmdJson.value("intent", "");
            std::string target = cmdJson.value("target", "");
            
            std::unordered_map<std::string, std::string> params;
            if (cmdJson.contains("parameters") && cmdJson["parameters"].is_object()) {
                for (auto& el : cmdJson["parameters"].items()) {
                    if (el.value().is_string()) params[el.key()] = el.value();
                    else if (el.value().is_boolean()) params[el.key()] = el.value() ? "true" : "false";
                    else if (el.value().is_number()) params[el.key()] = std::to_string(el.value().get<double>());
                }
            }
            
            bool success = IntentRouter::route(intent, target, params, g_ocrEngine, g_moodlinkBridge, g_contextManager);
            if (!success) {
                std::string errMsg = "I cannot open or execute " + target + ". It is not in my allowed list.";
                speakText(errMsg);
            }
            return true;
        }
        
        // Reject raw command format for safety
        if (cmdJson.contains("command")) {
            std::cout << "[Voice] Warning: LLM generated raw command. Rejecting for safety." << std::endl;
            speakText("For security reasons, I am not allowed to execute raw commands.");
            return true;
        }
    } catch (const json::parse_error&) {
        // Strategy 2: Try to extract a reply from malformed JSON
        // Look for "reply" : "..." pattern even in broken JSON
        size_t replyPos = responseContent.find("\"reply\"");
        if (replyPos != std::string::npos) {
            size_t colonPos = responseContent.find(":", replyPos + 7);
            size_t quoteStart = responseContent.find("\"", colonPos + 1);
            size_t quoteEnd = responseContent.find("\"", quoteStart + 1);
            if (quoteStart != std::string::npos && quoteEnd != std::string::npos && quoteEnd > quoteStart) {
                std::string extracted = responseContent.substr(quoteStart + 1, quoteEnd - quoteStart - 1);
                std::cout << "[Voice] Extracted reply from malformed JSON: " << extracted << std::endl;
                speakText(extracted);
                return true;
            }
        }
    } catch (...) {
        // Fall through to raw text
    }
    
    return false;
}

// ─── Native LLM call ────────────────────────────────────────────────────────
static void callLlm(std::string promptText) {
    g_isAssistantBusy = true;
    std::cout << "[Voice] Calling native LLM with: " << promptText << std::endl;
    std::string sysPrompt = SYSTEM_PROMPT;
    if (g_contextManager) {
        std::string mem = g_contextManager->getAllContextAsString();
        if (!mem.empty()) {
            sysPrompt += "\nContext: " + mem;
        }
        // Add recent conversation context (compact, limited to 2 turns)
        std::string recentConvos = g_contextManager->getRecentConversationsAsString(4);
        if (!recentConvos.empty()) {
            sysPrompt += "\n" + recentConvos;
        }
    }

    // Store user message in conversation history
    if (g_contextManager) {
        g_contextManager->addConversation("user", promptText);
    }

    std::string responseContent = g_llmEngine.chat(promptText, sysPrompt);
    if (responseContent.empty()) {
        std::cerr << "[Voice] LLM returned empty response." << std::endl;
        g_isAssistantBusy = false;
        return;
    }
    
    std::cout << "[Voice] Raw LLM output: " << responseContent << std::endl;
    
    // Clean LLM output before parsing (strip garbage, repetitions, truncate)
    std::string cleaned = cleanLlmOutput(responseContent);
    if (cleaned != responseContent) {
        std::cout << "[Voice] Cleaned LLM output: " << cleaned << std::endl;
    }
    
    // Try structured JSON parsing first, fall back to raw speech
    if (!tryParseJsonResponse(cleaned)) {
        if (!cleaned.empty()) {
            speakText(cleaned);
        }
    }

    g_isAssistantBusy = false;
}

bool isSentenceFinished() {
    return g_speechDetected && (g_silenceSamples > 32000);
}

bool isAssistantBusy() {
    return g_isAssistantBusy.load();
}

void resetSilenceData() {
    g_speechDetected = false;
    g_silenceSamples = 0;
}

static void data_callback(ma_device* pDevice, void* pOutput, const void* pInput, ma_uint32 frameCount) {
    if (g_isRecording) {
        const float* pInputF32 = (const float*)pInput;
        std::lock_guard<std::mutex> lock(g_audioMutex);
        for (ma_uint32 i = 0; i < frameCount; ++i) {
            float sample = pInputF32[i];
            g_pcmf32.push_back(sample);
            if (std::abs(sample) > VAD_THRESHOLD) {
                g_speechDetected = true;
                g_silenceSamples = 0;
            } else {
                if (g_speechDetected) g_silenceSamples++;
            }
        }
    }
}

bool initVoiceAssistant(const std::string& whisperModelPath,
                        const std::string& llmModelPath,
                        int whisperThreads,
                        int llmThreads,
                        bool useGpu) {
    g_whisperThreads = whisperThreads;

    // ── Initialize Whisper (Speech-to-Text) ──────────────────────────────
    struct whisper_context_params cparams = whisper_context_default_params();
    cparams.use_gpu = useGpu;
    g_ctx = whisper_init_from_file_with_params(whisperModelPath.c_str(), cparams);
    if (!g_ctx) {
        std::cerr << "Failed to init whisper." << std::endl;
        return false;
    }

    // ── Initialize native LLM engine ─────────────────────────────────────
    if (!g_llmEngine.initialize(llmModelPath, llmThreads, useGpu)) {
        std::cerr << "[Voice] Failed to init LLM engine." << std::endl;
        return false;
    }

    // ── Start worker thread ──────────────────────────────────────────────
    g_workerRunning = true;
    g_workerThread = std::thread(workerThreadFunc);

    // ── Initialize audio capture ─────────────────────────────────────────
    ma_device_config deviceConfig = ma_device_config_init(ma_device_type_capture);
    deviceConfig.capture.format = ma_format_f32;
    deviceConfig.capture.channels = 1;
    deviceConfig.sampleRate = 16000;
    deviceConfig.dataCallback = data_callback;

    if (ma_device_init(NULL, &deviceConfig, &g_device) != MA_SUCCESS) {
        std::cerr << "Failed to init miniaudio." << std::endl;
        return false;
    }
    ma_device_start(&g_device);
    return true;
}

void setVoiceRecording(bool record) {
    if (record == g_isRecording) return;
    
    if (record) {
        resetSilenceData();
        std::lock_guard<std::mutex> lock(g_audioMutex);
        g_pcmf32.clear();
        g_isRecording = true;
        std::cout << "[Voice] Recording started..." << std::endl;
    } else {
        g_isRecording = false;
        std::cout << "[Voice] Recording stopped. Processing..." << std::endl;
        
        std::vector<float> pcmCopy;
        {
            std::lock_guard<std::mutex> lock(g_audioMutex);
            pcmCopy = g_pcmf32;
        }
        
        if (pcmCopy.size() < 16000) {
            std::cout << "[Voice] Audio too short." << std::endl;
            return;
        }

        // ── Trim trailing silence so whisper doesn't process dead air ─────
        {
            int silenceCount = 0;
            for (int i = (int)pcmCopy.size() - 1; i >= 0; --i) {
                if (std::abs(pcmCopy[i]) < VAD_THRESHOLD) {
                    silenceCount++;
                } else {
                    break;
                }
            }
            int keepSilence = std::min(silenceCount, 4800);
            int trimCount = silenceCount - keepSilence;
            if (trimCount > 0) {
                pcmCopy.resize(pcmCopy.size() - trimCount);
            }
        }

        // Cap to max 8 seconds
        if (pcmCopy.size() > 128000) {
            pcmCopy.resize(128000);
        }

        std::cout << "[Voice] Audio trimmed to " << (pcmCopy.size() / 16000.0f) << "s" << std::endl;

        // Guard against overlapping whisper jobs
        if (g_isAssistantBusy) {
            std::cout << "[Voice] Already processing, skipping." << std::endl;
            return;
        }

        g_isAssistantBusy = true;
        enqueueWork([pcmCopy = std::move(pcmCopy)]() {
            whisper_full_params wparams = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
            wparams.n_threads = g_whisperThreads;
            wparams.language = "en";
            wparams.print_progress = false;
            wparams.print_special = false;
            wparams.print_realtime = false;
            wparams.print_timestamps = false;
            wparams.no_context = true;
            wparams.single_segment = true;
            wparams.audio_ctx = 768;
            
            if (whisper_full(g_ctx, wparams, pcmCopy.data(), pcmCopy.size()) != 0) {
                std::cerr << "[Voice] failed to process audio" << std::endl;
                g_isAssistantBusy = false;
                return;
            }

            int n_segments = whisper_full_n_segments(g_ctx);
            std::string text = "";
            for (int i = 0; i < n_segments; ++i) {
                text += whisper_full_get_segment_text(g_ctx, i);
            }
            std::cout << "[Voice] Recognized: " << text << std::endl;

            // Hallucination filter
            std::string lowerText = text;
            std::transform(lowerText.begin(), lowerText.end(), lowerText.begin(), ::tolower);
            
            bool isHallucination = (lowerText.find("(wind") != std::string::npos) ||
                                   (lowerText.find("[blank") != std::string::npos) ||
                                   (lowerText.find("thank you.") != std::string::npos) ||
                                   (lowerText.find("thanks for watching") != std::string::npos) ||
                                   (lowerText.find("subscribe") != std::string::npos) ||
                                   (lowerText.find("(tense music)") != std::string::npos) ||
                                   (lowerText.find("(dramatic music)") != std::string::npos) ||
                                   (lowerText.find("(music)") != std::string::npos) ||
                                   (lowerText.find("(coughing)") != std::string::npos) ||
                                   (lowerText.find("(laughing)") != std::string::npos) ||
                                   (lowerText.find("(sighing)") != std::string::npos) ||
                                   (lowerText.find("(applause)") != std::string::npos) ||
                                   (lowerText.find("[blank_audio]") != std::string::npos) ||
                                   (lowerText.find("you") == 0 && lowerText.length() < 8) ||
                                   (text.length() < 3);

            if (!isHallucination) {
                callLlm(text);
            } else {
                std::cout << "[Voice] Ignored background noise / hallucination." << std::endl;
                g_isAssistantBusy = false;
            }
        });
    }
}

void cleanupVoiceAssistant() {
    // Stop audio capture first
    ma_device_uninit(&g_device);

    // Signal worker thread to stop and wait for it
    g_workerRunning = false;
    g_workCV.notify_all();
    if (g_workerThread.joinable()) {
        g_workerThread.join();
    }

    // Now safe to free resources
    if (g_ctx) {
        whisper_free(g_ctx);
        g_ctx = nullptr;
    }
    g_llmEngine.shutdown();
}
