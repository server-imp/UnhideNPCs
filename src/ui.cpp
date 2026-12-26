#include "ui.hpp"

#include "MumbleLink.hpp"
#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include "hook.hpp"
#include "imgui.h"
#include "unpc.hpp"

#include <shellapi.h>
#include <version.hpp>

#include "imgui_internal.h"

float ui::labelOffset = -1;
float ui::fieldWidth  = -1;

std::optional<std::unique_ptr<memory::hooks::D3D11>> ui::d3dHook {};
std::optional<memory::hooks::WndProc>                ui::wndProcHook {};

static std::atomic_bool ctrlDown {};

void ui::renderWindow()
{
    if (unpc::exit)
    {
        return;
    }
    if (!unpc::settings || !unpc::settings->loaded())
    {
        return;
    }
    if (!unpc::logger)
    {
        return;
    }

    bool       open       = unpc::settings->OverlayOpen.get();
    const bool startState = open;

    if (wasComboPressed({VK_LMENU, VK_LSHIFT, 'U'}))
    {
        open = !open;
        unpc::settings->OverlayOpen.set(open);
        if (!open)
        {
            unpc::hotkeyManager.stopCapturing();
        }
        return;
    }

    auto& io = ImGui::GetIO();

    if (!open)
    {
        return;
    }

    // Non-resizable: the width auto-sizes to fit the content column and the height is pinned
    // to a comfortable fixed value (the tab content scrolls within it). The window can be
    // moved, but not resized.
    ImGui::SetNextWindowSize(ImVec2(ui::contentWidth(), 620.0f));

    if (ImGui::Begin("UnhideNPCs [ ALT+SHIFT+U ]", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize))
    {
        {
            const auto window = ImGui::GetCurrentWindow();

            const auto   min = ImVec2(0.0f, 0.0f);
            const ImVec2 max = io.DisplaySize;

            ImVec2       pos  = window->Pos;
            const ImVec2 size = window->Size;

            auto clamped = false;

            if (pos.x < min.x)
            {
                pos.x   = min.x;
                clamped = true;
            }
            if (pos.y < min.y)
            {
                pos.y   = min.y;
                clamped = true;
            }
            if (pos.x + size.x > max.x)
            {
                pos.x   = max.x - size.x;
                clamped = true;
            }
            if (pos.y + size.y > max.y)
            {
                pos.y   = max.y - size.y;
                clamped = true;
            }

            if (clamped && !ImGui::GetCurrentContext()->MovingWindow)
            {
                ImGui::GetCurrentWindow()->Pos = pos;
            }
        }

        if (unpc::mode == unpc::EMode::Injected || unpc::mode == unpc::EMode::Proxy)
        {
            io.KeyCtrl = ctrlDown;
        }

        renderOptions();
    }
    ImGui::End();

    if (startState != open)
    {
        unpc::settings->OverlayOpen.set(open);
    }
}

static SHORT lastState[256] = {};

bool ui::wasKeyPressed(const int vKey)
{
    const SHORT current = GetAsyncKeyState(vKey);
    const bool  pressed = current & 0x8000 && !(lastState[vKey] & 0x8000);
    lastState[vKey]     = current;
    return pressed;
}

bool ui::wasComboPressed(const std::initializer_list<int>& combo)
{
    if (combo.size() < 1)
    {
        return false;
    }
    auto it = combo.begin();

    // All keys except the last must be currently down
    for (const auto end = combo.end() - 1; it != end; ++it)
    {
        if (!(GetAsyncKeyState(*it) & 0x8000))
        {
            return false;
        }
    }

    // The last key must have just been pressed
    return wasKeyPressed(*(combo.end() - 1));
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

uintptr_t ui::onWndProc(const HWND hWnd, const UINT msg, const WPARAM wParam, const LPARAM lParam)
{
    if (unpc::exit)
    {
        return msg;
    }

    if (!unpc::settings)
    {
        return msg;
    }

    if (!ImGui::GetCurrentContext())
    {
        return msg;
    }

    if (!unpc::hotkeyManager.onWndProc(hWnd, msg, wParam, lParam))
    {
        return 0;
    }

    if (msg == WM_KEYDOWN && wParam == VK_ESCAPE)
    {
        if (unpc::settings->OverlayOpen.get() && unpc::settings->CloseOnEscape.get())
        {
            unpc::settings->OverlayOpen.set(false);
            return 0;
        }
    }

    if (unpc::mode != unpc::EMode::Proxy && unpc::mode != unpc::EMode::Injected)
    {
        return msg;
    }

    if (msg == WM_KEYDOWN)
    {
        switch (wParam)
        {
        case VK_LCONTROL:
        case VK_RCONTROL:
        case VK_CONTROL:
        {
            ctrlDown = true;
            break;
        }
        default:
            break;
        }
    }
    else if (msg == WM_KEYUP)
    {
        switch (wParam)
        {
        case VK_LCONTROL:
        case VK_RCONTROL:
        case VK_CONTROL:
        {
            ctrlDown = false;
            break;
        }
        default:
            break;
        }
    }
    auto& io = ImGui::GetIO();

    if (msg == WM_MOUSEMOVE)
    {
        io.MousePos = ImVec2 {static_cast<float>(LOWORD(lParam)), static_cast<float>(HIWORD(lParam))};
    }

    if (io.WantCaptureMouse)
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
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL:
        case WM_SETCURSOR:
            ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
            return 0;
        default:
            break;
        }
    }

    if (io.WantCaptureKeyboard || io.WantTextInput)
    {
        switch (msg)
        {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
        case WM_CHAR:
        case WM_SYSCHAR:
            ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
            if (io.WantTextInput)
            {
                return 0;
            }
            break;
        default:
            break;
        }
    }

    if (msg == WM_KEYUP || msg == WM_SYSKEYUP)
    {
        ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
    }

    return msg;
}

