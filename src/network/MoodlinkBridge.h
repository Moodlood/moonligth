#pragma once

#include <string>
#include <thread>
#include <atomic>
#include <mutex>

namespace httplib {
    class Server;
    namespace ws { class WebSocket; }
}

namespace moonlight {
namespace ui { class OverlayRenderer; }
namespace db { class ContextManager; }
namespace network {

class MoodlinkBridge {
public:
    MoodlinkBridge(int port, ui::OverlayRenderer* overlay, db::ContextManager* context);
    ~MoodlinkBridge();

    bool start();
    void stop();

    // Send a JSON command to the connected mobile app (e.g. {"action": "send_sms", "target": "John", "message": "hello"})
    bool sendCommand(const std::string& jsonPayload);

private:
    void listenerThreadFunc();

    int port_;
    std::atomic<bool> running_{false};
    std::thread listenerThread_;
    
    httplib::Server* server_ = nullptr;
    
    std::mutex ws_mutex_;
    httplib::ws::WebSocket* active_ws_ = nullptr;

    ui::OverlayRenderer* overlay_;
    db::ContextManager* context_;
};

} // namespace network
} // namespace moonlight
