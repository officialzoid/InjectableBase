#include <lattice/lattice.h>
#include "inject.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <cmath>

namespace {

constexpr wchar_t kAppName[] = L"frog";
constexpr float kMinWinW = 560.0f;
constexpr float kMinWinH = 400.0f;
constexpr float kTopbarH = 38.0f;
constexpr float kCaptionBtnW = 46.0f;
constexpr float kResizeBorder = 6.0f;
constexpr float kButtonW = 168.0f;
constexpr float kButtonH = 46.0f;
constexpr UINT kInjectDone = WM_APP;
constexpr UINT_PTR kResetTimer = 1;

struct Label {
    const wchar_t* text = L"Inject";
    uint32_t color = 0xE6E6E8;
};

Label Describe(Status status) {
    switch (status) {
    case Status::Injected: return {L"Injected", 0x3FB950};
    case Status::AlreadyInjected: return {L"Already injected", 0xE3B341};
    case Status::NotFound: return {L"Open Minecraft", 0xE3B341};
    default: return {L"Failed", 0xFF7B72};
    }
}

struct App {
    LatContext gfx;
    float scale = 1.0f;
    LRESULT hover = HTNOWHERE;
    LRESULT pressed = HTNOWHERE;
    float mouseX = -1.0f;
    float mouseY = -1.0f;
    bool held = false;
    bool busy = false;
    Label label;

    bool OverButton() const {
        const float x = (gfx.width_dip() - kButtonW) * 0.5f;
        const float y = kTopbarH + (gfx.height_dip() - kTopbarH - kButtonH) * 0.5f;
        return mouseX >= x && mouseX < x + kButtonW && mouseY >= y && mouseY < y + kButtonH;
    }

    int Px(float dip) const { return int(std::lround(dip * scale)); }
};

bool IsCaptionButton(LRESULT hit) {
    return hit == HTMINBUTTON || hit == HTMAXBUTTON || hit == HTCLOSE;
}

void Redraw(HWND hwnd) {
    InvalidateRect(hwnd, nullptr, FALSE);
}

void ApplyDarkFrame(HWND hwnd) {
    const BOOL dark = TRUE;
    const DWORD roundCorners = 2;
    const MARGINS shadow = {0, 0, 0, 1};
    DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 33, &roundCorners, sizeof(roundCorners));
    DwmExtendFrameIntoClientArea(hwnd, &shadow);
}

void Render(App& app, HWND hwnd) {
    if (!app.gfx.is_ready()) return;
    const float w = app.gfx.width_dip();
    const float h = app.gfx.height_dip();
    const bool maximized = IsZoomed(hwnd);
    const bool active = GetForegroundWindow() == hwnd;
    const float b = maximized ? 0.0f : 1.0f;

    if (!maximized) {
        constexpr float ir = 7.0f;
        app.gfx.begin_frame(lat_rgb(0x2B2B2D));
        app.gfx.push_clip(b, b, w - b * 2.0f, kTopbarH - b);
        app.gfx.draw_rect(b, b, w - b * 2.0f, h - b * 2.0f, lat_rgb(0x111111), ir);
        app.gfx.pop_clip();
        app.gfx.push_clip(b, kTopbarH, w - b * 2.0f, h - kTopbarH - b);
        app.gfx.draw_rect(b, b, w - b * 2.0f, h - b * 2.0f, lat_rgb(0x161617), ir);
        app.gfx.pop_clip();
    } else {
        app.gfx.begin_frame(lat_rgb(0x111111));
        app.gfx.draw_rect(0, kTopbarH, w, h - kTopbarH, lat_rgb(0x161617));
    }

    float x = w - kCaptionBtnW * 3;
    auto button = [&](LRESULT id, const wchar_t* glyph) {
        const bool close = id == HTCLOSE;
        const bool down = app.pressed == id;
        const bool hot = down || app.hover == id;
        if (hot) {
            const uint32_t fill = close ? (down ? 0xB3271A : 0xC42B1C) : (down ? 0x202022 : 0x272729);
            app.gfx.draw_rect(x, b, close ? kCaptionBtnW - b : kCaptionBtnW, kTopbarH - b, lat_rgb(fill));
        }
        const uint32_t color = close && hot ? 0xFFFFFF : active ? 0xE8E8EC : 0x707075;
        app.gfx.draw_text(glyph, x, 0, kCaptionBtnW, kTopbarH, 10.0f, lat_rgb(color),
                          LatWeight::Regular, LatAlign::Center, LatFont::Icon);
        x += kCaptionBtnW;
    };
    button(HTMINBUTTON, L"\uE921");
    button(HTMAXBUTTON, maximized ? L"\uE923" : L"\uE922");
    button(HTCLOSE, L"\uE8BB");

    const float bx = (w - kButtonW) * 0.5f;
    const float by = kTopbarH + (h - kTopbarH - kButtonH) * 0.5f;
    const bool hovered = !app.busy && app.OverButton();
    const uint32_t fill = hovered ? (app.held ? 0x202021 : 0x2D2D2F) : 0x252526;
    app.gfx.draw_rect(bx, by, kButtonW, kButtonH, lat_rgb(fill), 18.0f);
    app.gfx.draw_text(app.label.text, bx, by, kButtonW, kButtonH, 14.0f, lat_rgb(app.label.color),
                      LatWeight::Regular, LatAlign::Center);

    app.gfx.end_frame();
}

