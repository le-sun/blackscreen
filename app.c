#include <windows.h>
#include <shellapi.h>
#include "resource.h"

#define WM_TRAYICON (WM_USER + 1)
#define ID_TRAY_EXIT 1001
#define ID_TRAY_TOGGLE 1002
#define HOTKEY_ID 1

HWND g_hwnd = NULL;
HINSTANCE g_hInstance = NULL;
NOTIFYICONDATA nid = {0};
BOOL g_isBlackScreenVisible = FALSE;
HMENU g_hTrayMenu = NULL;  // Reusable menu

void SizeToScreen(HWND hwnd) {
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0,
                 GetSystemMetrics(SM_CXSCREEN),
                 GetSystemMetrics(SM_CYSCREEN),
                 SWP_NOACTIVATE);
}

void ToggleBlackScreen(HWND hwnd) {
    if (g_isBlackScreenVisible) {
        ShowWindow(hwnd, SW_HIDE);
        g_isBlackScreenVisible = FALSE;
    } else {
        // Resolution or scaling may have changed since the window was created
        SizeToScreen(hwnd);
        ShowWindow(hwnd, SW_SHOW);
        SetForegroundWindow(hwnd);
        g_isBlackScreenVisible = TRUE;
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            // Register global hotkey (F14)
            if (!RegisterHotKey(hwnd, HOTKEY_ID, 0, VK_F14)) {
                MessageBox(hwnd,
                           "Could not register the F14 hotkey. "
                           "Another application may already be using it.",
                           "Black Screen", MB_OK | MB_ICONWARNING);
            }

            // Setup system tray icon with fallback
            nid.cbSize = sizeof(NOTIFYICONDATA);
            nid.hWnd = hwnd;
            nid.uID = 1;
            nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
            nid.uCallbackMessage = WM_TRAYICON;

            // Try custom icon first, fallback to system icon
            nid.hIcon = LoadIcon(g_hInstance, MAKEINTRESOURCE(IDI_MYICON));
            if (!nid.hIcon) {
                nid.hIcon = LoadIcon(NULL, IDI_APPLICATION);
            }

            lstrcpyn(nid.szTip, "Black Screen - Press F14", sizeof(nid.szTip));
            Shell_NotifyIcon(NIM_ADD, &nid);

            // Create reusable context menu
            g_hTrayMenu = CreatePopupMenu();
            AppendMenu(g_hTrayMenu, MF_STRING, ID_TRAY_TOGGLE, "Toggle Black Screen");
            AppendMenu(g_hTrayMenu, MF_STRING, ID_TRAY_EXIT, "Exit");
            break;

        case WM_HOTKEY:
            if (wParam == HOTKEY_ID) {
                ToggleBlackScreen(hwnd);
            }
            break;

        case WM_TRAYICON:
            if (lParam == WM_LBUTTONUP) {
                ToggleBlackScreen(hwnd);
            } else if (lParam == WM_RBUTTONUP) {
                POINT pt;
                GetCursorPos(&pt);
                SetForegroundWindow(hwnd);
                TrackPopupMenu(g_hTrayMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, NULL);
                // Required alongside SetForegroundWindow so the menu
                // dismisses when the user clicks elsewhere (KB Q135788)
                PostMessage(hwnd, WM_NULL, 0, 0);
            }
            break;

        case WM_COMMAND:
            switch (LOWORD(wParam)) {
                case ID_TRAY_TOGGLE:
                    ToggleBlackScreen(hwnd);
                    break;
                case ID_TRAY_EXIT:
                    // Destroy the window so WM_DESTROY cleanup runs
                    DestroyWindow(hwnd);
                    break;
            }
            break;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE && g_isBlackScreenVisible) {
                ToggleBlackScreen(hwnd);
            }
            break;

        case WM_LBUTTONDOWN:
            if (g_isBlackScreenVisible) {
                ToggleBlackScreen(hwnd);
            }
            break;

        case WM_SETCURSOR:
            // Hide the cursor while the black screen is up
            if (g_isBlackScreenVisible) {
                SetCursor(NULL);
                return TRUE;
            }
            return DefWindowProc(hwnd, msg, wParam, lParam);

        case WM_DESTROY:
            // Cleanup (icons from LoadIcon are shared and must not be destroyed)
            UnregisterHotKey(hwnd, HOTKEY_ID);
            Shell_NotifyIcon(NIM_DELETE, &nid);
            if (g_hTrayMenu) {
                DestroyMenu(g_hTrayMenu);
                g_hTrayMenu = NULL;
            }
            PostQuitMessage(0);
            break;

        default:
            return DefWindowProc(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    // Opt out of DPI virtualization so GetSystemMetrics returns real pixels;
    // otherwise the overlay can miss part of the screen at >100% scaling.
    // Per-monitor-v2 needs Win10 1703+, so resolve it dynamically and fall
    // back to system DPI awareness (Vista+) on older systems.
    typedef BOOL (WINAPI *SetDpiCtxFn)(HANDLE);
    SetDpiCtxFn setDpiCtx = (SetDpiCtxFn)(void *)GetProcAddress(
        GetModuleHandle("user32.dll"), "SetProcessDpiAwarenessContext");
    if (!setDpiCtx || !setDpiCtx((HANDLE)-4 /* PER_MONITOR_AWARE_V2 */)) {
        SetProcessDPIAware();
    }

    // Only allow one instance (two would fight over the tray icon and hotkey)
    HANDLE hMutex = CreateMutex(NULL, FALSE, "BlackScreenSingleInstanceMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return 0;
    }

    g_hInstance = hInstance;  // Store for global use
    const char CLASS_NAME[] = "BlackScreenClass";

    WNDCLASS wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);

    if (!RegisterClass(&wc)) {
        return 1;
    }

    // WS_EX_TOOLWINDOW keeps the overlay out of Alt+Tab
    g_hwnd = CreateWindowEx(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        CLASS_NAME,
        "Black Screen",
        WS_POPUP,
        0, 0,
        GetSystemMetrics(SM_CXSCREEN),
        GetSystemMetrics(SM_CYSCREEN),
        NULL, NULL, hInstance, NULL
    );
    if (!g_hwnd) {
        return 1;
    }

    MSG msg = {0};
    while (GetMessage(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    CloseHandle(hMutex);
    return (int)msg.wParam;
}
