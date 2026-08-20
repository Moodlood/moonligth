#pragma once
#include <windows.h>
#include <d3d11.h>
#include <mutex>
#include <thread>
#include <string>
#include "opencv2/opencv.hpp"

namespace moonlight {
namespace ui {

struct TelemetryData {
    float fps = 0.0f;
    std::string rightState = "IDLE";
    float rightPinchConf = 0.0f;
    std::string leftState = "IDLE";
    float leftPinchConf = 0.0f;
    std::string aiState = "IDLE";

    float cpuUsage = 0.0f;
    float ramUsageMB = 0.0f;
    float visionLatencyMs = 0.0f;
};

class OverlayRenderer {
public:
    OverlayRenderer(int screenW, int screenH);
    ~OverlayRenderer();

    void start();
    void stop();

    void setLaser(bool show, const cv::Point2f& pos = cv::Point2f(0,0));
    void setDrawing(bool isDrawing, const cv::Point2f& start = cv::Point2f(0,0), const cv::Point2f& end = cv::Point2f(0,0));
    void setTelemetry(const TelemetryData& data);
    void setCalibrationText(const std::string& text);
    
    void pushNotification(const std::string& title, const std::string& body, float durationSec = 5.0f);
    void toggleHUD();

    void addLuaText(const std::string& text, float x, float y);
    void clearLuaDraws();

    bool isDrawing() const;
    cv::Rect getDrawnRect() const;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lparam);

private:
    void threadFunc();
    void renderImGui();
    
    bool CreateDeviceD3D(HWND hWnd);
    void CleanupDeviceD3D();
    void CreateRenderTarget();
    void CleanupRenderTarget();

    int screenW_;
    int screenH_;
    bool active_ = false;
    std::chrono::time_point<std::chrono::high_resolution_clock> lastRenderTime_;
    std::thread thread_;
    HWND hwnd_ = NULL;
    
    ID3D11Device* pd3dDevice_ = nullptr;
    ID3D11DeviceContext* pd3dDeviceContext_ = nullptr;
    IDXGISwapChain* pSwapChain_ = nullptr;
    ID3D11RenderTargetView* mainRenderTargetView_ = nullptr;

    mutable std::mutex mtx_;
    bool showLaser_ = false;
    cv::Point2f laserPos_;
    bool isDrawing_ = false;
    cv::Point2f drawStart_;
    cv::Point2f drawEnd_;
    TelemetryData telemetry_;
    std::string calibrationText_;

    struct LuaText { std::string text; float x, y; };
    std::vector<LuaText> luaTexts_;

    struct Notification { std::string title, body; double createdAt; float duration; };
    std::vector<Notification> notifications_;

    bool showHUD_ = false;

    static OverlayRenderer* instance_;
};

} // namespace ui
} // namespace moonlight