LRESULT HitTest(const App& app, HWND hwnd, LPARAM lParam) {
    POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
    ScreenToClient(hwnd, &pt);
    RECT rc;
    GetClientRect(hwnd, &rc);

    if (!IsZoomed(hwnd)) {
        const int b = app.Px(kResizeBorder);
        const bool left = pt.x < b;
        const bool right = pt.x >= rc.right - b;
        const bool top = pt.y < b;
        const bool bottom = pt.y >= rc.bottom - b;
        if (top) return left ? HTTOPLEFT : right ? HTTOPRIGHT : HTTOP;
        if (bottom) return left ? HTBOTTOMLEFT : right ? HTBOTTOMRIGHT : HTBOTTOM;
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
    }

    if (pt.y >= app.Px(kTopbarH)) return HTCLIENT;
    const int w = app.Px(kCaptionBtnW);
    if (pt.x >= rc.right - w) return HTCLOSE;
    if (pt.x >= rc.right - w * 2) return HTMAXBUTTON;
    if (pt.x >= rc.right - w * 3) return HTMINBUTTON;
    return HTCAPTION;
}

DWORD WINAPI InjectWorker(void* window) {
    PostMessageW(static_cast<HWND>(window), kInjectDone, WPARAM(Inject()), 0);
    return 0;
}

