#include "HardwareDetector.h"
#include <windows.h>
#include <iostream>

namespace moonlight {
namespace utils {

SystemSpecs HardwareDetector::detect() {
    SystemSpecs specs;
    
    // Get CPU Cores
    SYSTEM_INFO sysInfo;
    GetSystemInfo(&sysInfo);
    specs.logicalCores = sysInfo.dwNumberOfProcessors;
    
    // Get RAM
    MEMORYSTATUSEX memInfo;
    memInfo.dwLength = sizeof(MEMORYSTATUSEX);
    GlobalMemoryStatusEx(&memInfo);
    specs.physicalRAM_GB = (int)(memInfo.ullTotalPhys / (1024ULL * 1024ULL * 1024ULL));
    
    // Classify Tier
    if (specs.logicalCores <= 4 || specs.physicalRAM_GB < 8) {
        specs.tier = HardwareTier::LOW;
    } else if (specs.logicalCores >= 8 && specs.physicalRAM_GB >= 16) {
        specs.tier = HardwareTier::HIGH;
    } else {
        specs.tier = HardwareTier::MID;
    }
    
    std::cout << "[Hardware] Detected " << specs.logicalCores << " cores, " 
              << specs.physicalRAM_GB << "GB RAM. Tier: " 
              << (specs.tier == HardwareTier::LOW ? "LOW" : (specs.tier == HardwareTier::MID ? "MID" : "HIGH")) 
              << std::endl;
              
    return specs;
}

int HardwareDetector::getOptimalVoiceThreads(HardwareTier tier) {
    switch(tier) {
        case HardwareTier::LOW: return 2;
        case HardwareTier::MID: return 4;
        case HardwareTier::HIGH: return 6;
        default: return 2;
    }
}

int HardwareDetector::getOptimalLlmThreads(HardwareTier tier) {
    switch(tier) {
        case HardwareTier::LOW: return 2;
        case HardwareTier::MID: return 4;
        case HardwareTier::HIGH: return 6;
        default: return 2;
    }
}

int HardwareDetector::getOptimalIdleFpsThrottle(HardwareTier tier) {
    switch(tier) {
        case HardwareTier::LOW: return 12;
        case HardwareTier::MID: return 24;
        case HardwareTier::HIGH: return 30; // Max smoothness on high end
        default: return 12;
    }
}

std::string HardwareDetector::getRecommendedWhisperModel(HardwareTier tier) {
    switch(tier) {
        case HardwareTier::LOW: return "ggml-tiny.en.bin";
        case HardwareTier::MID: return "ggml-base.en.bin";
        case HardwareTier::HIGH: return "ggml-small.en.bin";
        default: return "ggml-tiny.en.bin";
    }
}

std::string HardwareDetector::getRecommendedLlmModel(HardwareTier tier) {
    switch(tier) {
        case HardwareTier::LOW: return "smollm-135m.gguf"; // 135M parameters, fastest
        case HardwareTier::MID: return "qwen2.5-coder-1.5b.gguf"; // 1.5B parameters, ~1GB
        case HardwareTier::HIGH: return "llama-3-8b-instruct-q4_k_m.gguf"; // 8B parameters
        default: return "smollm-135m.gguf";
    }
}

} // namespace utils
} // namespace moonlight
