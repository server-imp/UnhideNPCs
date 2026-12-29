#include "backends/imgui_impl_dx11.h"
#include "backends/imgui_impl_win32.h"
#include "hotkey.hpp"
#include "imgui.h"
#include "ui_input.hpp"
#include "unpc.hpp"

#include <filesystem>

namespace nexus
{
    void alertActiveProfile() {}

    void updateQuickAccessMenu() {}
} // namespace nexus

namespace re::gw2
{
    std::optional<TargetPlayerInfo> getTargetPlayerInfo()
    {
        return std::nullopt;
    }
} // namespace re::gw2

namespace unpc
{
    std::atomic_bool nexusPresent {};
    std::atomic_bool arcDpsPresent {};
    std::atomic_bool injected {};
    std::atomic_bool exit {};
    std::atomic_bool stopping {};

    std::optional<logging::Logger> logger;
    std::optional<Settings>        settings;
    std::optional<PlayerList>      playerList;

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
    uint32_t numNameTagsVisible {};
    uint32_t numNameTagsCulled {};

    std::shared_mutex             debugRenderMutex {};
    std::vector<DebugRenderEntry> debugRenderEntries {};
    const char*                   reason = "NONE";

    DebugRenderEntry::DebugRenderEntry(vec2 screenPos, bool isHidden, const char* text)
        : screenPos(screenPos), isHidden(isHidden), text(text)
    {
    }

    std::optional<PlayerId> getTargetPlayerId()
    {
        return std::nullopt;
    }

    std::optional<std::string> getTargetPlayerName()
    {
        return std::nullopt;
    }
} // namespace unpc

// The preview tool keeps an in-memory player list without crypto or file persistence.
void PlayerList::load()
{
    std::unique_lock lock(_mutex);
    _loaded = true;
}

void PlayerList::save() {}

bool PlayerList::addEntry(const PlayerId&, const std::string&, PlayerListAction, bool, bool)
{
    return false;
}

std::optional<PlayerListAction> PlayerList::findAction(const PlayerId&, bool, bool) const
{
    return std::nullopt;
}

std::optional<PlayerListDigest> PlayerList::digestFor(const PlayerId&) const
{
    return std::nullopt;
}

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

// The preview tool feeds ImGui directly and receives no window messages.
namespace ui::input
{
    bool onWndProc(HWND, UINT, WPARAM, LPARAM)
    {
        return false;
    }

    bool wantsKeyboard()
    {
        return false;
    }

    void replay() {}

    void publish() {}

    void reset() {}
} // namespace ui::input
