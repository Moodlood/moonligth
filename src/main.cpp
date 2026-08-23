#include <iostream>
#include <cmath>
#include <iostream>
#include <chrono>
#include <thread>
#include <windows.h>
#include <psapi.h>
#include <atomic>
#include <fstream>

#include "opencv2/opencv.hpp"
#include "voice/voice_assistant.h"
#include "input/WindowsInputController.h"
#include "vision/VisionEngine.h"
#include "gesture/GestureEngine.h"
#include "ui/OverlayRenderer.h"
#include "plugin/LuaEngine.h"
#include "db/ContextManager.h"
#include "ocr/OcrEngine.h"
#include "utils/Profiler.h"
#include "utils/HardwareDetector.h"
#include "utils/ModelDownloader.h"
#include "json.hpp"

// ─── Global State for Shutdown ──────────────────────────────────────────────
static std::atomic<bool> g_running{true};

BOOL WINAPI ConsoleCtrlHandler(DWORD dwCtrlType) {
    if (dwCtrlType == CTRL_C_EVENT || dwCtrlType == CTRL_CLOSE_EVENT) {
        std::cout << "\n[Main] Shutdown signal received. Cleaning up..." << std::endl;
        g_running = false;
        return TRUE;
    }
    return FALSE;
}

// ─── Configuration Variables ──────────────────────────────────────────────────
static int g_camWidth = 640;
static int g_camHeight = 480;
static float g_touchpadMarginX = 0.2f; 
static float g_touchpadMarginY = 0.2f; 
static std::string g_whisperModel = "ggml-tiny.en.bin";
static std::string g_llmModel = "smollm-135m.gguf";
static int g_idleFpsThrottle = 12;
static int g_idleTimeoutFrames = 30;
static int g_whisperThreads = 2;
static int g_llmThreads = 2;
static std::string g_backend = "auto";

