#pragma once
#include <string>

namespace moonlight {
namespace utils {

enum class HardwareTier {
    LOW,    // e.g., Dual-core, <8GB RAM
    MID,    // e.g., 4-6 cores, 8-16GB RAM
    HIGH    // e.g., 8+ cores, >16GB RAM
};

struct SystemSpecs {
    int logicalCores;
    int physicalRAM_GB;
    HardwareTier tier;
};

class HardwareDetector {
public:
    static SystemSpecs detect();
    
    // Generates optimal configuration values based on detected hardware
    static int getOptimalVoiceThreads(HardwareTier tier);
    static int getOptimalLlmThreads(HardwareTier tier);
    static int getOptimalIdleFpsThrottle(HardwareTier tier);
    static std::string getRecommendedWhisperModel(HardwareTier tier);
    static std::string getRecommendedLlmModel(HardwareTier tier);
};

} // namespace utils
} // namespace moonlight
