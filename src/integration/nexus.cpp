#include "nexus.hpp"
#include "../ui.hpp"
#include "../unpc.hpp"
#include "callback_gate.hpp"
#include "imgui.h"
#include "version.hpp"

namespace nexus
{
    AddonDefinition AddonDef {};
    AddonAPI*       APIDefs {};

    namespace
    {
        constexpr const char* kContextMenuId    = "QAM_UNHIDENPCS_PROFILES";
        constexpr size_t      kMaxPendingAlerts = 16;

        bool contextMenuRegistered = false;

        std::mutex              alertMutex;
        std::deque<std::string> pendingAlerts;

        void queueAlert(std::string message)
        {
            std::lock_guard lock(alertMutex);
            if (pendingAlerts.size() >= kMaxPendingAlerts)
            {
                pendingAlerts.pop_front();
            }
            pendingAlerts.push_back(std::move(message));
        }

        void renderAlerts()
        {
            const callback_gate::Scope scope;
            if (!scope)
            {
                return;
            }

            if (unpc::mode != unpc::EMode::Nexus || unpc::exit || unpc::stopping)
            {
                return;
            }
            if (!APIDefs || !APIDefs->UI.SendAlert)
            {
                return;
            }

            LOG_THREAD("rendering (Nexus)");

            std::deque<std::string> alerts;
            {
                std::lock_guard lock(alertMutex);
                alerts.swap(pendingAlerts);
            }

            for (const auto& alert : alerts)
            {
                APIDefs->UI.SendAlert(alert.c_str());
            }
        }

        void renderProfileContextMenu()
        {
            const callback_gate::Scope scope;
            if (!scope)
            {
                return;
            }

            if (unpc::mode != unpc::EMode::Nexus || unpc::exit || unpc::stopping || !unpc::settings
                || !unpc::settings->loaded())
            {
                return;
            }

            const auto profiles = unpc::settings->childNames();
            const auto active   = unpc::settings->ActiveProfile.get();

            for (size_t i = 0; i < profiles.size(); ++i)
            {
                const bool selected = static_cast<int32_t>(i) == active;
                if (ImGui::MenuItem(profiles[i].c_str(), nullptr, selected) && !selected)
                {
                    unpc::settings->ActiveProfile.set(static_cast<int32_t>(i));
                    ++re::forceVisibility;
                    alertActiveProfile();
                }
            }
        }

        UINT onWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
        {
            const callback_gate::Scope scope;
            if (!scope)
            {
                return msg;
            }

            return ui::onWndProcNexus(hWnd, msg, wParam, lParam);
        }

        void registerProfileContextMenu()
        {
            if (contextMenuRegistered || unpc::mode != unpc::EMode::Nexus || !APIDefs || !unpc::settings)
            {
                return;
            }

            APIDefs->QuickAccess.AddContextMenu(kContextMenuId, nullptr, renderProfileContextMenu);
            contextMenuRegistered = true;
        }

        void unregisterProfileContextMenu()
        {
            if (!APIDefs || !contextMenuRegistered)
            {
                return;
            }

            APIDefs->QuickAccess.RemoveContextMenu(kContextMenuId);
            contextMenuRegistered = false;
        }
    } // namespace

    bool isNexus()
    {
        if (APIDefs)
        {
            return true;
        }

        if (util::shmExists(std::format("DL_NEXUS_LINK_{}", GetCurrentProcessId())))
        {
            return true;
        }

        return false;
    }

    MumbleLink* getMumbleLink()
    {
        if (!APIDefs)
        {
            return nullptr;
        }

        return static_cast<MumbleLink*>(APIDefs->DataLink.Get("DL_MUMBLE_LINK"));
    }

    void logCallback(const logging::LogEntry& entry)
    {
        if (!APIDefs)
        {
            return;
        }

        ELogLevel level;
        switch (entry.level)
        {
        case logging::LogLevel::Debug:
            level = ELogLevel_DEBUG;
            break;
        case logging::LogLevel::Info:
            level = ELogLevel_INFO;
            break;
        case logging::LogLevel::Warning:
            level = ELogLevel_WARNING;
            break;
        case logging::LogLevel::Error:
            level = ELogLevel_CRITICAL;
            break;
        default:
            level = ELogLevel_OFF;
            break;
        }

        APIDefs->Log(level, "UnhideNPCs", entry.message.c_str());
    }

