#pragma once

namespace moonlight {
namespace input {

class InputController {
public:
    virtual ~InputController() = default;

    // Mouse controls
    virtual void moveCursor(int dx, int dy) = 0;
    virtual void setCursorPos(int x, int y) = 0;
    virtual void leftClick() = 0;
    virtual void rightClick() = 0;
    virtual void leftClickDown() = 0;
    virtual void leftClickUp() = 0;
    virtual void scroll(int amount) = 0;

    // Media & Navigation
    virtual void browserBack() = 0;
    virtual void browserForward() = 0;
    virtual void volumeUp() = 0;
    virtual void volumeDown() = 0;
    virtual void mediaPlayPause() = 0;

    // System Navigation
    virtual void taskView() = 0;
    virtual void showDesktop() = 0;
    virtual void wakeUp() = 0;
    virtual void openStartMenu() = 0;
    virtual void lockScreen() = 0;
};

} // namespace input
} // namespace moonlight
