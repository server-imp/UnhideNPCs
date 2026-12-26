#include "ui_input.hpp"

#include "imgui.h"
#include "unpc.hpp"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace
{
    struct Message
    {
        HWND   hWnd {};
        UINT   msg {};
        WPARAM wParam {};
        LPARAM lParam {};

        // GetKeyState() only works on the thread that receives the messages
        bool ctrl {};
        bool shift {};
        bool alt {};
    };

    // Only reached if nothing is rendered for a while, e.g. while minimized.
    constexpr size_t kMaxQueued = 512;

    std::mutex          queueMutex {};
    std::deque<Message> queue {};

    std::atomic_bool wantMouse {};
    std::atomic_bool wantKeyboard {};
    std::atomic_bool wantText {};
    std::atomic_int  mouseCursor {ImGuiMouseCursor_Arrow};

    // Buttons pressed on the overlay, only used by the window thread.
    uint32_t buttonsDown {};

    bool ownsContext()
    {
        return unpc::mode == unpc::EMode::Proxy || unpc::mode == unpc::EMode::Injected;
    }

    bool isRelease(const UINT msg)
    {
        switch (msg)
        {
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP:
        case WM_XBUTTONUP:
        case WM_KEYUP:
        case WM_SYSKEYUP:
            return true;
        default:
            return false;
        }
    }

    // Identifies the button or key of a press or release, 0 for all other messages.
    uint32_t inputId(const UINT msg, const WPARAM wParam)
    {
        switch (msg)
        {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
        case WM_LBUTTONUP:
            return 0x10000;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONDBLCLK:
        case WM_RBUTTONUP:
            return 0x20000;
        case WM_MBUTTONDOWN:
        case WM_MBUTTONDBLCLK:
        case WM_MBUTTONUP:
            return 0x40000;
        case WM_XBUTTONDOWN:
        case WM_XBUTTONDBLCLK:
        case WM_XBUTTONUP:
            return HIWORD(wParam) == XBUTTON1 ? 0x80000 : 0x100000;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYUP:
            return static_cast<uint32_t>(wParam & 0xFFFF);
        default:
            return 0;
        }
    }

    void enqueue(const HWND hWnd, const UINT msg, const WPARAM wParam, const LPARAM lParam)
    {
        const Message message {.hWnd   = hWnd,
                               .msg    = msg,
                               .wParam = wParam,
                               .lParam = lParam,
                               .ctrl   = (GetKeyState(VK_CONTROL) & 0x8000) != 0,
                               .shift  = (GetKeyState(VK_SHIFT) & 0x8000) != 0,
                               .alt    = (GetKeyState(VK_MENU) & 0x8000) != 0};

        std::lock_guard lock(queueMutex);
        // Never drop a release, or the button or key would get stuck
        if (queue.size() < kMaxQueued || isRelease(msg))
        {
            queue.push_back(message);
        }
    }

    // The backend also tries this during the replay, but it only works on the window's thread.
    // Keeps us receiving the mouse when something is dragged out of the window.
    void updateMouseCapture(const HWND hWnd, const UINT msg, const WPARAM wParam)
    {
        const auto button = inputId(msg, wParam);
        if (isRelease(msg))
        {
            buttonsDown &= ~button;
            if (buttonsDown == 0 && GetCapture() == hWnd)
            {
                ReleaseCapture();
            }
            return;
        }

        const auto capture = GetCapture();
        if (capture != hWnd)
        {
            // Either nothing was pressed, or the capture was lost along with the releases
            buttonsDown = 0;
        }
        if (buttonsDown == 0 && !capture)
        {
            SetCapture(hWnd);
        }
        buttonsDown |= button;
    }

    // Has to be called by the window's thread as well.
    void applyMouseCursor()
    {
        auto name = IDC_ARROW;
        switch (mouseCursor.load())
        {
        case ImGuiMouseCursor_None:
            SetCursor(nullptr);
            return;
        case ImGuiMouseCursor_TextInput:
            name = IDC_IBEAM;
            break;
        case ImGuiMouseCursor_ResizeAll:
            name = IDC_SIZEALL;
            break;
        case ImGuiMouseCursor_ResizeEW:
            name = IDC_SIZEWE;
            break;
        case ImGuiMouseCursor_ResizeNS:
            name = IDC_SIZENS;
            break;
        case ImGuiMouseCursor_ResizeNESW:
            name = IDC_SIZENESW;
            break;
        case ImGuiMouseCursor_ResizeNWSE:
            name = IDC_SIZENWSE;
            break;
        case ImGuiMouseCursor_Hand:
            name = IDC_HAND;
            break;
        case ImGuiMouseCursor_NotAllowed:
            name = IDC_NO;
            break;
        default:
            break;
        }
        SetCursor(LoadCursor(nullptr, name));
    }
} // namespace