    void alertActiveProfile()
    {
        if (unpc::mode != unpc::EMode::Nexus || !APIDefs || !unpc::settings || !unpc::settings->loaded())
        {
            return;
        }

        queueAlert(std::format("Activated profile: {}", unpc::settings->profile().name()));
    }

    void updateQuickAccessMenu()
    {
        if (unpc::mode != unpc::EMode::Nexus || unpc::exit || unpc::stopping || !APIDefs || !unpc::settings
            || !unpc::settings->loaded())
        {
            return;
        }

        if (unpc::settings->DisableNexusQuickAccessMenu.get())
        {
            unregisterProfileContextMenu();
        }
        else
        {
            registerProfileContextMenu();
        }
    }

    void options()
    {
        const callback_gate::Scope scope;
        if (!scope)
        {
            return;
        }

        if (unpc::exit)
        {
            return;
        }
        if (!unpc::settings)
        {
            return;
        }
        if (!unpc::logger)
        {
            return;
        }
        if (unpc::hProxyModule || unpc::injected)
        {
            return;
        }

        ui::renderOptions();
    }

    void onLoad(AddonAPI* aApi)
    {
        if (unpc::hProxyModule || unpc::injected)
        {
            return;
        }

        APIDefs = aApi;

        if (unpc::pinned)
        {
            APIDefs->Log(ELogLevel_CRITICAL,
                         "UnhideNPCs",
                         "The previous unload did not finish cleanly, restart the game to load the addon again.");
            return;
        }

        ImGui::SetCurrentContext(static_cast<ImGuiContext*>(aApi->ImguiContext));
        const auto a = reinterpret_cast<void* (*)(size_t, void*)>(reinterpret_cast<std::uintptr_t>(aApi->ImguiMalloc));
        const auto f = reinterpret_cast<void (*)(void*, void*)>(reinterpret_cast<std::uintptr_t>(aApi->ImguiFree));
        ImGui::SetAllocatorFunctions(a, f);

        APIDefs->Renderer.Register(ERenderType_OptionsRender, options);
        APIDefs->Renderer.Register(ERenderType_Render, renderAlerts);
        APIDefs->WndProc.Register(onWndProc);

        unpc::start();
        if (!unpc::exit)
        {
            callback_gate::open();
            updateQuickAccessMenu();
        }
    }

    void onUnload()
    {
        if (unpc::hProxyModule || unpc::injected)
        {
            return;
        }

        if (unpc::pinned)
        {
            return;
        }

        callback_gate::close();

        APIDefs->Renderer.Deregister(options);
        APIDefs->Renderer.Deregister(renderAlerts);
        APIDefs->WndProc.Deregister(onWndProc);
        unregisterProfileContextMenu();

        // Do not free the module here: the reference belongs to Nexus, which releases it itself
        // after it has dropped its cached callbacks. If it is not safe to unload, stop() pins it.
        unpc::stop(callback_gate::drain());
    }
} // namespace nexus

nexus::AddonDefinition* GetAddonDef()
{
    nexus::AddonDef.Signature        = unpc::SIGNATURE;
    nexus::AddonDef.APIVersion       = NEXUS_API_VERSION;
    nexus::AddonDef.Name             = "UnhideNPCs";
    nexus::AddonDef.Version.Major    = unpc::version::YEAR;
    nexus::AddonDef.Version.Minor    = unpc::version::MONTH;
    nexus::AddonDef.Version.Build    = unpc::version::DAY;
    nexus::AddonDef.Version.Revision = unpc::version::BUILD;
    nexus::AddonDef.Author           = "server-imp";
    nexus::AddonDef.Description      = "Stops the game from hiding NPCs/Monsters etc";
    nexus::AddonDef.Load             = nexus::onLoad;
    nexus::AddonDef.Unload           = nexus::onUnload;
    nexus::AddonDef.Flags            = nexus::EAddonFlags::EAddonFlags_IsVolatile;

    nexus::AddonDef.Provider   = nexus::EUpdateProvider_GitHub;
    nexus::AddonDef.UpdateLink = "https://github.com/server-imp/UnhideNPCs";

    return &nexus::AddonDef;
}
