#include "GestureEngine.h"
#include <cmath>
#include <algorithm>
#include <fstream>
#include <iostream>

namespace moonlight {
namespace gesture {

OneEuroFilter::OneEuroFilter(double mincutoff, double beta, double dcutoff)
    : mincutoff_(mincutoff), beta_(beta), dcutoff_(dcutoff), last_time_(0) {}

double OneEuroFilter::filter(double value, double timestamp) {
    if (last_time_ == 0) {
        last_time_ = timestamp;
        x_prev_ = value;
        dx_prev_ = 0;
        return value;
    }

    double dt = timestamp - last_time_;
    if (dt <= 0.0) dt = 1e-5;

    double dx = (value - x_prev_) / dt;
    double edx = alpha(dt, dcutoff_) * dx + (1 - alpha(dt, dcutoff_)) * dx_prev_;
    double cutoff = mincutoff_ + beta_ * std::abs(edx);
    double a = alpha(dt, cutoff);
    double result = a * value + (1 - a) * x_prev_;

    x_prev_ = result;
    dx_prev_ = edx;
    last_time_ = timestamp;

    return result;
}

void OneEuroFilter::reset() { last_time_ = 0; }

double OneEuroFilter::alpha(double dt, double cutoff) {
    double tau = 1.0 / (2 * 3.14159265 * cutoff);
    return 1.0 / (1.0 + tau / dt);
}

GestureEngine::GestureEngine(int screenW, int screenH) 
    : screenW_(screenW), screenH_(screenH) {
    try {
        std::ifstream f("gestures.json");
        if (f.is_open()) {
            gestureConfig_ = nlohmann::json::parse(f);
            std::cout << "[*] Loaded gestures.json successfully.\n";
        } else {
            std::cout << "[!] gestures.json not found, using default hardcoded macros.\n";
        }
    } catch (const std::exception& e) {
        std::cout << "[!] Error parsing gestures.json: " << e.what() << "\n";
    }
}

float GestureEngine::dist(const cv::Point2f& p1, const cv::Point2f& p2) {
    return std::hypot(p1.x - p2.x, p1.y - p2.y);
}

void GestureEngine::calibrate(float openHandSize, float pinchDist) {
    if (openHandSize > 0.001f) {
        calibPinchNorm_ = pinchDist / openHandSize;
        calibOpenNorm_ = 1.0f; // Open hand is normalized baseline
        isCalibrated_ = true;
        // Set threshold midpoint between pinch and open
        float midpoint = calibPinchNorm_ + (calibOpenNorm_ - calibPinchNorm_) * 0.4f;
        PINCH_THRESHOLD = midpoint * openHandSize;
        std::cout << "[Calibration] Applied! PinchNorm=" << calibPinchNorm_ 
                  << " Threshold=" << PINCH_THRESHOLD << std::endl;
    }
}

GestureState GestureEngine::getMappedAction(const std::string& hand, const std::string& gesture, GestureState fallback) {
    if (gestureConfig_.contains(hand) && gestureConfig_[hand].contains(gesture)) {
        if (gestureConfig_[hand][gesture].contains("action")) {
            std::string action = gestureConfig_[hand][gesture]["action"];
            if (action == "scroll") return GestureState::SCROLL;
            if (action == "volume") return GestureState::VOLUME;
            if (action == "swipe") return GestureState::SWIPE;
            if (action == "media_play_pause") return GestureState::MEDIA;
            if (action == "left_click") return GestureState::LEFT_CLICK;
            if (action == "right_click") return GestureState::RIGHT_CLICK;
        }
    }
    return fallback;
}

float GestureEngine::getMappedFloat(const std::string& hand, const std::string& gesture, const std::string& key, float fallback) {
    if (gestureConfig_.contains(hand) && gestureConfig_[hand].contains(gesture)) {
        if (gestureConfig_[hand][gesture].contains(key)) {
            return gestureConfig_[hand][gesture][key].get<float>();
        }
    }
    return fallback;
}

cv::Point2f GestureEngine::mapToScreen(float x, float y) {
    float mappedX = (x - TOUCHPAD_MARGIN_X) / (1.0f - 2 * TOUCHPAD_MARGIN_X);
    float mappedY = (y - TOUCHPAD_MARGIN_Y) / (1.0f - 2 * TOUCHPAD_MARGIN_Y);
    
    mappedX = std::max(0.0f, std::min(1.0f, mappedX));
    mappedY = std::max(0.0f, std::min(1.0f, mappedY));
    
    return cv::Point2f(mappedX * screenW_, mappedY * screenH_);
}

FingerStates GestureEngine::detectFingers(const std::vector<cv::Point2f>& pts) {
    FingerStates f = {false, false, false, false, false};
    if (pts.size() < 21) return f;

    f.index = dist(pts[0], pts[8]) > dist(pts[0], pts[6]);
    f.middle = dist(pts[0], pts[12]) > dist(pts[0], pts[10]);
    f.ring = dist(pts[0], pts[16]) > dist(pts[0], pts[14]);
    f.pinky = dist(pts[0], pts[20]) > dist(pts[0], pts[18]);
    f.thumb = dist(pts[9], pts[4]) > dist(pts[9], pts[3]); 

    return f;
}

bool GestureEngine::checkHotzones(const cv::Point2f& indexTip, double timestamp, input::InputController& input) {
    bool inAnyZone = false;
    auto checkZone = [&](Hotzone& zone, auto action) {
        if (zone.rect.contains(indexTip)) {
            inAnyZone = true;
            if (zone.entryTime == 0.0) {
                zone.entryTime = timestamp;
            } else if (timestamp - zone.entryTime > 0.5 && !zone.isTriggered) {
                zone.isTriggered = true;
                action();
            }
        } else {
            zone.entryTime = 0.0;
            zone.isTriggered = false;
        }
    };

    checkZone(topRightZone_, [&](){ input.lockScreen(); });
    checkZone(bottomLeftZone_, [&](){ input.openStartMenu(); });
    
    return inAnyZone;
}

bool GestureEngine::processHands(const std::vector<BoxKp3>& handResults, 
                                 double timestamp,
                                 input::InputController& input,
                                 cv::Point2f& outLaserPos,
                                 bool& outIsLaser,
                                 bool& outToggleConversation) {
    bool rightHandFound = false;
    outIsLaser = false;
    outToggleConversation = false;

    for (const auto& hand : handResults) {
        if (hand.points.size() < 21) continue;
        
        std::vector<cv::Point2f> pts2d;
        for (auto& p : hand.points) pts2d.push_back(cv::Point2f(p.x, p.y));
        
        FingerStates f = detectFingers(pts2d);
        float thumb_index_dist = dist(pts2d[4], pts2d[8]);
        float thumb_middle_dist = dist(pts2d[4], pts2d[12]);
        
        float hand_size = std::max(1e-4f, dist(pts2d[0], pts2d[9]));
        auto calcConfidence = [](float d, float size) {
            float norm = d / size;
            // 0.25 -> 1.0 conf, 0.60 -> 0.0 conf
            return std::max(0.0f, std::min(1.0f, 1.0f - ((norm - 0.25f) / 0.35f)));
        };
        float pinchConf = calcConfidence(thumb_index_dist, hand_size);
        float middlePinchConf = calcConfidence(thumb_middle_dist, hand_size);
        
        bool isRightHand = pts2d[5].x < pts2d[17].x; 
        bool inHotzone = checkHotzones(cv::Point2f(pts2d[8].x, pts2d[8].y), timestamp, input);

        if (isRightHand) {
            rightHandFound = true;
            rightPinchConfidence_ = pinchConf;
            GestureState newState = GestureState::IDLE;

            bool isLaser = hand.rect.width < 0.15f; 
            outIsLaser = isLaser;

            if (pinchConf > 0.85f) {
                GestureState mapped = getMappedAction("right_hand", "pinch_index", GestureState::LEFT_CLICK);
                newState = isLaser ? mapped : GestureState::DRAG;
            } else if (middlePinchConf > 0.85f) {
                newState = getMappedAction("right_hand", "pinch_middle", GestureState::RIGHT_CLICK);
            } else if (f.index) {
                newState = GestureState::MOVE;
            }

            cv::Point2f screenPos = mapToScreen(pts2d[8].x, pts2d[8].y);
            screenPos.x = filterX_.filter(screenPos.x, timestamp);
            screenPos.y = filterY_.filter(screenPos.y, timestamp);
            
            // Cursor Deadzone to eliminate micro-jitter when holding still
            if (dist(screenPos, lastCursorPos_) > 2.0f) {
                lastCursorPos_ = screenPos;
            } else {
                screenPos = lastCursorPos_;
            }
            
            outLaserPos = screenPos;

            // --- Voice Assistant Toggle (Fist) ---
            bool isFist = !f.index && !f.middle && !f.ring && !f.pinky;
            std::string fistAction = "assistant_toggle";
            if (gestureConfig_.contains("right_hand") && gestureConfig_["right_hand"].contains("fist_hold")) {
                fistAction = gestureConfig_["right_hand"]["fist_hold"].value("action", "assistant_toggle");
            }
            float holdTime = getMappedFloat("right_hand", "fist_hold", "hold_time_seconds", 1.0f);

            if (isFist) {
                if (lastFistTime_ == 0.0) {
                    lastFistTime_ = timestamp;
                } else if (timestamp - lastFistTime_ > holdTime) {
                    if (fistAction == "assistant_toggle") {
                        outToggleConversation = true;
                    }
                    lastFistTime_ = timestamp + 2.0; // Cooldown
                }
            } else {
                if (timestamp > lastFistTime_) {
                    lastFistTime_ = 0.0;
                }
            }

            if (!isLaser) {
                if (newState == GestureState::MOVE && !inHotzone) {
                    input.setCursorPos(screenPos.x, screenPos.y);
                }
                if (newState == GestureState::RIGHT_CLICK && rightClickCooldown_ == 0 && !inHotzone) {
                    input.rightClick();
                    rightClickCooldown_ = 15;
                }
                if (newState == GestureState::DRAG && !inHotzone) {
                    dragHoldCounter_++;
                    input.setCursorPos(screenPos.x, screenPos.y);
                    if (dragHoldCounter_ > 10 && !isDragging_) {
                        input.leftClickDown();
                        isDragging_ = true;
                    }
                } else {
                    if (isDragging_) {
                        input.leftClickUp();
                        isDragging_ = false;
                    } else if (dragHoldCounter_ > 0 && dragHoldCounter_ <= 10 && !inHotzone) {
                        if (rightClickCooldown_ == 0) {
                            input.leftClick();
                            rightClickCooldown_ = 15;
                        }
                    }
                    dragHoldCounter_ = 0;
                }
            }
            
            rightState_ = newState;
            if (rightClickCooldown_ > 0) rightClickCooldown_--;

        } else { // Left Hand
            leftPinchConfidence_ = pinchConf;
            GestureState newState = GestureState::IDLE;
            float thumb_ring_dist = dist(pts2d[4], pts2d[16]);
            float ringPinchConf = calcConfidence(thumb_ring_dist, hand_size);

            if (pinchConf > 0.85f) {
                newState = getMappedAction("left_hand", "pinch_index", GestureState::SCROLL);
            } else if (middlePinchConf > 0.85f) {
                newState = getMappedAction("left_hand", "pinch_middle", GestureState::VOLUME);
            } else if (ringPinchConf > 0.85f) {
                newState = getMappedAction("left_hand", "pinch_ring", GestureState::SWIPE);
            } else if (f.thumb && !f.index && !f.middle && !f.ring && !f.pinky) {
                newState = getMappedAction("left_hand", "thumb_out", GestureState::MEDIA);
            }

            if (newState == GestureState::MEDIA && leftClickCooldown_ == 0) {
                input.mediaPlayPause();
                leftClickCooldown_ = 30; 
            }

            if (newState == GestureState::VOLUME) {
                if (leftState_ == GestureState::VOLUME) {
                    float vdy = pts2d[8].y - prevScrollPos_.y;
                    if (std::abs(vdy) > 0.015f) {
                        if (vdy < 0) {
                            input.volumeUp();
                        } else {
                            input.volumeDown();
                        }
                        prevScrollPos_ = pts2d[8];
                    }
                } else {
                    prevScrollPos_ = pts2d[8];
                }
            }

            if (newState == GestureState::SCROLL) {
                if (leftState_ == GestureState::SCROLL) {
                    float sdy = pts2d[8].y - prevScrollPos_.y;
                    if (std::abs(sdy) > 0.01) {
                        int scrollAmount = (sdy < 0 ? 1 : -1) * static_cast<int>(SCROLL_SENSITIVITY);
                        input.scroll(scrollAmount);
                    }
                }
                prevScrollPos_ = pts2d[8];
            }

            cv::Point2f wristPos = pts2d[0];
            if (newState == GestureState::SWIPE) {
                if (leftState_ == GestureState::SWIPE) {
                    float dx = wristPos.x - prevLeftWristPos_.x;
                    float dy = wristPos.y - prevLeftWristPos_.y;
                    if (std::abs(dx) > 0.05f || std::abs(dy) > 0.05f) {
                        if (leftSwipeCooldown_ == 0) {
                            if (std::abs(dx) > std::abs(dy)) {
                                if (dx < 0) input.browserBack();
                                else input.browserForward();
                            } else {
                                if (dy < 0) input.taskView();
                                else input.showDesktop();
                            }
                            leftSwipeCooldown_ = 30;
                            prevLeftWristPos_ = wristPos;
                        }
                    }
                } else {
                    prevLeftWristPos_ = wristPos;
                }
            } else {
                prevLeftWristPos_ = wristPos;
            }

            leftState_ = newState;

            if (leftClickCooldown_ > 0) leftClickCooldown_--;
            if (leftSwipeCooldown_ > 0) leftSwipeCooldown_--;
        }
    }

    if (!rightHandFound) {
        filterX_.reset();
        filterY_.reset();
        if (isDragging_) {
            input.leftClickUp();
            isDragging_ = false;
        }
    }

    return rightHandFound;
}

} // namespace gesture
} // namespace moonlight
