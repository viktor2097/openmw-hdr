#pragma once

// Keeps a borderless full-screen OpenGL window in desktop composition.
//
// OpenMW's "Fullscreen" and "Windowed Fullscreen" modes both give SDL a WS_POPUP window that covers its monitor
// exactly. The OpenGL driver presents such a window as exclusive full screen, past the compositor. The output is
// then owned by an 8-bit SDR surface, Windows turns HDR off on that monitor for as long as it lasts, and the
// DirectComposition visual the HDR frame is shown in has no compositor left to show it.
//
// A window of the same size and position without the WS_POPUP bit is not promoted. Nothing else about it
// changes: same rectangle, same client area, no border, still above the taskbar.
//
// Threading: OpenMW renders on a draw thread, so the add-on's per-frame code does not run on the thread that
// owns the window. Changing a window style from another thread sends messages to the owner and waits for it,
// and the owner is regularly waiting for the draw thread: that is a deadlock. The style is therefore only ever
// changed on the window's own thread, either directly when Update() happens to be called there, or from a
// message hook on that thread which Update() wakes with a posted message. Nothing here blocks the caller.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>

namespace omwhdr::fullscreen_guard
{
    namespace detail
    {
        inline std::atomic<HWND> g_hwnd{ nullptr };          // window being looked after
        inline std::atomic<bool> g_wanted{ false };          // true: keep WS_POPUP off; false: put it back
        inline std::atomic<bool> g_cleared{ false };         // WS_POPUP is off because of us
        inline std::atomic<uint32_t> g_clearCount{ 0 };
        inline std::atomic<uint32_t> g_restoreCount{ 0 };
        inline std::atomic<ULONGLONG> g_lastPostTick{ 0 };
        inline std::atomic<HHOOK> g_getMessageHook{ nullptr };
        inline std::atomic<HHOOK> g_callWndRetHook{ nullptr };
        inline std::atomic<DWORD> g_hookThread{ 0 };
        inline constexpr WPARAM kMessageKey = 0x4F4D5748; // tells our posted message from anyone else's use of the id

        inline UINT GuardMessage()
        {
            static const UINT id = RegisterWindowMessageW(L"OpenMWTrueHdr.FullscreenGuard");
            return id;
        }

        inline bool CoversItsMonitor(HWND hwnd)
        {
            RECT rect{};
            if (IsIconic(hwnd) || !GetWindowRect(hwnd, &rect))
                return false;
            const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL);
            MONITORINFO info{};
            info.cbSize = sizeof(info);
            if (!monitor || !GetMonitorInfoW(monitor, &info))
                return false;
            return EqualRect(&rect, &info.rcMonitor) != FALSE;
        }

        // A top-level borderless popup exactly the size of its monitor: what the driver takes for exclusive full screen.
        inline bool NeedsClearing(HWND hwnd, LONG_PTR style)
        {
            return (style & WS_POPUP) != 0 && (style & (WS_CAPTION | WS_CHILD)) == 0 &&
                   GetAncestor(hwnd, GA_ROOT) == hwnd && IsWindowVisible(hwnd) && CoversItsMonitor(hwnd);
        }

        // Still the borderless window we left behind. If it has a caption by now the game has gone windowed and
        // set its own style, and there is nothing of ours to undo.
        inline bool CanRestore(LONG_PTR style)
        {
            return (style & (WS_POPUP | WS_CAPTION | WS_CHILD)) == 0;
        }

        inline void ApplyStyle(HWND hwnd, LONG_PTR style)
        {
            SetWindowLongPtrW(hwnd, GWL_STYLE, style);
            SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }

        // Must run on the thread that owns hwnd.
        inline void ApplyOnWindowThread(HWND hwnd)
        {
            if (!IsWindow(hwnd))
                return;
            const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            if (g_wanted.load())
            {
                if (NeedsClearing(hwnd, style))
                {
                    g_cleared.store(true);
                    ApplyStyle(hwnd, style & ~static_cast<LONG_PTR>(WS_POPUP));
                    g_clearCount.fetch_add(1);
                }
            }
            else if (g_cleared.exchange(false) && CanRestore(style))
            {
                ApplyStyle(hwnd, style | WS_POPUP);
                g_restoreCount.fetch_add(1);
            }
        }

        inline void PostRequest(HWND hwnd)
        {
            PostMessageW(hwnd, GuardMessage(), kMessageKey, 0);
        }

        // Runs on the window's thread when it takes a message off its queue.
        inline LRESULT CALLBACK GetMessageHook(int code, WPARAM wParam, LPARAM lParam)
        {
            if (code == HC_ACTION && wParam == PM_REMOVE)
            {
                MSG* msg = reinterpret_cast<MSG*>(lParam);
                if (msg && msg->message == GuardMessage() && msg->wParam == kMessageKey && msg->hwnd == g_hwnd.load())
                {
                    ApplyOnWindowThread(msg->hwnd);
                    msg->message = WM_NULL; // the game never sees it
                }
            }
            return CallNextHookEx(nullptr, code, wParam, lParam);
        }

