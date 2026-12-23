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
std::optional<logging::Logger> unpc::logger;
std::optional<Settings>        unpc::settings;
std::optional<Detour>          unpc::lodManagerUpdateHook {};
std::optional<Detour>          unpc::worldToScreenHook {};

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

DebugRenderEntry::DebugRenderEntry(vec2 screenPos, bool isHidden, const char* text)
    : screenPos(screenPos), isHidden(isHidden), text(text)
{
}

std::shared_mutex             unpc::debugRenderMutex {};
std::vector<DebugRenderEntry> unpc::debugRenderEntries {};

#include "re.hpp"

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

    settings.emplace(std::filesystem::current_path() / "addons" / "UnhideNPCs" / "settings.json");
    if (!settings->loaded())
    {
        LOG_ERR("Settings Failed");
        return false;
    }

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

    const auto mumbleBuildId = mumbleLink ? mumbleLink->getContext().buildId : 0u;
    if (mumbleBuildId != 0)
    {
        re::gameBuildNumber = mumbleBuildId;
        LOG_INFO("Game build: {}", re::gameBuildNumber);
    }
    else if (re::initializeGameBuildNumber(game))
    {
        LOG_INFO("Game build: {}", re::gameBuildNumber);
    }
    else
    {
        LOG_WARN("Unable to resolve game build number");
    }

    Handle  ptr {};
    RefData ref {};

    auto setModelStateVtablePattern = Pattern("SetModelStateVtableCall", re::patternSetModelStateVtableCall)
                                          .callback(
                                              [&](const Handle& ptr)
                                              {
                                                  re::vtableIndex = ptr.add(2).deref<uint32_t>() / 8;
                                                  LOG_DBG("VTable Index: {}", re::vtableIndex);
                                                  return true;
                                              });

    if (!setModelStateVtablePattern.resolve(game.textSections(), ptr))
    {
        return false;
    }

    auto lodManagerUpdatePattern =
        Pattern("AvCharLodManagerUpdateCall", re::patternAvCharLodManagerUpdateCall).add(10).relCall();
    if (!lodManagerUpdatePattern.resolve(game.textSections(), ptr))
    {
        return false;
    }
    lodManagerUpdateHook.emplace(
        "LOD Manager Update Hook", ptr.to_ptr<void*>(), reinterpret_cast<void*>(re::lodManagerUpdateDetour));

    if (!re::initializeViewContext(game))
    {
        return false;
    }

    std::vector<Handle> asserts {};
    if (!findAsserts(game,
                     std::get<0>(re::patternContextCollectionAssertNAEU),
                     std::get<1>(re::patternContextCollectionAssertNAEU),
                     std::get<2>(re::patternContextCollectionAssertNAEU),
                     asserts)
        && !findAsserts(game,
                        std::get<0>(re::patternContextCollectionAssertChina),
                        std::get<1>(re::patternContextCollectionAssertChina),
                        std::get<2>(re::patternContextCollectionAssertChina),
                        asserts))
    {
        LOG_ERR("Unable to find ContextCollection assert");
        return false;
    }
    re::gw2::getContextCollection =
        reinterpret_cast<re::gw2::GetContextCollectionFn>(asserts[0].sub(13).resolve_relative_call().raw());

    if (!game.findStringReference(re::patternViewAdvanceAgentRenderString, ref))
    {
        LOG_ERR("Unable to find ViewAdvanceAgentRender string reference");
        return false;
    }
    re::gw2::getAvContext =
        reinterpret_cast<re::gw2::GetAvContextFn>(ref.instruction().add(12).resolve_relative_call().raw());

    if (!findAsserts(game,
                     std::get<0>(re::patternWvGameRendererScreenPointAssertNAEU),
                     std::get<1>(re::patternWvGameRendererScreenPointAssertNAEU),
                     std::get<2>(re::patternWvGameRendererScreenPointAssertNAEU),
                     asserts)
        && !findAsserts(game,
                        std::get<0>(re::patternWvGameRendererScreenPointAssertChina),
                        std::get<1>(re::patternWvGameRendererScreenPointAssertChina),
                        std::get<2>(re::patternWvGameRendererScreenPointAssertChina),
                        asserts))
    {
        LOG_ERR("Unable to find WvGameRenderer screenPoint assert");
        return false;
    }
    if (!game.findFunctionStart(asserts[0], ptr))
    {
        LOG_ERR("Unable to find WvGameRenderer screenPoint function start");
        return false;
    }
    worldToScreenHook.emplace(
        "World To Screen Hook", ptr.to_ptr<void*>(), reinterpret_cast<void*>(re::worldToScreenDetour));

    re::initializeCameraUnregisterHook(game);
    re::initializeNameTagHook(game);

    if (!lodManagerUpdateHook->enable())
    {
        LOG_ERR("Failed to enable LOD manager update hook");
        return false;
    }

    if (!worldToScreenHook->enable())
    {
        LOG_ERR("Failed to enable world to screen hook");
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

    hotkeyManager.update();
    settings->save();

    if (mode != EMode::Injected && mode != EMode::Proxy)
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

    if (settings && logger && lodManagerUpdateHook)
    {
        return;
    }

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

static bool waitForInFlight(const std::atomic_uint32_t& counter, const char* name)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
    while (counter.load(std::memory_order_acquire) != 0 && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    if (counter.load(std::memory_order_acquire) != 0)
    {
        LOG_WARN("Timed out waiting for {} hook to finish", name);
        return false;
    }

    return true;
}

void unpc::stop()
{
    LOG_INFO("Stopping");

    // invalidate character states so that the game will apply its own settings
    ++re::forceInvalidate;
    stopping.store(true, std::memory_order_release);

    const auto invalidationDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
    while (re::forceInvalidate.load(std::memory_order_acquire) > 0
           && std::chrono::steady_clock::now() < invalidationDeadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    if (re::forceInvalidate.exchange(0, std::memory_order_acq_rel) > 0)
    {
        LOG_WARN("Timed out waiting for character invalidation");
    }

    if (ui::d3dHook)
    {
        ui::d3dHook.reset();
    }

    if (lodManagerUpdateHook)
    {
        if (lodManagerUpdateHook->enabled())
        {
            lodManagerUpdateHook->disable();
            waitForInFlight(re::lodManagerUpdateHookInFlight, "LOD manager update");
        }
    }

    if (worldToScreenHook)
    {
        if (worldToScreenHook->enabled())
        {
            worldToScreenHook->disable();
        }

        waitForInFlight(re::worldToScreenHookInFlight, "world to screen");
    }

    re::shutdownCameraUnregisterHook();
    re::shutdownNameTagHook();

    MH_Uninitialize();

    if (mode == EMode::Nexus)
    {
        logger->unregisterCallback(nexus::logCallback);
    }

    settings.reset();

    if (mumbleLink && mode != EMode::Nexus)
    {
        UnmapViewOfFile(mumbleLink);
        mumbleLink = nullptr;
    }

    util::closeHandle(hMutex);

    LOG_INFO("Goodbye");
    logger.reset();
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
            if (!hProxyModule)
            {
                FreeLibraryAndExitThread(hModule, 0);
            }

            // otherwise just free the proxy module(decrease refcount) if we have one and exit the thread
            util::freeLibrary(hProxyModule);
            ExitThread(0);
        },
        nullptr,
        0,
        nullptr);
}