u32 ui::onWndProcNexus(const HWND hWnd, const UINT msg, const WPARAM wParam, const LPARAM lParam)
{
    return onWndProc(hWnd, msg, wParam, lParam);
}

void ui::onD3DPresent()
{
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    renderWindow();

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
}

void ui::onD3DResizeBuffers(const memory::hooks::D3D11* hk, const bool pre)
{
    LOG_DBG("OnD3DResizeBuffers");

    if (pre)
    {
        ImGui_ImplDX11_InvalidateDeviceObjects();
    }
    else
    {
        ImGui_ImplDX11_Init(hk->device(), hk->context());
    }
}

void ui::applyTheme()
{
    ImGuiStyle& style = ImGui::GetStyle();

    style.WindowPadding     = ImVec2(12, 10);
    style.FramePadding      = ImVec2(6, 3);
    style.CellPadding       = ImVec2(6, 3);
    style.ItemSpacing       = ImVec2(8, 4);
    style.ItemInnerSpacing  = ImVec2(6, 4);
    style.TouchExtraPadding = ImVec2(0, 0);

    style.IndentSpacing = 20;
    style.ScrollbarSize = 14;
    style.GrabMinSize   = 10;

    style.WindowRounding    = 8;
    style.ChildRounding     = 6;
    style.FrameRounding     = 6;
    style.PopupRounding     = 6;
    style.ScrollbarRounding = 6;
    style.GrabRounding      = 6;
    style.TabRounding       = 6;

    style.WindowBorderSize = 1;
    style.ChildBorderSize  = 1;
    style.PopupBorderSize  = 1;
    style.FrameBorderSize  = 0;
    style.TabBorderSize    = 0;

    style.WindowTitleAlign = ImVec2(0.5f, 0.5f);
    style.ButtonTextAlign  = ImVec2(0.5f, 0.5f);

    const auto emeraldBright = ImVec4(0.20f, 0.85f, 0.65f, 1.00f);
    const auto emerald       = ImVec4(0.10f, 0.65f, 0.50f, 1.00f);
    const auto emeraldDim    = ImVec4(0.08f, 0.40f, 0.32f, 1.00f);
    const auto cyanMagic     = ImVec4(0.20f, 0.90f, 0.80f, 1.00f);
    const auto gold          = ImVec4(0.85f, 0.70f, 0.25f, 1.00f);
    const auto goldDim       = ImVec4(0.55f, 0.45f, 0.18f, 1.00f);
    const auto bgMid         = ImVec4(0.22f, 0.26f, 0.32f, 0.85f);
    const auto bgLight       = ImVec4(0.32f, 0.36f, 0.44f, 0.85f);
    const auto transparent   = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    const auto text          = ImVec4(0.85f, 0.90f, 0.88f, 1.00f);
    const auto textDim       = ImVec4(0.45f, 0.55f, 0.52f, 1.00f);

    ImVec4* colors = style.Colors;

    const auto windowBgPlain = ImVec4(0.07f, 0.08f, 0.10f, 0.75f);

    colors[ImGuiCol_Text]         = text;
    colors[ImGuiCol_TextDisabled] = textDim;

    // The main window keeps a translucent dark backdrop so it reads as a panel; the child
    // container regions and menu bar stay fully transparent (no stacking opaque boxes).
    colors[ImGuiCol_WindowBg] = windowBgPlain;
    colors[ImGuiCol_ChildBg]  = transparent;
    colors[ImGuiCol_PopupBg]  = bgMid;

    colors[ImGuiCol_Border]       = emeraldDim;
    colors[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);

    colors[ImGuiCol_FrameBg]        = bgMid;
    colors[ImGuiCol_FrameBgHovered] = emeraldDim;
    colors[ImGuiCol_FrameBgActive]  = emerald;

    colors[ImGuiCol_TitleBg]          = windowBgPlain;
    colors[ImGuiCol_TitleBgActive]    = emeraldDim;
    colors[ImGuiCol_TitleBgCollapsed] = windowBgPlain;

    colors[ImGuiCol_MenuBarBg] = transparent;

    colors[ImGuiCol_ScrollbarBg]          = transparent;
    colors[ImGuiCol_ScrollbarGrab]        = emeraldDim;
    colors[ImGuiCol_ScrollbarGrabHovered] = emerald;
    colors[ImGuiCol_ScrollbarGrabActive]  = emeraldBright;

    colors[ImGuiCol_CheckMark] = cyanMagic;

    colors[ImGuiCol_SliderGrab]       = emerald;
    colors[ImGuiCol_SliderGrabActive] = cyanMagic;

    colors[ImGuiCol_Button]        = emeraldDim;
    colors[ImGuiCol_ButtonHovered] = emerald;
    colors[ImGuiCol_ButtonActive]  = emeraldBright;

    colors[ImGuiCol_Header]        = emeraldDim;
    colors[ImGuiCol_HeaderHovered] = emerald;
    colors[ImGuiCol_HeaderActive]  = emeraldBright;

    colors[ImGuiCol_Tab]                = bgMid;
    colors[ImGuiCol_TabHovered]         = emerald;
    colors[ImGuiCol_TabActive]          = emeraldDim;
    colors[ImGuiCol_TabUnfocused]       = bgMid;
    colors[ImGuiCol_TabUnfocusedActive] = emeraldDim;

    colors[ImGuiCol_ResizeGrip]        = emeraldDim;
    colors[ImGuiCol_ResizeGripHovered] = emerald;
    colors[ImGuiCol_ResizeGripActive]  = emeraldBright;

    colors[ImGuiCol_Separator]        = goldDim;
    colors[ImGuiCol_SeparatorHovered] = gold;
    colors[ImGuiCol_SeparatorActive]  = gold;

    colors[ImGuiCol_TableHeaderBg]     = emeraldDim;
    colors[ImGuiCol_TableBorderStrong] = emeraldDim;
    colors[ImGuiCol_TableBorderLight]  = bgLight;
    colors[ImGuiCol_TableRowBg]        = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_TableRowBgAlt]     = ImVec4(1, 1, 1, 0.03f);

    colors[ImGuiCol_TextSelectedBg] = emeraldDim;

    colors[ImGuiCol_DragDropTarget] = cyanMagic;

    colors[ImGuiCol_NavHighlight]          = emeraldBright;
    colors[ImGuiCol_NavWindowingHighlight] = cyanMagic;
    colors[ImGuiCol_NavWindowingDimBg]     = ImVec4(0, 0, 0, 0.5f);
    colors[ImGuiCol_ModalWindowDimBg]      = ImVec4(0, 0, 0, 0.6f);
}

