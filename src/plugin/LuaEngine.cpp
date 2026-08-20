#include "LuaEngine.h"
#include <iostream>
#include <filesystem>
#include <windows.h>
#include "../voice/voice_assistant.h"
#include "../intent/IntentRouter.h"

namespace moonlight {
namespace plugin {

LuaEngine::LuaEngine(ui::OverlayRenderer* overlay, gesture::GestureEngine* gesture, db::ContextManager* db)
    : overlay_(overlay), gesture_(gesture), db_(db) {
    lua_ = std::make_unique<sol::state>();
}

LuaEngine::~LuaEngine() {}

bool LuaEngine::initialize() {
    try {
        lua_->open_libraries(sol::lib::base, sol::lib::package, sol::lib::math, sol::lib::string, sol::lib::table, sol::lib::os);
        bindApi();
        std::cout << "[Lua] Initialized Lua Engine." << std::endl;
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[Lua] Init Error: " << e.what() << std::endl;
        return false;
    }
}

void LuaEngine::bindApi() {
    auto moonlightTable = lua_->create_named_table("moonlight");
    
    moonlightTable.set_function("log", [](const std::string& msg) {
        std::cout << "[Lua Plugin] " << msg << std::endl;
    });

    moonlightTable.set_function("draw_text", [this](const std::string& text, float x, float y) {
        if (overlay_) {
            overlay_->addLuaText(text, x, y);
        }
    });

    moonlightTable.set_function("get_memory", [this](const std::string& key) -> std::string {
        if (db_) return db_->getMemory(key);
        return "";
    });

    moonlightTable.set_function("set_memory", [this](const std::string& key, const std::string& val) -> bool {
        if (db_) return db_->setMemory(key, val);
        return false;
    });

    moonlightTable.set_function("notify", [this](const std::string& title, const std::string& body) {
        if (overlay_) {
            overlay_->pushNotification(title, body);
        }
    });

    moonlightTable.set_function("speak", [](const std::string& text) {
        speakText(text);
    });

    moonlightTable.set_function("get_active_window", []() -> std::string {
        HWND hwnd = GetForegroundWindow();
        if (hwnd) {
            char title[256];
            GetWindowTextA(hwnd, title, sizeof(title));
            return std::string(title);
        }
        return "";
    });

    moonlightTable.set_function("run_intent", [](const std::string& intent, const std::string& target) -> bool {
        return IntentRouter::route(intent, target);
    });

    moonlightTable.set_function("on_gesture", [this](const std::string& gestureName, sol::protected_function callback) {
        gestureCallbacks_[gestureName] = callback;
    });
}

bool LuaEngine::loadPlugin(const std::string& scriptPath) {
    try {
        lua_->script_file(scriptPath);
        std::cout << "[Lua] Loaded plugin: " << scriptPath << std::endl;
        return true;
    } catch (const sol::error& e) {
        std::cerr << "[Lua] Script error in " << scriptPath << ": " << e.what() << std::endl;
        return false;
    }
}

void LuaEngine::loadPluginsFromFolder(const std::string& folderPath) {
    try {
        if (!std::filesystem::exists(folderPath)) {
            std::filesystem::create_directory(folderPath);
            std::cout << "[Lua] Created plugins folder: " << folderPath << std::endl;
        }
        int count = 0;
        for (const auto& entry : std::filesystem::directory_iterator(folderPath)) {
            if (entry.path().extension() == ".lua") {
                if (loadPlugin(entry.path().string())) {
                    count++;
                }
            }
        }
        std::cout << "[Lua] Loaded " << count << " plugin(s) from " << folderPath << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "[Lua] Error scanning plugins folder: " << e.what() << std::endl;
    }
}

void LuaEngine::update(double timestamp) {
    // Call global on_tick
    sol::protected_function tick = (*lua_)["on_tick"];
    if (tick.valid()) {
        auto result = tick(timestamp);
        if (!result.valid()) {
            sol::error err = result;
            std::cerr << "[Lua] tick error: " << err.what() << std::endl;
        }
    }

    // Process gesture callbacks if we have a gesture engine
    if (gesture_) {
        // Just a simple example mapping: check if right hand is swiping
        // In a full implementation, you'd track edge triggers to only fire once per gesture
        std::string currentState = "";
        auto rs = gesture_->getRightState();
        if (rs == moonlight::gesture::GestureState::SWIPE) currentState = "right_swipe";
        else if (rs == moonlight::gesture::GestureState::LEFT_CLICK) currentState = "right_click";

        if (!currentState.empty() && gestureCallbacks_.count(currentState)) {
            static std::string lastFired = "";
            static double lastFiredTime = 0;
            if (currentState != lastFired || timestamp - lastFiredTime > 1.0) {
                auto& cb = gestureCallbacks_[currentState];
                if (cb.valid()) {
                    auto result = cb();
                    if (!result.valid()) {
                        sol::error err = result;
                        std::cerr << "[Lua] callback error: " << err.what() << std::endl;
                    }
                }
                lastFired = currentState;
                lastFiredTime = timestamp;
            }
        }
    }
}

} // namespace plugin
} // namespace moonlight
