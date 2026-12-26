#include "unpc.hpp"
#include <version.hpp>

#include <MinHook.h>

#include "hook.hpp"
#include "hotkey.hpp"
#include "integration/nexus.hpp"
#include "ui.hpp"

using namespace std::chrono_literals;
using namespace memory;

using namespace unpc;

std::atomic_bool               unpc::nexusPresent {};
std::atomic_bool               unpc::arcDpsPresent {};
std::atomic_bool               unpc::injected {};
std::atomic_bool               unpc::exit {};
std::atomic_bool               unpc::stopping {};
std::atomic_bool               unpc::pinned {};
std::optional<logging::Logger> unpc::logger;
std::optional<Settings>        unpc::settings;
std::optional<PlayerList>      unpc::playerList;

HotkeyManager unpc::hotkeyManager("ArenaNet_Gr_Window_Class",
                                  std::filesystem::current_path() / "addons" / "UnhideNPCs" / "hotkeys.json");
HANDLE        unpc::hMutex {};
HMODULE       unpc::hModule {};

HANDLE unpc::hThread {};

std::string unpc::proxyModuleName {};
HMODULE     unpc::hProxyModule {};
MumbleLink* unpc::mumbleLink {};

uint32_t unpc::numPlayersVisible {};
uint32_t unpc::numPlayersCulled {};
uint32_t unpc::numMountsVisible {};
uint32_t unpc::numMountsCulled {};
uint32_t unpc::numPlayerOwnedVisible {};
uint32_t unpc::numPlayerOwnedCulled {};
uint32_t unpc::numNPCVisible {};
uint32_t unpc::numNPCCulled {};
uint32_t unpc::numNameTagsVisible {};
uint32_t unpc::numNameTagsCulled {};

DebugRenderEntry::DebugRenderEntry(vec2 screenPos, bool isHidden, const char* text)
    : screenPos(screenPos), isHidden(isHidden), text(text)
{
}

std::shared_mutex             unpc::debugRenderMutex {};
std::vector<DebugRenderEntry> unpc::debugRenderEntries {};

std::optional<PlayerId> unpc::getTargetPlayerId()
{
    const auto info = re::gw2::getTargetPlayerInfo();
    if (!info)
    {
        return std::nullopt;
    }

    return PlayerId {info->idHi, info->idLo};
}

std::optional<std::string> unpc::getTargetPlayerName()
{
    const auto info = re::gw2::getTargetPlayerInfo();
    if (!info || info->name.empty())
    {
        return std::nullopt;
    }

    return info->name;
}

static void hotkeyCallback(const std::string& id)
{
    if (!settings)
    {
        return;
    }

    auto lambda = [id](fw::Settings& settings)
    {
        for (auto& _setting : settings.settings())
        {
            auto matched = false;

            std::visit(
                [&](auto&& setting)
                {
                    using T = std::decay_t<decltype(*setting)>;
                    if constexpr (!std::is_same_v<T, fw::Setting<bool>>)
                    {
                        return;
                    }
                    if (id == setting->name())
                    {
                        setting->set(!setting->get());
                        matched = true;
                    }
                },
                _setting);

            if (matched)
            {
                LOG_INFO("Hotkey triggered: {}", id);
                return true;
            }
        }
        return false;
    };

    if (lambda(*settings) || lambda(settings->profile()))
    {
        return;
    }

    if (id == "ForceVisibility")
    {
        ++re::forceVisibility;
    }
    else if (id == "ToggleOverlay")
    {
        if (settings->OverlayOpen.get() && hotkeyManager.isCapturing())
        {
            hotkeyManager.stopCapturing();
        }

        settings->OverlayOpen.set(!settings->OverlayOpen.get());
    }
    else if (id == "SwitchProfile")
    {
        auto idx = settings->ActiveProfile.get();
        ++idx;
        if (idx >= static_cast<int>(settings->children().size()))
        {
            idx = 0;
        }
        if (idx != settings->ActiveProfile.get())
        {
            settings->ActiveProfile.set(idx);
            settings->needSave();
            ++re::forceVisibility;
            nexus::alertActiveProfile();
        }
    }
}

static void initializeHotkeys()
{
    auto lambda = [](fw::Settings& settings)
    {
        for (auto& _setting : settings.settings())
        {
            std::visit(
                [&](auto&& setting)
                {
                    using T = std::decay_t<decltype(*setting)>;
                    if constexpr (!std::is_same_v<T, fw::Setting<bool>>)
                    {
                        return;
                    }

                    hotkeyManager.registerHotkey(setting->name(), setting->description());
                },
                _setting);
        }
    };

    hotkeyManager.registerHotkey("ForceVisibility", "Force Visibility");
    hotkeyManager.registerHotkey("ToggleOverlay", "Alt. Overlay Toggle");
    hotkeyManager.registerHotkey("SwitchProfile", "Switches to the next profile");

    lambda(*settings);
    lambda(settings->profile());

    hotkeyManager.registerCallback(hotkeyCallback);
    hotkeyManager.load();
}