bool ui::onD3DStarted(const memory::hooks::D3D11* hk)
{
    LOG_DBG("OnD3DStarted");

    ImGui::CreateContext();
    ImGui_ImplWin32_Init(hk->hWnd());

    if (!ImGui_ImplDX11_Init(hk->device(), hk->context()))
    {
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    ImGuiIO& io = ImGui::GetIO();

    io.ConfigWindowsMoveFromTitleBarOnly = true; // move the overlay only by dragging its title bar

    io.IniFilename = "./addons/UnhideNPCs/imgui.ini";
    io.LogFilename = "./addons/UnhideNPCs/imgui.log";

    io.Fonts->Clear();
    ImFontConfig cfg {};
    cfg.SizePixels = unpc::settings->OverlayFontSize.get();
    io.FontDefault = io.Fonts->AddFontDefault(&cfg);
    io.Fonts->Build();

    ui::applyTheme();

    wndProcHook.emplace(hk->hWnd());
    wndProcHook->addCallback(onWndProc);
    if (!wndProcHook->enable())
    {
        wndProcHook.reset();
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        return false;
    }

    return true;
}

bool ui::onD3DShutdown(const memory::hooks::D3D11* hk)
{
    LOG_DBG("OnD3DShutdown");

    if (wndProcHook)
    {
        if (wndProcHook->enabled() && !wndProcHook->disable())
        {
            LOG_WARN("Leaving WndProc hook alive because it could not be removed");
            return false;
        }
        // The object itself is destroyed by unpc::stop(), once no thread can be inside of it.
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    return true;
}