bool ui::input::onWndProc(const HWND hWnd, const UINT msg, const WPARAM wParam, const LPARAM lParam)
{
    switch (msg)
    {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONDBLCLK:
    case WM_XBUTTONDOWN:
    case WM_XBUTTONDBLCLK:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
    case WM_XBUTTONUP:
        // A release belongs to whoever got the press, even if the overlay was closed in between
        if (!wantMouse && !(isRelease(msg) && (buttonsDown & inputId(msg, wParam)) != 0))
        {
            return false;
        }
        updateMouseCapture(hWnd, msg, wParam);
        enqueue(hWnd, msg, wParam, lParam);
        return true;

    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        if (!wantMouse)
        {
            return false;
        }
        enqueue(hWnd, msg, wParam, lParam);
        return true;

    case WM_SETCURSOR:
        if (!wantMouse)
        {
            return false;
        }
        if (LOWORD(lParam) == HTCLIENT)
        {
            applyMouseCursor();
        }
        return true;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_CHAR:
    case WM_SYSCHAR:
        if (!wantKeyboard && !wantText)
        {
            return false;
        }
        enqueue(hWnd, msg, wParam, lParam);
        return wantText;

    case WM_KEYUP:
    case WM_SYSKEYUP:
        // Always, the key may have been pressed while the overlay had the focus
        enqueue(hWnd, msg, wParam, lParam);
        return false;

    default:
        return false;
    }
}

bool ui::input::wantsKeyboard()
{
    if (ownsContext())
    {
        return wantKeyboard || wantText;
    }

    if (!ImGui::GetCurrentContext())
    {
        return false;
    }

    const auto& io = ImGui::GetIO();
    return io.WantCaptureKeyboard || io.WantTextInput;
}

void ui::input::replay()
{
    std::deque<Message> messages;
    {
        std::lock_guard lock(queueMutex);

        // ImGui 1.80 only sees the state at the start of a frame. If something was pressed and
        // released since the last one, leave the release for the next frame so it is not missed.
        std::vector<uint32_t> pressed;
        while (!queue.empty())
        {
            const auto& message = queue.front();
            if (const auto id = inputId(message.msg, message.wParam); id != 0)
            {
                if (!isRelease(message.msg))
                {
                    pressed.push_back(id);
                }
                else if (std::ranges::find(pressed, id) != pressed.end())
                {
                    break;
                }
            }

            messages.push_back(message);
            queue.pop_front();
        }
    }

    for (const auto& message : messages)
    {
        ImGui_ImplWin32_WndProcHandler(message.hWnd, message.msg, message.wParam, message.lParam);

#if IMGUI_VERSION_NUM >= 18900
        // The backend has just submitted the modifiers as seen by this thread, which never has any
        if (inputId(message.msg, message.wParam) != 0)
        {
            auto& io = ImGui::GetIO();
            io.AddKeyEvent(ImGuiMod_Ctrl, message.ctrl);
            io.AddKeyEvent(ImGuiMod_Shift, message.shift);
            io.AddKeyEvent(ImGuiMod_Alt, message.alt);
        }
#endif
    }
}

void ui::input::publish()
{
    const auto& io = ImGui::GetIO();
    wantMouse      = io.WantCaptureMouse;
    wantKeyboard   = io.WantCaptureKeyboard;
    wantText       = io.WantTextInput;
    mouseCursor    = io.MouseDrawCursor ? ImGuiMouseCursor_None : ImGui::GetMouseCursor();
}

void ui::input::reset()
{
    {
        std::lock_guard lock(queueMutex);
        queue.clear();
    }
    wantMouse    = false;
    wantKeyboard = false;
    wantText     = false;
    mouseCursor  = ImGuiMouseCursor_Arrow;
    buttonsDown  = 0;
}