void StartInject(App& app, HWND hwnd) {
    if (app.busy) return;
    KillTimer(hwnd, kResetTimer);
    HANDLE thread = CreateThread(nullptr, 0, InjectWorker, hwnd, 0, nullptr);
    app.busy = thread != nullptr;
    app.label = app.busy ? Label{L"Injecting"} : Describe(Status::Failed);
    if (thread) CloseHandle(thread);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!app) return DefWindowProcW(hwnd, msg, wParam, lParam);

    switch (msg) {
    case WM_NCCALCSIZE:
        if (!wParam) break;
        if (IsZoomed(hwnd)) {
            RECT& rc = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam)->rgrc[0];
            const int padding = GetSystemMetrics(SM_CXPADDEDBORDER);
            InflateRect(&rc, -(GetSystemMetrics(SM_CXSIZEFRAME) + padding),
                        -(GetSystemMetrics(SM_CYSIZEFRAME) + padding));
        }
        return 0;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lParam)->ptMinTrackSize = {app->Px(kMinWinW), app->Px(kMinWinH)};
        return 0;
    case WM_NCHITTEST:
        return HitTest(*app, hwnd, lParam);
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        Render(*app, hwnd);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            app->gfx.resize(LOWORD(lParam), HIWORD(lParam));
            Redraw(hwnd);
            UpdateWindow(hwnd);
        }
        return 0;
    case WM_DPICHANGED: {
        app->scale = HIWORD(wParam) / 96.0f;
        app->gfx.set_dpi_scale(app->scale);
        const RECT& rc = *reinterpret_cast<RECT*>(lParam);
        SetWindowPos(hwnd, nullptr, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        Redraw(hwnd);
        return 0;
    }
    case WM_ACTIVATE:
        Redraw(hwnd);
        break;
    case WM_NCMOUSEMOVE: {
        app->hover = IsCaptionButton(LRESULT(wParam)) ? LRESULT(wParam) : HTNOWHERE;
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE | TME_NONCLIENT, hwnd, 0};
        TrackMouseEvent(&track);
        app->mouseX = app->mouseY = -1.0f;
        Redraw(hwnd);
        break;
    }
    case WM_MOUSEMOVE: {
        app->mouseX = GET_X_LPARAM(lParam) / app->scale;
        app->mouseY = GET_Y_LPARAM(lParam) / app->scale;
        app->hover = app->pressed = HTNOWHERE;
        TRACKMOUSEEVENT track = {sizeof(track), TME_LEAVE, hwnd, 0};
        TrackMouseEvent(&track);
        Redraw(hwnd);
        return 0;
    }
    case WM_MOUSELEAVE:
        app->mouseX = app->mouseY = -1.0f;
        Redraw(hwnd);
        return 0;
    case WM_LBUTTONDOWN:
        if (app->OverButton()) {
            app->held = true;
            SetCapture(hwnd);
            Redraw(hwnd);
        }
        return 0;
    case WM_LBUTTONUP:
        if (app->held) {
            ReleaseCapture();
            if (app->OverButton()) StartInject(*app, hwnd);
            Redraw(hwnd);
        }
        return 0;
    case WM_CAPTURECHANGED:
        app->held = false;
        return 0;
    case kInjectDone:
        app->busy = false;
        app->label = Describe(Status(wParam));
        SetTimer(hwnd, kResetTimer, 2500, nullptr);
        Redraw(hwnd);
        return 0;
    case WM_TIMER:
        KillTimer(hwnd, kResetTimer);
        app->label = {};
        Redraw(hwnd);
        return 0;
    case WM_NCMOUSELEAVE:
        if (app->hover != HTNOWHERE || app->pressed != HTNOWHERE) {
            app->hover = app->pressed = HTNOWHERE;
            Redraw(hwnd);
        }
        break;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        if (!IsCaptionButton(LRESULT(wParam))) break;
        app->pressed = LRESULT(wParam);
        Redraw(hwnd);
        return 0;
    case WM_NCLBUTTONUP: {
        const LRESULT target = app->pressed;
        if (target == HTNOWHERE) break;
        app->pressed = HTNOWHERE;
        Redraw(hwnd);
        if (LRESULT(wParam) == target) {
            const WPARAM command = target == HTMINBUTTON ? SC_MINIMIZE
                                 : target == HTCLOSE     ? SC_CLOSE
                                 : IsZoomed(hwnd)        ? SC_RESTORE
                                                         : SC_MAXIMIZE;
            PostMessageW(hwnd, WM_SYSCOMMAND, command, 0);
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int showCommand) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"FrogWindow";
    RegisterClassExW(&wc);

    App app;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, kAppName, WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, nullptr, nullptr, instance, &app);
    if (!hwnd) return 1;

    app.scale = GetDpiForWindow(hwnd) / 96.0f;
    ApplyDarkFrame(hwnd);
    SetWindowPos(hwnd, nullptr, 0, 0, app.Px(kMinWinW), app.Px(kMinWinH),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);

    RECT rc;
    GetClientRect(hwnd, &rc);
    if (!app.gfx.init(hwnd, uint32_t(rc.right - rc.left), uint32_t(rc.bottom - rc.top), app.scale)) {
        MessageBoxW(hwnd, L"Direct3D 11 initialization failed.", kAppName, MB_ICONERROR);
        return 1;
    }

    ShowWindow(hwnd, showCommand);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    app.gfx.shutdown();
    return int(msg.wParam);
}