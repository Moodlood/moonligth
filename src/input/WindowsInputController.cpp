#include "WindowsInputController.h"
#include <windows.h>

namespace moonlight {
namespace input {

void WindowsInputController::moveCursor(int dx, int dy) {
    mouse_event(MOUSEEVENTF_MOVE, static_cast<DWORD>(dx), static_cast<DWORD>(dy), 0, 0);
}

void WindowsInputController::setCursorPos(int x, int y) {
    SetCursorPos(x, y);
}

void WindowsInputController::leftClick() {
    mouse_event(MOUSEEVENTF_LEFTDOWN | MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
}

void WindowsInputController::rightClick() {
    mouse_event(MOUSEEVENTF_RIGHTDOWN | MOUSEEVENTF_RIGHTUP, 0, 0, 0, 0);
}

void WindowsInputController::leftClickDown() {
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
}

void WindowsInputController::leftClickUp() {
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
}

void WindowsInputController::scroll(int amount) {
    mouse_event(MOUSEEVENTF_WHEEL, 0, 0, static_cast<DWORD>(amount), 0);
}

void WindowsInputController::browserBack() {
    keybd_event(VK_BROWSER_BACK, 0, 0, 0);
    keybd_event(VK_BROWSER_BACK, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::browserForward() {
    keybd_event(VK_BROWSER_FORWARD, 0, 0, 0);
    keybd_event(VK_BROWSER_FORWARD, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::volumeUp() {
    keybd_event(VK_VOLUME_UP, 0, 0, 0);
    keybd_event(VK_VOLUME_UP, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::volumeDown() {
    keybd_event(VK_VOLUME_DOWN, 0, 0, 0);
    keybd_event(VK_VOLUME_DOWN, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::mediaPlayPause() {
    keybd_event(VK_MEDIA_PLAY_PAUSE, 0, 0, 0);
    keybd_event(VK_MEDIA_PLAY_PAUSE, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::taskView() {
    keybd_event(VK_LWIN, 0, 0, 0);
    keybd_event(VK_TAB, 0, 0, 0);
    keybd_event(VK_TAB, 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_LWIN, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::showDesktop() {
    keybd_event(VK_LWIN, 0, 0, 0);
    keybd_event('D', 0, 0, 0);
    keybd_event('D', 0, KEYEVENTF_KEYUP, 0);
    keybd_event(VK_LWIN, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::wakeUp() {
    keybd_event(VK_SHIFT, 0, 0, 0);
    keybd_event(VK_SHIFT, 0, KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::openStartMenu() {
    keybd_event(VK_LWIN, MapVirtualKey(VK_LWIN, 0), KEYEVENTF_EXTENDEDKEY, 0);
    keybd_event(VK_LWIN, MapVirtualKey(VK_LWIN, 0), KEYEVENTF_EXTENDEDKEY | KEYEVENTF_KEYUP, 0);
}

void WindowsInputController::lockScreen() {
    LockWorkStation();
}

} // namespace input
} // namespace moonlight
