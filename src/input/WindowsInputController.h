#pragma once
#include "InputController.h"

namespace moonlight {
namespace input {

class WindowsInputController : public InputController {
public:
    WindowsInputController() = default;
    ~WindowsInputController() override = default;

    void moveCursor(int dx, int dy) override;
    void setCursorPos(int x, int y) override;
    void leftClick() override;
    void rightClick() override;
    void leftClickDown() override;
    void leftClickUp() override;
    void scroll(int amount) override;

    void browserBack() override;
    void browserForward() override;
    void volumeUp() override;
    void volumeDown() override;
    void mediaPlayPause() override;

    void taskView() override;
    void showDesktop() override;
    void wakeUp() override;
    void openStartMenu() override;
    void lockScreen() override;
};

} // namespace input
} // namespace moonlight
