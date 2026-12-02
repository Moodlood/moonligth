#include "MoodlinkBridge.h"
#include <iostream>
#include "json.hpp"
#include "httplib.h"
#include "../ui/OverlayRenderer.h"
#include "../db/ContextManager.h"
#include "../voice/voice_assistant.h"

namespace moonlight {
namespace network {

MoodlinkBridge::MoodlinkBridge(int port, ui::OverlayRenderer* overlay, db::ContextManager* context)
    : port_(port), overlay_(overlay), context_(context) {
}

MoodlinkBridge::~MoodlinkBridge() {
    stop();
}

// Attempt to add a Windows Firewall rule so the mobile app can reach us
static void ensureFirewallRule(int port) {
    std::string ruleName = "MoonlightMoodLink";
    // Check if rule already exists
    std::string checkCmd = "netsh advfirewall firewall show rule name=\"" + ruleName + "\" >nul 2>&1";
    int ret = system(checkCmd.c_str());
    if (ret != 0) {
        // Rule doesn't exist — add it (requires elevation, but fails silently if not admin)
        std::string addCmd = "netsh advfirewall firewall add rule name=\"" + ruleName + 
            "\" dir=in action=allow protocol=TCP localport=" + std::to_string(port) + " >nul 2>&1";
        int addRet = system(addCmd.c_str());
        if (addRet == 0) {
            std::cout << "[MoodLink] Firewall rule added for port " << port << std::endl;
        } else {
            std::cerr << "[MoodLink] Warning: Could not add firewall rule. "
                      << "Run as admin or manually allow TCP port " << port << std::endl;
        }
    }
}

bool MoodlinkBridge::start() {
    if (running_) return true;

    server_ = new httplib::Server();
    if (!server_->is_valid()) {
        std::cerr << "[MoodLink] Failed to initialize HTTP server." << std::endl;
        delete server_;
        server_ = nullptr;
        return false;
    }

    // ─── CORS: Add headers to ALL responses so mobile apps can connect ───────
    server_->set_post_routing_handler([](const httplib::Request& req, httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", 
            "Content-Type, Sec-WebSocket-Key, Sec-WebSocket-Version, Sec-WebSocket-Protocol, Upgrade, Connection");
    });

    server_->set_logger([](const httplib::Request& req, const httplib::Response& res) {
        std::cout << "[MoodLink] HTTP " << req.method << " " << req.path << " -> " << res.status << std::endl;
    });

    // ─── OPTIONS preflight handler (required for CORS from mobile apps) ──────
    server_->Options(".*", [](const httplib::Request& req, httplib::Response& res) {
        // CORS headers already set by post_routing_handler; just return 204
        res.status = 204;
    });

    // ─── WebSocket handler on /ws path ───────────────────────────────────────
    server_->WebSocket("/ws", [&](const httplib::Request& req, httplib::ws::WebSocket& ws) {
        std::cout << "[MoodLink] Client connected via WebSocket from " 
                  << req.remote_addr << ":" << req.remote_port << std::endl;
        
        {
            std::lock_guard<std::mutex> lock(ws_mutex_);
            active_ws_ = &ws;
        }

        if (overlay_) {
            overlay_->pushNotification("MoodLink", "Mobile device connected!", 5.0f);
        }

        std::string msg;
        while (ws.read(msg) == httplib::ws::ReadResult::Text) {
            if (msg.empty() || msg == "\r") continue;
            std::cout << "[MoodLink] WebSocket recv: " << msg << std::endl;

            try {
                auto json = nlohmann::json::parse(msg);
                std::string type = json.value("type", "");

                if (type == "notification") {
                    std::string title = json.value("title", "Phone Notification");
                    std::string body = json.value("body", "");
                    
                    if (overlay_) {
                        overlay_->pushNotification(title, body, 10.0f);
                    }
                    if (context_) {
                        context_->setMemory("latest_notification", title + ": " + body);
                    }
                } else if (type == "ping") {
                    // Respond to keep-alive pings from the mobile app
                    ws.send("{\"type\":\"pong\"}");
                }
            } catch (...) {
                std::cerr << "[MoodLink] Invalid JSON received via WebSocket: '" << msg << "'" << std::endl;
            }
        }

        {
            std::lock_guard<std::mutex> lock(ws_mutex_);
            if (active_ws_ == &ws) {
                active_ws_ = nullptr;
            }
        }
        std::cout << "[MoodLink] Client disconnected." << std::endl;
        if (overlay_) {
            overlay_->pushNotification("MoodLink", "Mobile device disconnected.", 5.0f);
        }
    });

    // ─── Status endpoint for mobile app connectivity checks ─────────────────
    server_->Get("/status", [](const httplib::Request& req, httplib::Response& res) {
        nlohmann::json status = {
            {"status", "ok"},
            {"app", "moonlight"},
            {"ws_path", "/ws"}
        };
        res.set_content(status.dump(), "application/json");
    });

    // ─── Catch-all GET for backward compatibility ───────────────────────────
    server_->Get(".*", [](const httplib::Request& req, httplib::Response& res) {
        res.set_content("{\"status\":\"ok\"}", "application/json");
    });

    // ─── Attempt firewall rule before listening ─────────────────────────────
    ensureFirewallRule(port_);

    running_ = true;
    listenerThread_ = std::thread(&MoodlinkBridge::listenerThreadFunc, this);
    return true;
}

void MoodlinkBridge::stop() {
    if (!running_) return;
    running_ = false;

    if (server_) {
        server_->stop();
    }

    if (listenerThread_.joinable()) {
        listenerThread_.join();
    }

    if (server_) {
        delete server_;
        server_ = nullptr;
    }
}

bool MoodlinkBridge::sendCommand(const std::string& jsonPayload) {
    std::lock_guard<std::mutex> lock(ws_mutex_);
    if (active_ws_) {
        return active_ws_->send(jsonPayload);
    }
    return false;
}

void MoodlinkBridge::listenerThreadFunc() {
    std::cout << "[MoodLink] Native Bridge listening on 0.0.0.0:" << port_ << std::endl;
    std::cout << "[MoodLink] Mobile app should connect to ws://<your_pc_ip>:" << port_ << "/ws" << std::endl;
    server_->listen("0.0.0.0", port_);
    std::cout << "[MoodLink] Native Bridge stopped listening." << std::endl;
}

} // namespace network
} // namespace moonlight
