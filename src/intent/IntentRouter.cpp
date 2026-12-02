#include <winsock2.h>
#include "IntentRouter.h"
#include <iostream>
#include <windows.h>
#include <algorithm>
#include "../network/MoodlinkBridge.h"
#include "../db/ContextManager.h"
#include "../ocr/OcrEngine.h"

// ─── Registry ────────────────────────────────────────────────────────────────

std::unordered_map<std::string, IntentRouter::IntentHandler>& IntentRouter::getRegistry() {
    static std::unordered_map<std::string, IntentRouter::IntentHandler> registry;
    return registry;
}

void IntentRouter::registerHandler(const std::string& intentType, IntentHandler handler) {
    std::string lower = intentType;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    getRegistry()[lower] = std::move(handler);
    std::cout << "[IntentRouter] Registered handler: " << lower << std::endl;
}

std::vector<std::string> IntentRouter::getRegisteredIntents() {
    std::vector<std::string> intents;
    for (const auto& kv : getRegistry()) {
        intents.push_back(kv.first);
    }
    return intents;
}

// ─── Built-in Handlers ──────────────────────────────────────────────────────

void IntentRouter::initBuiltinHandlers() {
    // ── open_application ─────────────────────────────────────────────────
    registerHandler("open_application", [](const std::string& target, 
                                            const std::unordered_map<std::string, std::string>& params,
                                            moonlight::ocr::OcrEngine* ocr,
                                            moonlight::network::MoodlinkBridge* bridge,
                                            moonlight::db::ContextManager* context) -> bool {
        std::string lowerTarget = target;
        std::transform(lowerTarget.begin(), lowerTarget.end(), lowerTarget.begin(), ::tolower);

        std::unordered_map<std::string, std::string> whitelist = {
            {"calculator", "calc.exe"},
            {"calc", "calc.exe"},
            {"notepad", "notepad.exe"},
            {"browser", "https://google.com"},
            {"chrome", "chrome.exe"},
            {"edge", "msedge.exe"},
            {"youtube", "https://youtube.com"},
            {"whatsapp", "whatsapp:"},
            {"spotify", "spotify:"},
            {"settings", "ms-settings:"},
            {"pc", "explorer.exe"}
        };

        auto it = whitelist.find(lowerTarget);
        if (it != whitelist.end()) {
            std::cout << "[IntentRouter] Launching: " << it->second << std::endl;
            HINSTANCE result = ShellExecuteA(NULL, "open", it->second.c_str(), NULL, NULL, SW_SHOWNORMAL);
            if ((INT_PTR)result <= 32) {
                std::cerr << "[IntentRouter] Failed to launch: " << it->second << std::endl;
                return false;
            }
            return true;
        }
        std::cerr << "[IntentRouter] Target '" << target << "' is NOT in the whitelist." << std::endl;
        return false;
    });

    // Also register "open" and "execute" as aliases
    auto& reg = getRegistry();
    reg["open"] = reg["open_application"];
    reg["execute"] = reg["open_application"];

    // ── system_control ───────────────────────────────────────────────────
    registerHandler("system_control", [](const std::string& target,
                                          const std::unordered_map<std::string, std::string>& params,
                                          moonlight::ocr::OcrEngine* ocr,
                                          moonlight::network::MoodlinkBridge* bridge,
                                          moonlight::db::ContextManager* context) -> bool {
        std::string lowerTarget = target;
        std::transform(lowerTarget.begin(), lowerTarget.end(), lowerTarget.begin(), ::tolower);

        if (lowerTarget == "volume") {
            auto it = params.find("state");
            if (it != params.end()) {
                if (it->second == "mute" || it->second == "unmute") {
                    keybd_event(VK_VOLUME_MUTE, 0, 0, 0);
                    keybd_event(VK_VOLUME_MUTE, 0, KEYEVENTF_KEYUP, 0);
                    return true;
                }
            }
        }
        std::cerr << "[IntentRouter] System control target/state unknown: " << target << std::endl;
        return false;
    });

    // ── read_screen / ocr ────────────────────────────────────────────────
    registerHandler("read_screen", [](const std::string& target,
                                       const std::unordered_map<std::string, std::string>& params,
                                       moonlight::ocr::OcrEngine* ocr,
                                       moonlight::network::MoodlinkBridge* bridge,
                                       moonlight::db::ContextManager* context) -> bool {
        if (ocr) {
            POINT pt;
            if (GetCursorPos(&pt)) {
                int w = 400, h = 400;
                int x = pt.x - w / 2;
                int y = pt.y - h / 2;
                std::cout << "[IntentRouter] Running OCR around cursor (" << pt.x << "," << pt.y << ")" << std::endl;
                std::string text = ocr->captureAndRecognize(x, y, w, h);
                std::cout << "[OCR Result]:\n" << text << std::endl;
                return true;
            }
        }
        std::cerr << "[IntentRouter] OCR Engine not provided!" << std::endl;
        return false;
    });
    // Alias
    reg["ocr"] = reg["read_screen"];

    // ── send_sms ─────────────────────────────────────────────────────────
    registerHandler("send_sms", [](const std::string& target,
                                   const std::unordered_map<std::string, std::string>& params,
                                   moonlight::ocr::OcrEngine* ocr,
                                   moonlight::network::MoodlinkBridge* bridge,
                                   moonlight::db::ContextManager* context) -> bool {
        if (!bridge) {
            std::cerr << "[IntentRouter] Cannot send SMS. MoodlinkBridge not available." << std::endl;
            return false;
        }
        std::string msg = "";
        auto it = params.find("message");
        if (it != params.end()) msg = it->second;

        std::string payload = "{\"type\":\"send_sms\", \"target\":\"" + target + "\", \"message\":\"" + msg + "\"}";
        return bridge->sendCommand(payload);
    });

    // ── make_call ────────────────────────────────────────────────────────
    registerHandler("make_call", [](const std::string& target,
                                    const std::unordered_map<std::string, std::string>& params,
                                    moonlight::ocr::OcrEngine* ocr,
                                    moonlight::network::MoodlinkBridge* bridge,
                                    moonlight::db::ContextManager* context) -> bool {
        if (!bridge) {
            std::cerr << "[IntentRouter] Cannot make call. MoodlinkBridge not available." << std::endl;
            return false;
        }
        std::string payload = "{\"type\":\"make_call\", \"target\":\"" + target + "\"}";
        return bridge->sendCommand(payload);
    });

    // ── schedule_reminder ────────────────────────────────────────────────
    registerHandler("schedule_reminder", [](const std::string& target,
                                            const std::unordered_map<std::string, std::string>& params,
                                            moonlight::ocr::OcrEngine* ocr,
                                            moonlight::network::MoodlinkBridge* bridge,
                                            moonlight::db::ContextManager* context) -> bool {
        if (!context) return false;
        int delay_minutes = 0;
        auto it = params.find("delay_minutes");
        if (it != params.end()) {
            try { delay_minutes = std::stoi(it->second); } catch(...) {}
        }
        if (delay_minutes <= 0) delay_minutes = 5;
        
        int target_time = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count() + (delay_minutes * 60);
            
        return context->addReminder(target_time, target);
    });

    // ── fetch_info ───────────────────────────────────────────────────────
    registerHandler("fetch_info", [](const std::string& target,
                                     const std::unordered_map<std::string, std::string>& params,
                                     moonlight::ocr::OcrEngine* ocr,
                                     moonlight::network::MoodlinkBridge* bridge,
                                     moonlight::db::ContextManager* context) -> bool {
        if (!context) return false;
        std::string lowerTarget = target;
        std::transform(lowerTarget.begin(), lowerTarget.end(), lowerTarget.begin(), ::tolower);
        
        if (lowerTarget == "weather") {
            // Simple synchronous powershell fetch (blocking for a second)
            std::string cmd = "powershell -Command \"(Invoke-RestMethod -Uri 'https://wttr.in/?format=j1').current_condition[0].temp_C + 'C, ' + (Invoke-RestMethod -Uri 'https://wttr.in/?format=j1').current_condition[0].weatherDesc[0].value\" > .weather.tmp";
            system(cmd.c_str());
            
            char buffer[256];
            FILE* f = fopen(".weather.tmp", "r");
            if (f) {
                if (fgets(buffer, sizeof(buffer), f)) {
                    context->setMemory("weather_data", buffer);
                    std::cout << "[IntentRouter] Weather fetched: " << buffer << std::endl;
                }
                fclose(f);
            }
            return true;
        }
        return false;
    });
}

// ─── Router ─────────────────────────────────────────────────────────────────

bool IntentRouter::route(const std::string& intent, const std::string& target, 
                          const std::unordered_map<std::string, std::string>& parameters, 
                          moonlight::ocr::OcrEngine* ocrEngine,
                          moonlight::network::MoodlinkBridge* bridge,
                          moonlight::db::ContextManager* context) {
    std::cout << "[IntentRouter] Received Intent: '" << intent << "' Target: '" << target << "'" << std::endl;

    std::string lowerIntent = intent;
    std::transform(lowerIntent.begin(), lowerIntent.end(), lowerIntent.begin(), ::tolower);

    auto& registry = getRegistry();
    auto it = registry.find(lowerIntent);
    if (it != registry.end()) {
        return it->second(target, parameters, ocrEngine, bridge, context);
    }

    std::cerr << "[IntentRouter] Unknown intent: '" << intent << "'" << std::endl;
    return false;
}
