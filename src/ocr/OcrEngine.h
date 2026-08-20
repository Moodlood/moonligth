#pragma once

#include <string>

namespace moonlight {
namespace ocr {

class OcrEngine {
public:
    OcrEngine();
    ~OcrEngine();

    bool initialize();
    std::string captureAndRecognize(int x, int y, int width, int height);

private:
    class Impl;
    Impl* pImpl;
};

} // namespace ocr
} // namespace moonlight