        // Runs on the window's thread after the window has handled a sent message. SDL puts WS_POPUP back when it
        // re-enters full screen (after Alt-Tab in "Fullscreen" mode, or a mode change in the options). Catch that
        // here rather than a frame or two later, so that no frame is presented in between.
        inline LRESULT CALLBACK CallWndRetHook(int code, WPARAM wParam, LPARAM lParam)
        {
            if (code == HC_ACTION)
            {
                const CWPRETSTRUCT* ret = reinterpret_cast<const CWPRETSTRUCT*>(lParam);
                if (ret && ret->hwnd == g_hwnd.load() && g_wanted.load() &&
                    ((ret->message == WM_STYLECHANGED && ret->wParam == static_cast<WPARAM>(GWL_STYLE)) ||
                     ret->message == WM_WINDOWPOSCHANGED) &&
                    NeedsClearing(ret->hwnd, GetWindowLongPtrW(ret->hwnd, GWL_STYLE)))
                {
                    // Not from inside the game's own style change: leave it to the top of the message loop.
                    PostRequest(ret->hwnd);
                }
            }
            return CallNextHookEx(nullptr, code, wParam, lParam);
        }

        inline void RemoveHooks()
        {
            if (const HHOOK hook = g_getMessageHook.exchange(nullptr))
                UnhookWindowsHookEx(hook);
            if (const HHOOK hook = g_callWndRetHook.exchange(nullptr))
                UnhookWindowsHookEx(hook);
            g_hookThread.store(0);
        }

        inline void EnsureHooks(DWORD windowThread)
        {
            if (g_hookThread.load() == windowThread && g_getMessageHook.load())
                return;
            RemoveHooks();
            g_getMessageHook.store(SetWindowsHookExW(WH_GETMESSAGE, GetMessageHook, nullptr, windowThread));
            g_callWndRetHook.store(SetWindowsHookExW(WH_CALLWNDPROCRET, CallWndRetHook, nullptr, windowThread));
            g_hookThread.store(windowThread);
        }
    }

    // Call when the window is first known and then once per frame, from any thread. `wanted` says whether HDR
    // presentation is switched on; when it is not, a window changed earlier gets its WS_POPUP back.
    inline void Update(HWND hwnd, bool wanted)
    {
        using namespace detail;
        if (!hwnd)
            return;

        if (g_hwnd.exchange(hwnd) != hwnd)
            g_cleared.store(false); // a different window: the old one and whatever we did to it are gone
        g_wanted.store(wanted);

        const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
        const bool work = wanted ? NeedsClearing(hwnd, style) : g_cleared.load();
        if (!work)
            return;

        DWORD process = 0;
        const DWORD windowThread = GetWindowThreadProcessId(hwnd, &process);
        if (windowThread == 0 || process != GetCurrentProcessId())
            return;

        // From here on this is a full-screen window of the kind SDL keeps re-styling: watch it.
        EnsureHooks(windowThread);

        if (windowThread == GetCurrentThreadId())
        {
            ApplyOnWindowThread(hwnd);
            return;
        }

        // Ask the window's thread, and ask again if it has not got round to it.
        const ULONGLONG now = GetTickCount64();
        if (now - g_lastPostTick.load() >= 50)
        {
            g_lastPostTick.store(now);
            PostRequest(hwnd);
        }
    }

    // Puts WS_POPUP back if it is still ours to put back, and removes the hooks. Waits a moment for the window's
    // thread when called from another one, but never for long: at exit that thread is usually waiting for us.
    inline void Shutdown()
    {
        using namespace detail;
        const HWND hwnd = g_hwnd.load();
        g_wanted.store(false);
        if (hwnd && g_cleared.load() && IsWindow(hwnd))
        {
            if (GetWindowThreadProcessId(hwnd, nullptr) == GetCurrentThreadId())
            {
                ApplyOnWindowThread(hwnd);
            }
            else if (g_getMessageHook.load())
            {
                PostRequest(hwnd);
                // By the clock, not by a count of sleeps: Sleep(1) lasts a whole timer tick.
                const ULONGLONG deadline = GetTickCount64() + 50;
                while (g_cleared.load() && GetTickCount64() < deadline)
                    Sleep(1);
            }
        }
        RemoveHooks();
        g_cleared.store(false);
        g_hwnd.store(nullptr);
    }

    // How often WS_POPUP has been taken off / put back so far, for logging and for re-checking the HDR state.
    inline uint32_t ClearCount() { return detail::g_clearCount.load(); }
    inline uint32_t RestoreCount() { return detail::g_restoreCount.load(); }
    inline bool IsCleared() { return detail::g_cleared.load(); }
}
