#pragma once
#include <vector>
#include <memory>
#include <string>
#include "opencv2/opencv.hpp"
#include "hand_landmark.h"

namespace moonlight {
namespace vision {

class VisionEngine {
public:
    VisionEngine(const std::string& basePath, int camWidth, int camHeight, int backend = 0);
    ~VisionEngine();

    bool initialize();
    
    // Grabs a frame and runs hand inference only.
    // Returns false if webcam fails.
    bool processNextFrame(cv::Mat& outFrame, 
                          std::vector<BoxKp3>& outHands,
                          bool skipInference = false);

private:
    std::string basePath_;
    int camWidth_;
    int camHeight_;
    int backend_;

    std::unique_ptr<cv::VideoCapture> cap_;
    std::unique_ptr<mpp::HandLandmarker> handLandmarker_;
};

} // namespace vision
} // namespace moonlight