static bool checkGameBuild()
{
    static std::atomic<uint32_t> loggedGameBuild {};
    if (!mumbleLink)
    {
        return false;
    }

    const auto buildId = mumbleLink->getContext().buildId;
    if (buildId == 0)
    {
        return false;
    }

    if (loggedGameBuild.exchange(buildId, std::memory_order_acq_rel) != buildId)
    {
        LOG_INFO("Game build: {}", buildId);
    }
    return true;
}

static bool initialize()
{
    if (!mumbleLink)
    {
        mumbleLink = mode == EMode::Nexus ? nexus::getMumbleLink() : getMumbleLink();
        if (!mumbleLink)
        {
            LOG_ERR("MumbleLink Failed");
            return false;
        }
    }

    // MumbleLink may be mapped before the game has populated its context; if
    // the build id is not available yet, onHookTick retries once it is.
    checkGameBuild();

    settings.emplace(std::filesystem::current_path() / "addons" / "UnhideNPCs" / "settings.json");
    if (!settings->loaded())
    {
        LOG_ERR("Settings Failed");
        return false;
    }

    playerList.emplace(std::filesystem::current_path() / "addons" / "UnhideNPCs" / "player-list.json");
    playerList->load();

    if (auto& profile = settings->profile(); profile.HideOffScreen.get())
    {
        if (!profile.UnhidePlayers.get())
        {
            profile.UnhidePlayers.set(true);
        }
        if (!profile.UnhideNPCs.get())
        {
            profile.UnhideNPCs.set(true);
        }
        if (!profile.PlayerOwned.get())
        {
            profile.PlayerOwned.set(true);
        }
    }

    if (settings->ForceConsole.get())
    {
        logger->setConsole(true);
    }

    Module game {};
    if (!Module::tryGetByName("Gw2-64.exe", game))
    {
        game = Module::getMain();
        LOG_ERR("Unable to find \"Gw2-64.exe\", using fallback module: \"{}\"", game.name());
    }

    if (!re::initializeHooks(game) || !re::enableHooks())
    {
        return false;
    }

    initializeHotkeys();
    game.clear();

    return true;
}

void unpc::onHookTick()
{
    if (exit)
    {
        return;
    }

    if (!settings || !settings->loaded())
    {
        return;
    }

    checkGameBuild();

    hotkeyManager.update();
    settings->save();
    if (playerList)
    {
        playerList->save();
    }

    if (mode != EMode::Injected && mode != EMode::Proxy)
    {
        return;
    }

    // stop() must not miss an overlay that is created while it is running
    if (stopping)
    {
        return;
    }

    const bool loadingScreen = re::isLoadingScreen();
    const bool uiVersion     = mumbleLink && mumbleLink->uiVersion == 2;

    if (loadingScreen || uiVersion)
    {
        // If loading wait 3 seconds, otherwise initialize overlay straight away
        static uint64_t initialTick = GetTickCount64() - (uiVersion ? 3000 : 0);
        if (GetTickCount64() - initialTick < 3000)
        {
            return;
        }
        initialTick = GetTickCount64();

        if (!ui::d3dHook && (mode == EMode::Proxy || mode == EMode::Injected))
        {
            ui::d3dHook = hooks::D3D11::create("ArenaNet_Gr_Window_Class",
                                               "",
                                               ui::onD3DPresent,
                                               ui::onD3DResizeBuffers,
                                               ui::onD3DStarted,
                                               ui::onD3DShutdown);

            if (!ui::d3dHook || !ui::d3dHook.value()->enable())
            {
                LOG_INFO("Overlay Not OK");
            }
            else
            {
                LOG_INFO("Overlay OK");
            }
        }
    }
}