bool unpc::findAsserts(Module&              module,
                       const size_t         lineNumber,
                       const std::string&   file,
                       const std::string&   message,
                       std::vector<Handle>& results)
{
    if (lineNumber != SIZE_MAX)
    {
        LOG_DBG("Looking for asserts [0x{:X}, \"{}\", \"{}\"]", lineNumber, file, message);
    }
    else
    {
        LOG_DBG("Looking for asserts [\"{}\", \"{}\"]", file, message);
    }
    results.clear();

    std::vector<RefData> fileRefs {};
    std::vector<RefData> messageRefs {};

    if (!module.findStringReferences(file, fileRefs))
    {
        return false;
    }

    if (!module.findStringReferences(message, messageRefs))
    {
        return false;
    }

    for (const auto& messageRefData : messageRefs)
    {
        for (const auto& fileRefData : fileRefs)
        {
            const auto& fileRef    = fileRefData.instruction();
            const auto& messageRef = messageRefData.instruction();

            // 7 bytes before the reference to the message should be a reference to the file
            if (messageRef.sub(7) != fileRef)
            {
                continue;
            }

            // the subsequent instruction should be a call
            if (messageRef.add(7).deref<uint8_t>() != 0xE8)
            {
                continue;
            }

            // the preceding instruction should be a mov, matching the number
            const auto mov = fileRef.sub(5);
            if (mov.deref<uint8_t>() != 0xB8)
            {
                continue;
            }
            if (lineNumber != SIZE_MAX && mov.add(1).deref<i32>() != lineNumber)
            {
                continue;
            }

            // check if mov is rex prefixed
            if ((mov.sub(1).deref<uint8_t>() & 0xF0) == 0x40)
            {
                results.push_back(mov.sub(1));
            }
            else
            {
                results.push_back(mov);
            }
        }
    }

    LOG_DBG("Found {} asserts", results.size());
    return !results.empty();
}

bool
unpc::findAsserts(Module& module, const std::string& file, const std::string& message, std::vector<Handle>& results)
{
    return findAsserts(module, SIZE_MAX, file, message, results);
}
