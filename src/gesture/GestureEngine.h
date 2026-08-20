#pragma once
#include <vector>
#include "opencv2/opencv.hpp"
#include "../input/InputController.h"
#include "hand_landmark.h"
#include "json.hpp"

namespace moonlight {
namespace gesture {

enum class GestureState { IDLE, MOVE, LEFT_CLICK, RIGHT_CLICK, SCROLL, DRAG, SWIPE, MEDIA, VOLUME };

class OneEuroFilter {
public:
    OneEuroFilter(double mincutoff = 1.0, double beta = 0.007, double dcutoff = 1.0);
    double filter(double value, double timestamp);
    void reset();

private:
    double alpha(double dt, double cutoff);
    double mincutoff_, beta_, dcutoff_;
    double x_prev_, dx_prev_, last_time_;
};

struct FingerStates {
    bool thumb, index, middle, ring, pinky;
};

struct Hotzone {
    cv::Rect2f rect;
    double entryTime = 0.0;
    bool isTriggered = false;
};

class GestureEngine {
public:
    GestureEngine(int screenW, int screenH);
    ~GestureEngine() = default;

    void calibrate(float openHandSize, float pinchDist);

    bool processHands(const std::vector<BoxKp3>& handResults, 
                      double timestamp,
                      input::InputController& input,
                      cv::Point2f& outLaserPos,
                      bool& outIsLaser,
                      bool& outToggleConversation);

    GestureState getRightState() const { return rightState_; }
    GestureState getLeftState() const { return leftState_; }
    bool isDragging() const { return isDragging_; }
    int getDragHoldCounter() const { return dragHoldCounter_; }
    float getRightPinchConfidence() const { return rightPinchConfidence_; }
    float getLeftPinchConfidence() const { return leftPinchConfidence_; }

private:
    GestureState getMappedAction(const std::string& hand, const std::string& gesture, GestureState fallback);
    float getMappedFloat(const std::string& hand, const std::string& gesture, const std::string& key, float fallback);

    bool checkHotzones(const cv::Point2f& indexTip, double timestamp, input::InputController& input);
    FingerStates detectFingers(const std::vector<cv::Point2f>& pts);
    cv::Point2f mapToScreen(float x, float y);
    float dist(const cv::Point2f& p1, const cv::Point2f& p2);

    int screenW_, screenH_;
    
    float PINCH_THRESHOLD = 0.045f;
    float SCROLL_SENSITIVITY = 150.0f;
    float TOUCHPAD_MARGIN_X = 0.2f; 
    float TOUCHPAD_MARGIN_Y = 0.2f; 

    // Calibration data
    bool isCalibrated_ = false;
    float calibOpenNorm_ = 0.0f;   // Normalized open-hand ratio
    float calibPinchNorm_ = 0.0f;  // Normalized pinch ratio

    OneEuroFilter filterX_, filterY_;
    GestureState rightState_ = GestureState::IDLE;
    GestureState leftState_ = GestureState::IDLE;
    bool isDragging_ = false;
    cv::Point2f prevScrollPos_;
    cv::Point2f prevLeftWristPos_{0.5f, 0.5f};
    
    float rightPinchConfidence_ = 0.0f;
    float leftPinchConfidence_ = 0.0f;
    cv::Point2f lastCursorPos_;
    
    nlohmann::json gestureConfig_;
    
    int rightClickCooldown_ = 0;
    int dragHoldCounter_ = 0;
    int leftSwipeCooldown_ = 0;
    int leftClickCooldown_ = 0;
    double lastFistTime_ = 0.0;

    Hotzone topRightZone_{cv::Rect2f(0.7f, 0.0f, 0.3f, 0.3f)};
    Hotzone bottomLeftZone_{cv::Rect2f(0.0f, 0.7f, 0.3f, 0.3f)};
};

} // namespace gesture
} // namespace moonlight
