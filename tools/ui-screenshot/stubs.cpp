#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include "hotkey.hpp"
#include "imgui.h"
#include "unpc.hpp"

#include <filesystem>

namespace unpc
{
    std::atomic_bool nexusPresent {};
    std::atomic_bool arcDpsPresent {};
    std::atomic_bool injected {};
    std::atomic_bool exit {};
    std::atomic_bool stopping {};

    std::optional<logging::Logger> logger;
    std::optional<Settings>        settings;
    std::optional<memory::Detour>  lodManagerUpdateHook;
    std::optional<memory::Detour>  worldToScreenHook;

    HotkeyManager hotkeyManager("", std::filesystem::path {});

    HANDLE      hMutex {};
    HMODULE     hModule {};
    HANDLE      hThread {};
    std::string proxyModuleName {};
    HMODULE     hProxyModule {};
    MumbleLink* mumbleLink {};

    uint32_t numPlayersVisible {};
    uint32_t numPlayersCulled {};
    uint32_t numMountsVisible {};
    uint32_t numMountsCulled {};
    uint32_t numPlayerOwnedVisible {};
    uint32_t numPlayerOwnedCulled {};
    uint32_t numNPCVisible {};
    uint32_t numNPCCulled {};

    std::shared_mutex             debugRenderMutex {};
    std::vector<DebugRenderEntry> debugRenderEntries {};
    const char*                   reason = "NONE";

    DebugRenderEntry::DebugRenderEntry(vec2 screenPos, bool isHidden, const char* text)
        : screenPos(screenPos), isHidden(isHidden), text(text)
    {
    }
} // namespace unpc

// The preview tool never persists hotkeys.
void HotkeyManager::save() {}

void HotkeyManager::load() {}

// No-op ImGui backend stubs. ui.cpp references these in its D3D path, which is not used
// by the preview tool.
bool ImGui_ImplDX11_Init(void*, void*)
{
    return true;
}

void ImGui_ImplDX11_Shutdown() {}

void ImGui_ImplDX11_NewFrame() {}

void ImGui_ImplDX11_RenderDrawData(ImDrawData*) {}

void ImGui_ImplDX11_InvalidateDeviceObjects() {}

bool ImGui_ImplWin32_Init(void*)
{
    return true;
}

void ImGui_ImplWin32_Shutdown() {}

void ImGui_ImplWin32_NewFrame() {}

LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM)
{
    return 0;
}
