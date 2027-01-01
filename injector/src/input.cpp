#include "input.h"
#include <windows.h>

namespace {

HWND gWindow = nullptr;

bool Focused() {
    const HWND window = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId()) return false;
    gWindow = window;
    return true;
}

bool Extended(int key) {
    switch (key) {
    case VK_RCONTROL: case VK_RMENU: case VK_LWIN: case VK_RWIN: case VK_APPS:
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
    case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN: case VK_DIVIDE: case VK_NUMLOCK:
        return true;
    default:
        return false;
    }
}

void SendMouse(DWORD flags, DWORD data = 0, LONG dx = 0, LONG dy = 0) {
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dx = dx;
    input.mi.dy = dy;
    input.mi.mouseData = data;
    input.mi.dwFlags = flags;
    SendInput(1, &input, sizeof(input));
}

jboolean JNICALL IsDown(JNIEnv*, jclass, jint key) {
    return Focused() && (GetAsyncKeyState(key) & 0x8000) != 0;
}

void JNICALL Key(JNIEnv*, jclass, jint key, jboolean down) {
    if ((down && !Focused()) || !gWindow) return;
    const UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC);
    if (!scan) return;

    LPARAM data = 1 | (LPARAM(scan) << 16);
    if (Extended(key)) data |= LPARAM(1) << 24;
    if (!down) data |= LPARAM(0xC0000000);
    PostMessageW(gWindow, down ? WM_KEYDOWN : WM_KEYUP, WPARAM(key), data);
}

void JNICALL Button(JNIEnv*, jclass, jint button, jboolean down) {
    struct Flags { DWORD down, up, data; };
    static constexpr Flags kButtons[] = {
        {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP, 0},
        {MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_RIGHTUP, 0},
        {MOUSEEVENTF_MIDDLEDOWN, MOUSEEVENTF_MIDDLEUP, 0},
        {MOUSEEVENTF_XDOWN, MOUSEEVENTF_XUP, XBUTTON1},
        {MOUSEEVENTF_XDOWN, MOUSEEVENTF_XUP, XBUTTON2},
    };
    if (button < 0 || button >= 5 || (down && !Focused())) return;
    SendMouse(down ? kButtons[button].down : kButtons[button].up, kButtons[button].data);
}

void JNICALL Move(JNIEnv*, jclass, jint dx, jint dy) {
    if (Focused()) SendMouse(MOUSEEVENTF_MOVE, 0, dx, dy);
}

void JNICALL Scroll(JNIEnv*, jclass, jint notches) {
    if (Focused()) SendMouse(MOUSEEVENTF_WHEEL, DWORD(notches * WHEEL_DELTA));
}

JNINativeMethod Method(const char* name, const char* signature, void* function) {
    return {const_cast<char*>(name), const_cast<char*>(signature), function};
}

}

bool RegisterInput(JNIEnv* env, jclass type) {
    const JNINativeMethod methods[] = {
        Method("isDown", "(I)Z", reinterpret_cast<void*>(IsDown)),
        Method("key", "(IZ)V", reinterpret_cast<void*>(Key)),
        Method("button", "(IZ)V", reinterpret_cast<void*>(Button)),
        Method("move", "(II)V", reinterpret_cast<void*>(Move)),
        Method("scroll", "(I)V", reinterpret_cast<void*>(Scroll)),
    };
    return env->RegisterNatives(type, methods, 5) == JNI_OK;
}
