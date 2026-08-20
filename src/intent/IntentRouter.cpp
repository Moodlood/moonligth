#include "IntentRouter.h"
#include <iostream>
#include <windows.h>
#include <algorithm>

// ─── Registry ────────────────────────────────────────────────────────────────

std::unordered_map<std::string, IntentHandler>& IntentRouter::getRegistry() {
    static std::unordered_map<std::string, IntentHandler> registry;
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
                                            moonlight::ocr::OcrEngine* ocr) -> bool {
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
                                          moonlight::ocr::OcrEngine* ocr) -> bool {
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
                                       moonlight::ocr::OcrEngine* ocr) -> bool {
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
}

// ─── Router ─────────────────────────────────────────────────────────────────

bool IntentRouter::route(const std::string& intent, const std::string& target, 
                          const std::unordered_map<std::string, std::string>& parameters, 
                          moonlight::ocr::OcrEngine* ocrEngine) {
    std::cout << "[IntentRouter] Received Intent: '" << intent << "' Target: '" << target << "'" << std::endl;

    std::string lowerIntent = intent;
    std::transform(lowerIntent.begin(), lowerIntent.end(), lowerIntent.begin(), ::tolower);

    auto& registry = getRegistry();
    auto it = registry.find(lowerIntent);
    if (it != registry.end()) {
        return it->second(target, parameters, ocrEngine);
    }

    std::cerr << "[IntentRouter] Unknown intent: '" << intent << "'" << std::endl;
    return false;
}
