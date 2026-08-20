#pragma once
#include <string>

namespace moonlight {
namespace utils {

class ModelDownloader {
public:
    // Downloads a file from URL to destPath. Blocks until finished.
    // Returns true if successful.
    static bool downloadFile(const std::string& url, const std::string& destPath);
    
    // Checks if a model exists in the models folder. If not, attempts to download it.
    static bool ensureModelExists(const std::string& modelName);
};

} // namespace utils
} // namespace moonlight
