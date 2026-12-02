#pragma once

#include <string>
#include <functional>
#include <unordered_map>
#include <vector>

namespace moonlight {
namespace ocr { class OcrEngine; }
namespace network { class MoodlinkBridge; }
namespace db { class ContextManager; }
}

class IntentRouter {
public:
    using IntentHandler = std::function<bool(const std::string& target, 
                                             const std::unordered_map<std::string, std::string>& parameters,
                                             moonlight::ocr::OcrEngine* ocr,
                                             moonlight::network::MoodlinkBridge* bridge,
                                             moonlight::db::ContextManager* context)>;

    // Register a handler for a specific intent type
    static void registerHandler(const std::string& intentType, IntentHandler handler);
    
    // Route an intent to its registered handler
    static bool route(const std::string& intent, const std::string& target, 
                      const std::unordered_map<std::string, std::string>& parameters = {}, 
                      moonlight::ocr::OcrEngine* ocrEngine = nullptr,
                      moonlight::network::MoodlinkBridge* bridge = nullptr,
                      moonlight::db::ContextManager* context = nullptr);
    
    // Initialize built-in handlers (open_application, system_control, read_screen)
    static void initBuiltinHandlers();

    // Get list of registered intent types (useful for plugins)
    static std::vector<std::string> getRegisteredIntents();

private:
    static std::unordered_map<std::string, IntentHandler>& getRegistry();
};
