#include "OverlayRenderer.h"
#include <algorithm>
#include <algorithm>
#include <iostream>
#include "../utils/Profiler.h"

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

// Forward declare message handler from imgui_impl_win32.cpp
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace moonlight {
namespace ui {

OverlayRenderer* OverlayRenderer::instance_ = nullptr;

OverlayRenderer::OverlayRenderer(int screenW, int screenH) 
    : screenW_(screenW), screenH_(screenH) {
    instance_ = this;
}

OverlayRenderer::~OverlayRenderer() {
    stop();
    instance_ = nullptr;
}

void OverlayRenderer::start() {
    if (active_) return;
    active_ = true;
    thread_ = std::thread(&OverlayRenderer::threadFunc, this);
}

void OverlayRenderer::stop() {
    if (!active_) return;
    active_ = false;
    if (thread_.joinable()) {
        thread_.join();
    }
}

void OverlayRenderer::setLaser(bool show, const cv::Point2f& pos) {
    std::lock_guard<std::mutex> lock(mtx_);
    showLaser_ = show;
    laserPos_ = pos;
}

void OverlayRenderer::setDrawing(bool isDrawing, const cv::Point2f& start, const cv::Point2f& end) {
    std::lock_guard<std::mutex> lock(mtx_);
    isDrawing_ = isDrawing;
    drawStart_ = start;
    drawEnd_ = end;
}

void OverlayRenderer::setTelemetry(const TelemetryData& data) {
    std::lock_guard<std::mutex> lock(mtx_);
    telemetry_ = data;
}

void OverlayRenderer::setCalibrationText(const std::string& text) {
    std::lock_guard<std::mutex> lock(mtx_);
    calibrationText_ = text;
}

void OverlayRenderer::addLuaText(const std::string& text, float x, float y) {
    std::lock_guard<std::mutex> lock(mtx_);
    luaTexts_.push_back({text, x, y});
}

void OverlayRenderer::clearLuaDraws() {
    std::lock_guard<std::mutex> lock(mtx_);
    luaTexts_.clear();
}

bool OverlayRenderer::isDrawing() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return isDrawing_;
}

cv::Rect OverlayRenderer::getDrawnRect() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!isDrawing_) return cv::Rect(0, 0, 0, 0);
    int x = std::min(drawStart_.x, drawEnd_.x);
    int y = std::min(drawStart_.y, drawEnd_.y);
    int w = std::abs(drawStart_.x - drawEnd_.x);
    int h = std::abs(drawStart_.y - drawEnd_.y);
    return cv::Rect(x, y, w, h);
}

LRESULT CALLBACK OverlayRenderer::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lparam) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lparam))
        return true;

    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lparam);
}

void OverlayRenderer::threadFunc() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    WNDCLASS wc = {0};
    wc.lpfnWndProc = OverlayRenderer::WndProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.lpszClassName = "SpatialOverlayClass";
    RegisterClass(&wc);

    // Create layered window
    hwnd_ = CreateWindowEx(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        wc.lpszClassName, "Spatial Overlay",
        WS_POPUP, 0, 0, screenW_, screenH_, NULL, NULL, wc.hInstance, NULL
    );

    // Set alpha color key (Magenta = transparent) for anything not drawn by ImGui with alpha
    SetLayeredWindowAttributes(hwnd_, RGB(255, 0, 255), 255, LWA_COLORKEY);
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);

    if (!CreateDeviceD3D(hwnd_)) {
        CleanupDeviceD3D();
        return;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = NULL;

    ImGui::StyleColorsDark();

    ImGui_ImplWin32_Init(hwnd_);
    ImGui_ImplDX11_Init(pd3dDevice_, pd3dDeviceContext_);

    MSG msg;
    while (active_) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) active_ = false;
        }
        if (!active_) break;

        auto now = std::chrono::high_resolution_clock::now();
        double dt = std::chrono::duration<double, std::milli>(now - lastRenderTime_).count();
        if (dt < 16.666) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        lastRenderTime_ = now;

        {
            moonlight::utils::ScopedTimer uiTimer("OverlayRenderer_RenderImGui");
            renderImGui();
        }
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    DestroyWindow(hwnd_);
    UnregisterClass(wc.lpszClassName, wc.hInstance);
}

