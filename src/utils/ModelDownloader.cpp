#include "ModelDownloader.h"
#include <windows.h>
#include <urlmon.h>
#include <iostream>
#include <filesystem>
#include <map>

#pragma comment(lib, "urlmon.lib")

namespace moonlight {
namespace utils {

// Map of known models to their direct download URLs
static const std::map<std::string, std::string> MODEL_URLS = {
    {"ggml-tiny.en.bin", "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-tiny.en.bin"},
    {"ggml-base.en.bin", "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-base.en.bin"},
    {"ggml-small.en.bin", "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/ggml-small.en.bin"},
    {"smollm-135m.gguf", "https://huggingface.co/HuggingFaceTB/SmolLM-135M-Instruct-GGUF/resolve/main/smollm-135m-instruct-q8_0.gguf"},
    {"qwen2.5-coder-0.5b.gguf", "https://huggingface.co/Qwen/Qwen2.5-Coder-0.5B-Instruct-GGUF/resolve/main/qwen2.5-coder-0.5b-instruct-q4_k_m.gguf"},
    {"qwen2.5-coder-1.5b.gguf", "https://huggingface.co/Qwen/Qwen2.5-Coder-1.5B-Instruct-GGUF/resolve/main/qwen2.5-coder-1.5b-instruct-q4_k_m.gguf"},
    {"llama-3-8b-instruct-q4_k_m.gguf", "https://huggingface.co/QuantFactory/Meta-Llama-3-8B-Instruct-GGUF/resolve/main/Meta-Llama-3-8B-Instruct.Q4_K_M.gguf"}
};

// Custom IBindStatusCallback to show download progress
class DownloadProgress : public IBindStatusCallback {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppvObject) override {
        if (IsEqualIID(IID_IBindStatusCallback, riid) || IsEqualIID(IID_IUnknown, riid)) {
            *ppvObject = this;
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    
    HRESULT STDMETHODCALLTYPE OnStartBinding(DWORD, IBinding*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetPriority(LONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE OnLowResource(DWORD) override { return E_NOTIMPL; }
    
    HRESULT STDMETHODCALLTYPE OnProgress(ULONG ulProgress, ULONG ulProgressMax, ULONG, LPCWSTR) override {
        if (ulProgressMax > 0) {
            int percent = (int)((100.0 * ulProgress) / ulProgressMax);
            std::cout << "\r[Download] " << percent << "% (" << (ulProgress / 1024 / 1024) 
                      << "MB / " << (ulProgressMax / 1024 / 1024) << "MB)" << std::flush;
        }
        return S_OK;
    }
    
    HRESULT STDMETHODCALLTYPE OnStopBinding(HRESULT, LPCWSTR) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetBindInfo(DWORD*, BINDINFO*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE OnDataAvailable(DWORD, DWORD, FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE OnObjectAvailable(REFIID, IUnknown*) override { return E_NOTIMPL; }
};

bool ModelDownloader::downloadFile(const std::string& url, const std::string& destPath) {
    std::cout << "[Downloader] Downloading: " << url << "\n[Downloader] To: " << destPath << std::endl;
    
    DownloadProgress progress;
    HRESULT hr = URLDownloadToFileA(NULL, url.c_str(), destPath.c_str(), 0, &progress);
    std::cout << std::endl; // New line after progress bar
    
    if (SUCCEEDED(hr)) {
        std::cout << "[Downloader] Download complete!" << std::endl;
        return true;
    } else {
        std::cerr << "[Downloader] Download failed with HRESULT: 0x" << std::hex << hr << std::endl;
        return false;
    }
}

bool ModelDownloader::ensureModelExists(const std::string& modelName) {
    std::string modelPath = "models/" + modelName;
    
    if (std::filesystem::exists(modelPath)) {
        return true; // Already exists
    }
    
    auto it = MODEL_URLS.find(modelName);
    if (it == MODEL_URLS.end()) {
        std::cerr << "[Downloader] Unknown model, cannot download automatically: " << modelName << std::endl;
        return false;
    }
    
    // Create models directory if it doesn't exist
    if (!std::filesystem::exists("models")) {
        std::filesystem::create_directory("models");
    }
    
    std::cout << "[Downloader] Model '" << modelName << "' not found locally. Starting auto-download..." << std::endl;
    return downloadFile(it->second, modelPath);
}

} // namespace utils
} // namespace moonlight
