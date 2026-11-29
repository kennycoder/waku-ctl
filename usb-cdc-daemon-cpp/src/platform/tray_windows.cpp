#include "tray.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>

namespace waku {

namespace {

constexpr UINT kTrayCallbackMsg = WM_USER + 1;
constexpr UINT kMenuIdOpen = 1001;
constexpr UINT kMenuIdQuit = 1002;

class WindowsTray final : public SystemTray {
public:
    ~WindowsTray() override { shutdown(); }

    bool init(std::function<void()> onOpen, std::function<void()> onQuit) override {
        onOpen_ = std::move(onOpen);
        onQuit_ = std::move(onQuit);

        HINSTANCE hInst = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &WindowsTray::wndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = L"WakuCtlTrayWindow";
        RegisterClassExW(&wc);

        hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"WakuTray", 0,
                                0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, this);
        if (!hwnd_) return false;

        nid_.cbSize = sizeof(nid_);
        nid_.hWnd = hwnd_;
        nid_.uID = 1;
        nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        nid_.uCallbackMessage = kTrayCallbackMsg;
        nid_.hIcon = LoadIconW(hInst, L"IDI_ICON1");
        if (!nid_.hIcon) {
            nid_.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
        }
        wcscpy_s(nid_.szTip, L"Waku Controller");

        Shell_NotifyIconW(NIM_ADD, &nid_);
        added_ = true;
        return true;
    }

    void pollEvents() override {
        MSG msg;
        while (PeekMessageW(&msg, hwnd_, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    void shutdown() override {
        if (added_) {
            Shell_NotifyIconW(NIM_DELETE, &nid_);
            added_ = false;
        }
        if (hwnd_) {
            DestroyWindow(hwnd_);
            hwnd_ = nullptr;
        }
    }

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        auto* self = reinterpret_cast<WindowsTray*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self && msg == kTrayCallbackMsg) {
            if (lParam == WM_LBUTTONDBLCLK || lParam == WM_LBUTTONUP) {
                if (self->onOpen_) self->onOpen_();
            } else if (lParam == WM_RBUTTONUP) {
                POINT pt;
                GetCursorPos(&pt);
                HMENU menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING, kMenuIdOpen, L"Open");
                AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(menu, MF_STRING, kMenuIdQuit, L"Exit");
                SetForegroundWindow(hwnd);
                UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
                DestroyMenu(menu);
                if (cmd == kMenuIdOpen && self->onOpen_) self->onOpen_();
                if (cmd == kMenuIdQuit && self->onQuit_) self->onQuit_();
            }
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    std::function<void()> onOpen_;
    std::function<void()> onQuit_;
    HWND hwnd_ = nullptr;
    NOTIFYICONDATAW nid_{};
    bool added_ = false;
};

} // namespace

std::unique_ptr<SystemTray> createSystemTray() {
    return std::make_unique<WindowsTray>();
}

} // namespace waku
