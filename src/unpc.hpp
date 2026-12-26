#ifndef UNHIDENPCS_UNPC_HPP
#define UNHIDENPCS_UNPC_HPP
#pragma once
#include "MumbleLink.hpp"
#include "fw.hpp"
#include "gw2.hpp"
#include "hotkey.hpp"
#include "player_list.hpp"
#include "settings.hpp"

namespace unpc
{
    enum class EMode : int32_t
    {
        Unknown  = 0,
        Proxy    = 1,
        Injected = 2,
        Nexus    = 3,
        ArcDps   = 4
    };

    constexpr auto SIGNATURE = 1817724315;

    inline auto mode = EMode::Unknown;

    extern std::atomic_bool nexusPresent;
    extern std::atomic_bool arcDpsPresent;
    extern std::atomic_bool injected;
    extern std::atomic_bool exit;
    extern std::atomic_bool stopping;
    // Set if stop() could not finish safely: the module stays mapped until the game exits.
    extern std::atomic_bool pinned;

    extern std::optional<logging::Logger> logger;
    extern std::optional<Settings>        settings;
    extern std::optional<PlayerList>      playerList;
    extern HotkeyManager                  hotkeyManager;

    extern HANDLE      hMutex;
    extern HMODULE     hModule;
    extern HANDLE      hThread;
    extern std::string proxyModuleName;
    extern HMODULE     hProxyModule;

    extern MumbleLink* mumbleLink;

    extern uint32_t numPlayersVisible;
    extern uint32_t numPlayersCulled;
    extern uint32_t numMountsVisible;
    extern uint32_t numMountsCulled;
    extern uint32_t numPlayerOwnedVisible;
    extern uint32_t numPlayerOwnedCulled;
    extern uint32_t numNPCVisible;
    extern uint32_t numNPCCulled;
    extern uint32_t numNameTagsVisible;
    extern uint32_t numNameTagsCulled;

    struct DebugRenderEntry
    {
        vec2        screenPos;
        bool        isHidden;
        const char* text;

        DebugRenderEntry(vec2 screenPos, bool isHidden, const char* text);
    };

    extern std::shared_mutex             debugRenderMutex;
    extern std::vector<DebugRenderEntry> debugRenderEntries;

    void onHookTick();

    // used for the debug renderer to display reason why a character is displayed/hidden
    extern const char* reason;

    // This function may be called second, returning true means the character will be forced invisible
    bool shouldHide(const re::CharacterEntry& c, bool instanced);

    // This function is called first, returning true means the character will be forced visible
    // if returning false, it will go on to call shouldHide
    bool shouldShow(const re::CharacterEntry& c, bool instanced);

    // Returns the current target's player ID when the target is another player, without
    // exposing it to the UI beyond the lifetime of the call.
    std::optional<PlayerId> getTargetPlayerId();

    // Returns the current target's displayed player name when the target is another player.
    std::optional<std::string> getTargetPlayerName();

    void start();

    // Returns true if everything was torn down and the module can be unloaded. Otherwise all state
    // that may still be in use is kept alive and the module is pinned, so that releasing it is
    // harmless. Pass false if callbacks of the host are still running.
    bool stop(bool callbacksDrained = true);

    void entrypoint();
} // namespace unpc

#endif // UNHIDENPCS_UNPC_HPP
