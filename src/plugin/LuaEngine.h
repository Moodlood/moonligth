#pragma once

#include <string>
#include <memory>
#include <sol/sol.hpp>
#include "../ui/OverlayRenderer.h"
#include "../gesture/GestureEngine.h"
#include "../db/ContextManager.h"

namespace moonlight {
namespace plugin {

class LuaEngine {
public:
    LuaEngine(ui::OverlayRenderer* overlay, gesture::GestureEngine* gesture, db::ContextManager* db);
    ~LuaEngine();

    bool initialize();
    bool loadPlugin(const std::string& scriptPath);
    void loadPluginsFromFolder(const std::string& folderPath);
    void update(double timestamp);

private:
    void bindApi();

    ui::OverlayRenderer* overlay_;
    gesture::GestureEngine* gesture_;
    db::ContextManager* db_;
    
    std::unique_ptr<sol::state> lua_;
    
    // Callbacks registered by plugins
    std::unordered_map<std::string, sol::protected_function> gestureCallbacks_;
};

} // namespace plugin
} // namespace moonlight