void loadOrGenerateConfig(const std::string& path) {
    if (!std::filesystem::exists(path)) {
        std::cout << "[Config] config.json not found. Generating based on hardware..." << std::endl;
        moonlight::utils::SystemSpecs specs = moonlight::utils::HardwareDetector::detect();
        
        nlohmann::json newConfig = {
            {"vision", {
                {"cam_width", 640},
                {"cam_height", 480},
                {"touchpad_margin_x", 0.2},
                {"touchpad_margin_y", 0.2}
            }},
            {"voice", {
                {"whisper_model", moonlight::utils::HardwareDetector::getRecommendedWhisperModel(specs.tier)},
                {"llm_model", moonlight::utils::HardwareDetector::getRecommendedLlmModel(specs.tier)},
                {"whisper_threads", moonlight::utils::HardwareDetector::getOptimalVoiceThreads(specs.tier)},
                {"llm_threads", moonlight::utils::HardwareDetector::getOptimalLlmThreads(specs.tier)}
            }},
            {"performance", {
                {"idle_fps_throttle", moonlight::utils::HardwareDetector::getOptimalIdleFpsThrottle(specs.tier)},
                {"idle_timeout_frames", 30},
                {"backend", "auto"}
            }}
        };
        
        std::ofstream f(path);
        f << newConfig.dump(4);
        f.close();
    }

    try {
        std::ifstream f(path);
        if (f.is_open()) {
            nlohmann::json config = nlohmann::json::parse(f);
            if (config.contains("vision")) {
                g_camWidth = config["vision"].value("cam_width", g_camWidth);
                g_camHeight = config["vision"].value("cam_height", g_camHeight);
                g_touchpadMarginX = config["vision"].value("touchpad_margin_x", g_touchpadMarginX);
                g_touchpadMarginY = config["vision"].value("touchpad_margin_y", g_touchpadMarginY);
            }
            if (config.contains("voice")) {
                g_whisperModel = config["voice"].value("whisper_model", g_whisperModel);
                g_llmModel = config["voice"].value("llm_model", g_llmModel);
                g_whisperThreads = config["voice"].value("whisper_threads", g_whisperThreads);
                g_llmThreads = config["voice"].value("llm_threads", g_llmThreads);
            }
            if (config.contains("performance")) {
                g_idleFpsThrottle = config["performance"].value("idle_fps_throttle", g_idleFpsThrottle);
                g_idleTimeoutFrames = config["performance"].value("idle_timeout_frames", g_idleTimeoutFrames);
                g_backend = config["performance"].value("backend", g_backend);
            }
            std::cout << "[Config] Loaded configuration from " << path << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "[Config] Failed to load config.json: " << e.what() << ". Using defaults." << std::endl;
    }
}

enum class CalibState { INIT, HOLD_OPEN, HOLD_PINCH, DONE };

// Helper to run calibration logic
void runCalibration(CalibState& state, double timestamp, const std::vector<BoxKp3>& handResults, 
                    moonlight::ui::OverlayRenderer& overlay, moonlight::gesture::GestureEngine& gestureEngine,
                    double& calibStartTime, float& calibOpenSum, float& calibPinchSum, int& calibOpenFrames, int& calibPinchFrames) {
    if (state == CalibState::DONE) return;

    if (state == CalibState::INIT) {
        calibStartTime = timestamp;
        state = CalibState::HOLD_OPEN;
    } else if (state == CalibState::HOLD_OPEN) {
        overlay.setCalibrationText("Calibration: Hold hand OPEN (3s)");
        for (const auto& hand : handResults) {
            if (hand.points.size() >= 21) {
                std::vector<cv::Point2f> pts2d;
                for (auto& p : hand.points) pts2d.push_back(cv::Point2f(p.x, p.y));
                float handSize = std::hypot(pts2d[0].x - pts2d[9].x, pts2d[0].y - pts2d[9].y);
                calibOpenSum += handSize;
                calibOpenFrames++;
            }
        }
        if (timestamp - calibStartTime > 3.0) {
            state = CalibState::HOLD_PINCH;
            calibStartTime = timestamp;
        }
    } else if (state == CalibState::HOLD_PINCH) {
        overlay.setCalibrationText("Calibration: Hold PINCH (3s)");
        for (const auto& hand : handResults) {
            if (hand.points.size() >= 21) {
                std::vector<cv::Point2f> pts2d;
                for (auto& p : hand.points) pts2d.push_back(cv::Point2f(p.x, p.y));
                float pinchDist = std::hypot(pts2d[4].x - pts2d[8].x, pts2d[4].y - pts2d[8].y);
                calibPinchSum += pinchDist;
                calibPinchFrames++;
            }
        }
        if (timestamp - calibStartTime > 3.0) {
            state = CalibState::DONE;
            overlay.setCalibrationText("");
            if (calibOpenFrames > 0 && calibPinchFrames > 0) {
                float avgOpen = calibOpenSum / calibOpenFrames;
                float avgPinch = calibPinchSum / calibPinchFrames;
                gestureEngine.calibrate(avgOpen, avgPinch);
                overlay.pushNotification("Moonlight Ready", "Calibration complete. Spatial gestures are now active.", 5.0f);
            }
        }
    }
}

// ─── Main ────────────────────────────────────────────────────────────────────
int main(int argc, char** argv) {
    SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
    
    std::cout << "Moonlight Native Starting..." << std::endl;
    loadOrGenerateConfig("config.json");
    
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    int screenW = GetSystemMetrics(SM_CXSCREEN);
    int screenH = GetSystemMetrics(SM_CYSCREEN);
    std::cout << "[*] Screen resolution: " << screenW << "x" << screenH << std::endl;

    moonlight::ui::OverlayRenderer overlay(screenW, screenH);
    overlay.start();

    moonlight::input::WindowsInputController inputController;

    // Determine backend
    int visionBackend = (g_backend == "gpu" || g_backend == "auto") ? 1 : 0;
    bool useGpu = (g_backend == "gpu" || g_backend == "auto");

    // ─── Initialize Core Services ──────────────────────────────────────────────
    std::string visionBasePath = "../mediapipe_cmake/";
    if (std::ifstream("mediapipe_models/hand_landmarker/models/hand_landmark_full.mnn").good()) {
        visionBasePath = "mediapipe_models/";
    }
    moonlight::vision::VisionEngine visionEngine(visionBasePath, g_camWidth, g_camHeight, visionBackend);
    
    if (!visionEngine.initialize()) {
        overlay.stop();
        return -1;
    }

    moonlight::gesture::GestureEngine gestureEngine(screenW, screenH);
    
    // Auto-download models if missing
    moonlight::utils::ModelDownloader::ensureModelExists(g_whisperModel);
    moonlight::utils::ModelDownloader::ensureModelExists(g_llmModel);
    
    initVoiceAssistant("models/" + g_whisperModel, "models/" + g_llmModel, g_whisperThreads, g_llmThreads, useGpu);

    moonlight::db::ContextManager contextManager("moonlight.db");
    contextManager.initialize();
    setContextManager(&contextManager);
    
    moonlight::ocr::OcrEngine ocrEngine;
    ocrEngine.initialize();
    setOcrEngine(&ocrEngine);

    moonlight::plugin::LuaEngine luaEngine(&overlay, &gestureEngine, &contextManager);
    luaEngine.initialize();
    
    // Load default plugin if it exists (backward compatibility)
    luaEngine.loadPlugin("plugin.lua");
    // Auto-discover plugins from the plugins/ folder
    luaEngine.loadPluginsFromFolder("plugins");

    auto t_start = std::chrono::high_resolution_clock::now();
    int frames = 0;
    float fps = 0.0f;

    HWND targetedWindow = NULL;
    cv::Point2f dragStart;
    bool isDrawing = false;

    bool isConversationMode = false;
    bool isVoiceRecording = false;

    CalibState calibState = CalibState::INIT;
    double calibStartTime = 0;
    float calibOpenSum = 0.0f;
    float calibPinchSum = 0.0f;
    int calibOpenFrames = 0;
    int calibPinchFrames = 0;

    cv::Mat frame;
    std::vector<BoxKp3> handResults;

    // Adaptive frame rate: slow down when idle to save CPU
    int idleFrameCount = 0;
    const int IDLE_THRESHOLD = g_idleTimeoutFrames;
    const int IDLE_WAIT_MS = 1000 / (g_idleFpsThrottle > 0 ? g_idleFpsThrottle : 1);
    const int ACTIVE_WAIT_MS = 1;

    cv::namedWindow("Moonlight", cv::WINDOW_AUTOSIZE);

    while (g_running) {
        moonlight::utils::ScopedTimer mainLoopTimer("MainLoop_Total");
        
        auto vision_start = std::chrono::high_resolution_clock::now();
        bool skipInference = isVoiceRecording || isAssistantBusy();
        if (!visionEngine.processNextFrame(frame, handResults, skipInference)) {
            break;
        }
        auto vision_end = std::chrono::high_resolution_clock::now();
        float visionLatencyMs = std::chrono::duration<float, std::milli>(vision_end - vision_start).count();

        if (frame.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        
        double timestamp = std::chrono::duration<double>(std::chrono::high_resolution_clock::now().time_since_epoch()).count();
        
        if (calibState != CalibState::DONE) {
            runCalibration(calibState, timestamp, handResults, overlay, gestureEngine, 
                           calibStartTime, calibOpenSum, calibPinchSum, calibOpenFrames, calibPinchFrames);
            cv::imshow("Moonlight", frame);
            if (cv::waitKey(1) == 27) break;
            continue;
        }

        // --- Hand Tracking Box ---
        cv::rectangle(frame, 
            cv::Point(g_camWidth * g_touchpadMarginX, g_camHeight * g_touchpadMarginY),
            cv::Point(g_camWidth * (1 - g_touchpadMarginX), g_camHeight * (1 - g_touchpadMarginY)),
            cv::Scalar(255, 255, 255, 100), 2);

        cv::Point2f laserPos;
        bool rightHandFound;
        bool isLaser = false;
        bool toggleConversation = false;
        {
            moonlight::utils::ScopedTimer gestureTimer("GestureEngine_Process");
            rightHandFound = gestureEngine.processHands(handResults, timestamp, inputController, laserPos, isLaser, toggleConversation);
        }

        // Track idle state for adaptive throttling
        if (!handResults.empty()) {
            idleFrameCount = 0;
        } else {
            idleFrameCount++;
        }

        {
            moonlight::utils::ScopedTimer luaTimer("LuaEngine_Update");
            overlay.clearLuaDraws();
            luaEngine.update(timestamp);
        }

        // --- Voice Assistant Toggle Logic ---
        if (rightHandFound && isLaser) {
            overlay.setLaser(true, laserPos);

            if (gestureEngine.getRightState() == moonlight::gesture::GestureState::LEFT_CLICK) {
                if (!isDrawing) {
                    isDrawing = true;
                    dragStart = laserPos;
                    HWND hwndUnder = WindowFromPoint(POINT{(long)laserPos.x, (long)laserPos.y});
                    targetedWindow = GetAncestor(hwndUnder, GA_ROOT);
                }
                overlay.setDrawing(true, dragStart, laserPos);
            } else {
                if (isDrawing) {
                    isDrawing = false;
                    cv::Rect rect = overlay.getDrawnRect();
                    overlay.setDrawing(false);

                    if (rect.width > 100 && rect.height > 100 && targetedWindow != NULL) {
                        ShowWindow(targetedWindow, SW_RESTORE);
                        SetWindowPos(targetedWindow, HWND_TOP, rect.x, rect.y, rect.width, rect.height, SWP_SHOWWINDOW);
                    }
                }
            }
        } else {
            overlay.setLaser(false);
            if (isDrawing) {
                isDrawing = false;
                overlay.setDrawing(false);
            }
        }

        if (toggleConversation) {
            isConversationMode = !isConversationMode;
            setVoiceRecording(isConversationMode);
            isVoiceRecording = isConversationMode;
        }

        // --- Conversation Loop ---
        if (isConversationMode) {
            if (isVoiceRecording && isSentenceFinished()) {
                isVoiceRecording = false;
                setVoiceRecording(false);
            } else if (!isVoiceRecording && !isAssistantBusy()) {
                isVoiceRecording = true;
                setVoiceRecording(true);
            }
        }

        // FPS Calculation
        frames++;
        auto t_now = std::chrono::high_resolution_clock::now();
        std::chrono::duration<float> elapsed = t_now - t_start;
        if (elapsed.count() > 1.0f) {
            fps = frames / elapsed.count();
            frames = 0;
            t_start = t_now;
        }
        
        // State strings for Telemetry
        auto rs = gestureEngine.getRightState();
        std::string rightStr = "RIGHT: IDLE";
        if (rs == moonlight::gesture::GestureState::MOVE) rightStr = isLaser ? "RIGHT: LASER" : "RIGHT: MOVE";
        else if (rs == moonlight::gesture::GestureState::LEFT_CLICK) rightStr = isLaser ? "RIGHT: DRAWING" : "RIGHT: LEFT CLICK";
        else if (rs == moonlight::gesture::GestureState::RIGHT_CLICK) rightStr = "RIGHT: RIGHT CLICK";
        else if (rs == moonlight::gesture::GestureState::DRAG) rightStr = gestureEngine.getDragHoldCounter() <= 10 ? "RIGHT: PINCH" : "RIGHT: DRAG";
        if (gestureEngine.isDragging()) rightStr += " (DRAGGING)";

        auto ls = gestureEngine.getLeftState();
        std::string leftStr = "LEFT: IDLE";
        if (ls == moonlight::gesture::GestureState::MEDIA) leftStr = "LEFT: MEDIA";
        else if (ls == moonlight::gesture::GestureState::VOLUME) leftStr = "LEFT: VOLUME";
        else if (ls == moonlight::gesture::GestureState::SCROLL) leftStr = "LEFT: SCROLL";
        else if (ls == moonlight::gesture::GestureState::SWIPE) leftStr = "LEFT: SWIPE";
        
        moonlight::ui::TelemetryData tData;
        tData.fps = fps;
        tData.rightState = rightStr;
        tData.rightPinchConf = gestureEngine.getRightPinchConfidence();
        tData.leftState = leftStr;
        tData.leftPinchConf = gestureEngine.getLeftPinchConfidence();
        tData.visionLatencyMs = visionLatencyMs;
        
        // Basic RAM/CPU stats
        PROCESS_MEMORY_COUNTERS pmc;
        if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
            tData.ramUsageMB = pmc.WorkingSetSize / (1024.0f * 1024.0f);
        }
        tData.cpuUsage = 0.0f; // Advanced CPU calculation omitted for brevity
        
        std::string aiState = "IDLE";
        if (isConversationMode) {
            aiState = isVoiceRecording ? "LISTENING" : (isAssistantBusy() ? "THINKING/SPEAKING" : "PROCESSING");
        }
        tData.aiState = aiState;
        overlay.setTelemetry(tData);

        cv::imshow("Moonlight", frame);
        int waitMs = (idleFrameCount > IDLE_THRESHOLD && !isConversationMode) ? IDLE_WAIT_MS : ACTIVE_WAIT_MS;
        int key = cv::waitKey(waitMs);
        if (key == 27) break; // ESC to quit
        if (key == 123) overlay.toggleHUD(); // F12 to toggle HUD
        
        // Check if window was closed via X button (every 30 frames)
        static int winCheck = 0;
        if (++winCheck >= 30) {
            winCheck = 0;
            try {
                cv::getWindowProperty("Moonlight", cv::WND_PROP_AUTOSIZE);
            } catch (...) { break; }
        }
        
        static int dumpCheck = 0;
        if (++dumpCheck >= 300) {
            dumpCheck = 0;
            moonlight::utils::Profiler::get().dump("moonlight_perf.log");
        }
    }

    cleanupVoiceAssistant();
    overlay.stop();
    cv::destroyAllWindows();
    return 0;
}