void unpc::start()
{
    const auto start = std::chrono::high_resolution_clock::now();

    if (settings && logger && re::lodManagerUpdateHook && re::lodManagerUpdateHook->enabled())
    {
        return;
    }

    if (pinned)
    {
        return;
    }

    // the module can stay mapped between a stop and the next start
    unpc::exit     = false;
    unpc::stopping = false;

#ifdef BUILDING_ON_GITHUB
    auto logLevel = logging::LogLevel::Info;
#else
    auto logLevel = logging::LogLevel::Debug;
#endif

    logger.emplace(
        "UnhideNPCs", std::filesystem::current_path() / "addons" / "UnhideNPCs" / "unhidenpcs.log", logLevel);

    LOG_INFO("Starting");
    LOG_INFO("Version {}", version::STRING);

    if (injected)
    {
        LOG_INFO("Mode: Injected");
        mode = EMode::Injected;
    }
    else if (hProxyModule)
    {
        LOG_INFO("Mode: Proxy({})", proxyModuleName);
        mode = EMode::Proxy;
    }
    else if (nexusPresent && util::isModuleInAnyDirsRelativeToExe(hModule, {"addons"}))
    {
        LOG_INFO("Mode: Nexus");
        mode = EMode::Nexus;
        logger->registerCallback(nexus::logCallback);
    }
    else if (arcDpsPresent && util::isModuleInAnyDirsRelativeToExe(hModule, {"", "bin64"}))
    {
        LOG_INFO("Mode: ArcDPS");
        mode = EMode::ArcDps;
    }
    else
    {
        LOG_INFO("Mode: Unknown");
        mode = EMode::Unknown;
        exit = true;
        return;
    }

    const auto result   = initialize();
    const auto end      = std::chrono::high_resolution_clock::now();
    auto       duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

    if (!result)
    {
        LOG_ERR("Initialization failed");
        exit = true;
        return;
    }

    LOG_INFO("Started in {}ms", duration);
}

// Keeps the module mapped until the process exits.
static void pinModule()
{
    unpc::pinned = true;
    unpc::exit   = true;

    HMODULE module {};
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCSTR>(&pinModule),
                            &module))
    {
        LOG_ERR("Failed to pin module: {}", GetLastError());
    }
}

bool unpc::stop(const bool callbacksDrained)
{
    LOG_INFO("Stopping");

    const bool lodHookEnabled = re::lodManagerUpdateHook && re::lodManagerUpdateHook->enabled();

    // invalidate character states so that the game will apply its own settings
    if (lodHookEnabled)
    {
        ++re::forceInvalidate;
    }
    stopping.store(true, std::memory_order_release);

    if (lodHookEnabled)
    {
        const auto invalidationDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(5000);
        while (re::forceInvalidate.load(std::memory_order_acquire) > 0
               && std::chrono::steady_clock::now() < invalidationDeadline)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        if (re::forceInvalidate.exchange(0, std::memory_order_acq_rel) > 0)
        {
            LOG_WARN("Timed out waiting for character invalidation");
        }
    }

    bool safe = callbacksDrained;
    if (!callbacksDrained)
    {
        LOG_WARN("Host callbacks are still running");
    }

    // The RE hooks go first: the LOD hook is what creates the overlay.
    if (!re::disableHooks())
    {
        safe = false;
    }

    // If the LOD hook is still running it may be using d3dHook, leave the overlay alone then.
    const bool lodHookActive = re::lodManagerUpdateHook && re::lodManagerUpdateHook->enabled();
    if (!lodHookActive && ui::d3dHook)
    {
        auto* hook = ui::d3dHook->get();
        if ((hook->enabled() && !hook->disable()) || !hook->inactive())
        {
            LOG_WARN("Overlay hooks could not be removed");
            safe = false;
        }
    }

    // Threads can still be entering or leaving a detour without being counted as in flight.
    if (safe && !waitForQuiescence(reinterpret_cast<const void*>(&pinModule)))
    {
        safe = false;
    }

    if (logger && mode == EMode::Nexus)
    {
        logger->unregisterCallback(nexus::logCallback);
    }

    if (!safe)
    {
        LOG_ERR("Unable to unload safely, staying in memory until the game is restarted");
        pinModule();
        return false;
    }

    // Nothing can reach our code anymore. Destroy the hooks while MinHook is still initialized.
    ui::wndProcHook.reset();
    ui::d3dHook.reset();
    MH_Uninitialize();

    settings.reset();
    playerList.reset();

    if (mumbleLink && mode != EMode::Nexus)
    {
        UnmapViewOfFile(mumbleLink);
        mumbleLink = nullptr;
    }

    util::closeHandle(hMutex);

    LOG_INFO("Goodbye");
    logger.reset();
    return true;
}

void unpc::entrypoint()
{
    // need to use CreateThread because for some reason std::thread doesn't allow the dll to unload cleanly
    hThread = CreateThread(
        nullptr,
        0,
        [](PVOID) -> DWORD
        {
            start();

            while (!exit)
            {
                if (injected && ui::wasKeyPressed(VK_END))
                {
                    exit = true;
                    break;
                }

                Sleep(250);
            }

            stop();

            util::closeHandle(hThread);

            // As a proxy this releases the additional reference taken in DllMain. It may be the last
            // one in either case, so we can not return to our own code afterwards. If stop() failed
            // the module is pinned and stays mapped.
            FreeLibraryAndExitThread(hProxyModule ? hProxyModule : hModule, 0);
        },
        nullptr,
        0,
        nullptr);
}
