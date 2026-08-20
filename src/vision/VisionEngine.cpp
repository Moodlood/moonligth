#include "VisionEngine.h"
#include <iostream>
#include "../utils/Profiler.h"

namespace moonlight {
namespace vision {

VisionEngine::VisionEngine(const std::string& basePath, int camWidth, int camHeight, int backend)
    : basePath_(basePath), camWidth_(camWidth), camHeight_(camHeight), backend_(backend) {
}

VisionEngine::~VisionEngine() {
    if (cap_ && cap_->isOpened()) {
        cap_->release();
    }
}

bool VisionEngine::initialize() {
    std::string handDetectPath = basePath_ + "hand_detector/models/palm_detection_full.mnn";
    std::string handLandmarkPath = basePath_ + "hand_landmarker/models/hand_landmark_full.mnn";
    handLandmarker_ = std::make_unique<mpp::HandLandmarker>(handDetectPath, handLandmarkPath, 2, backend_);

    cap_ = std::make_unique<cv::VideoCapture>(0);
    if (!cap_->isOpened()) {
        std::cerr << "[!] ERROR: Could not open webcam." << std::endl;
        return false;
    }
    cap_->set(cv::CAP_PROP_FRAME_WIDTH, camWidth_);
    cap_->set(cv::CAP_PROP_FRAME_HEIGHT, camHeight_);
    cap_->set(cv::CAP_PROP_FPS, 15);  // 15fps is sufficient for gesture tracking, saves ~50% CPU
    return true;
}

bool VisionEngine::processNextFrame(cv::Mat& outFrame, 
                                    std::vector<BoxKp3>& outHands,
                                    bool skipInference) {
    if (!cap_ || !cap_->isOpened()) return false;

    *cap_ >> outFrame;
    if (outFrame.empty()) return true;
    cv::flip(outFrame, outFrame, 1);

    outHands.clear();
    if (!skipInference) {
        moonlight::utils::ScopedTimer mnnTimer("VisionEngine_MNN_HandInference");
        handLandmarker_->runVideo(outFrame, outHands);
    }

    return true;
}

} // namespace vision
} // namespace moonlight
