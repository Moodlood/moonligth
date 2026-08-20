#pragma once

#include <string>
#include <functional>
#include <unordered_map>
#include <vector>

#include "../ocr/OcrEngine.h"

using IntentHandler = std::function<bool(const std::string& target, 
                                          const std::unordered_map<std::string, std::string>& parameters,
                                          moonlight::ocr::OcrEngine* ocrEngine)>;

class IntentRouter {
public:
    // Register a handler for a specific intent type
    static void registerHandler(const std::string& intentType, IntentHandler handler);
    
    // Route an intent to its registered handler
    static bool route(const std::string& intent, const std::string& target, 
                      const std::unordered_map<std::string, std::string>& parameters = {}, 
                      moonlight::ocr::OcrEngine* ocrEngine = nullptr);
    
    // Initialize built-in handlers (open_application, system_control, read_screen)
    static void initBuiltinHandlers();

    // Get list of registered intent types (useful for plugins)
    static std::vector<std::string> getRegisteredIntents();

private:
    static std::unordered_map<std::string, IntentHandler>& getRegistry();
};