void OverlayRenderer::renderImGui() {
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    mtx_.lock();
    bool showLaser = showLaser_;
    cv::Point2f lPos = laserPos_;
    bool isDrawing = isDrawing_;
    cv::Point2f dStart = drawStart_;
    cv::Point2f dEnd = drawEnd_;
    TelemetryData t = telemetry_;
    std::string calibText = calibrationText_;
    auto luaTexts = luaTexts_;
    
    // Process notifications
    double currentTime = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    notifications_.erase(std::remove_if(notifications_.begin(), notifications_.end(),
        [currentTime](const Notification& n) {
            return (currentTime - n.createdAt) > n.duration;
        }), notifications_.end());
    auto notifs = notifications_;
    bool showHUD = showHUD_;
    mtx_.unlock();

    // 1. Draw UI elements using ImGui
    if (!calibText.empty()) {
        ImGui::SetNextWindowPos(ImVec2(screenW_ / 2.0f, screenH_ / 2.0f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.5f, 0.8f, 0.9f));
        if (ImGui::Begin("Calibration Wizard", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::SetWindowFontScale(2.0f);
            ImGui::Text("%s", calibText.c_str());
            ImGui::SetWindowFontScale(1.0f);
        }
        ImGui::End();
        ImGui::PopStyleColor();
    }

    // Render Notifications (Top Right)
    float notifY = 20.0f;
    for (size_t i = 0; i < notifs.size(); ++i) {
        ImGui::SetNextWindowPos(ImVec2(screenW_ - 320.0f, notifY), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(300.0f, 0.0f)); // Auto-height
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.1f, 0.1f, 0.12f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.3f, 0.5f, 0.8f, 1.0f));
        std::string winName = "Notif##" + std::to_string(i);
        if (ImGui::Begin(winName.c_str(), nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "%s", notifs[i].title.c_str());
            ImGui::Separator();
            ImGui::TextWrapped("%s", notifs[i].body.c_str());
            notifY += ImGui::GetWindowHeight() + 10.0f;
        }
        ImGui::End();
        ImGui::PopStyleColor(2);
    }

    // Render Telemetry HUD (Bottom Left)
    if (showHUD) {
        ImGui::SetNextWindowPos(ImVec2(20.0f, screenH_ - 320.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(300.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.05f, 0.05f, 0.9f));
        if (ImGui::Begin("Moonlight Developer HUD", nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "SYSTEM METRICS");
            ImGui::Separator();
            ImGui::Text("FPS: %.1f", t.fps);
            ImGui::Text("CPU: %.1f%%", t.cpuUsage);
            ImGui::Text("RAM: %.1f MB", t.ramUsageMB);
            ImGui::Text("AI State: %s", t.aiState.c_str());
            
            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "VISION & GESTURE");
            ImGui::Separator();
            ImGui::Text("Right Hand: %s", t.rightState.c_str());
            ImGui::ProgressBar(t.rightPinchConf, ImVec2(-1, 0), "Pinch Conf");
            ImGui::Text("Left Hand: %s", t.leftState.c_str());
            ImGui::ProgressBar(t.leftPinchConf, ImVec2(-1, 0), "Pinch Conf");
            ImGui::Text("Vision Latency: %.1f ms", t.visionLatencyMs);

            ImGui::Spacing();
            ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.5f, 1.0f), "PROFILER DUMP");
            ImGui::Separator();
            // Cache profiler dump — refreshing every frame caused mutex contention
            static int profilerUpdateCounter = 0;
            static std::string cachedProfilerDump;
            if (++profilerUpdateCounter >= 60) { // ~1 second at 60fps
                profilerUpdateCounter = 0;
                cachedProfilerDump = moonlight::utils::Profiler::get().dumpToString();
            }
            ImGui::TextUnformatted(cachedProfilerDump.c_str());
        }
        ImGui::End();
        ImGui::PopStyleColor();
    }

    // 2. Draw overlay shapes (Laser, Selection Box) via ImDrawList
    ImDrawList* drawList = ImGui::GetBackgroundDrawList();

    if (isDrawing) {
        drawList->AddRect(ImVec2(dStart.x, dStart.y), ImVec2(dEnd.x, dEnd.y), 
                          IM_COL32(0, 255, 0, 255), 0.0f, 0, 4.0f);
    }
    if (showLaser) {
        drawList->AddCircleFilled(ImVec2(lPos.x, lPos.y), 8.0f, IM_COL32(255, 0, 0, 255));
    }

    for (const auto& ltext : luaTexts) {
        drawList->AddText(ImVec2(ltext.x, ltext.y), IM_COL32(255, 255, 255, 255), ltext.text.c_str());
    }

    ImGui::Render();

    // Render transparent background using the colorkey
    const float clear_color_with_alpha[4] = { 1.0f, 0.0f, 1.0f, 1.0f }; // Magenta background will be transparent due to LWA_COLORKEY
    pd3dDeviceContext_->OMSetRenderTargets(1, &mainRenderTargetView_, NULL);
    pd3dDeviceContext_->ClearRenderTargetView(mainRenderTargetView_, clear_color_with_alpha);
    
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    pSwapChain_->Present(1, 0); // Present with vsync
}

bool OverlayRenderer::CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };
    if (D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &pSwapChain_, &pd3dDevice_, &featureLevel, &pd3dDeviceContext_) != S_OK)
        return false;

    CreateRenderTarget();
    return true;
}

void OverlayRenderer::CleanupDeviceD3D() {
    CleanupRenderTarget();
    if (pSwapChain_) { pSwapChain_->Release(); pSwapChain_ = NULL; }
    if (pd3dDeviceContext_) { pd3dDeviceContext_->Release(); pd3dDeviceContext_ = NULL; }
    if (pd3dDevice_) { pd3dDevice_->Release(); pd3dDevice_ = NULL; }
}

void OverlayRenderer::CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer;
    pSwapChain_->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    pd3dDevice_->CreateRenderTargetView(pBackBuffer, NULL, &mainRenderTargetView_);
    pBackBuffer->Release();
}

void OverlayRenderer::CleanupRenderTarget() {
    if (mainRenderTargetView_) { mainRenderTargetView_->Release(); mainRenderTargetView_ = NULL; }
}

void OverlayRenderer::pushNotification(const std::string& title, const std::string& body, float durationSec) {
    std::lock_guard<std::mutex> lock(mtx_);
    double currentTime = std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
    notifications_.push_back({title, body, currentTime, durationSec});
}

void OverlayRenderer::toggleHUD() {
    std::lock_guard<std::mutex> lock(mtx_);
    showHUD_ = !showHUD_;
}

} // namespace ui
} // namespace moonlight
