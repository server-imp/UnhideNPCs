#ifndef UNHIDENPCS_SETTINGS_HPP
#define UNHIDENPCS_SETTINGS_HPP
#pragma once
#include "fw.hpp"
#include "hook.hpp"

#define S(type, name, value, comment) fw::Setting<type>& name = add<type>(value, #name, comment)

inline void forceInvisibility([[maybe_unused]] fw::SettingRefVariant& setting)
{
    ++re::forceInvisibility;
}

namespace nexus
{
    void updateQuickAccessMenu();
}

inline void updateNexusQuickAccessMenu([[maybe_unused]] fw::SettingRefVariant& setting)
{
    nexus::updateQuickAccessMenu();
}

#ifdef BUILDING_ON_GITHUB
inline constexpr int32_t kSettingsTabCount = 6; // Characters, Limits, Nametags, Misc, Players, Hotkeys
#else
inline constexpr int32_t kSettingsTabCount = 7; // + Developer
#endif

// Custom character priority ranks are kept in the 0..5 range (6 categories, 0 = highest).
inline void clampPriorityRank(std::atomic<int32_t>& value)
{
    if (value < 0 || value > 5)
    {
        value = 5;
    }
}

class SettingsProfile : public fw::Settings
{
protected:
    std::unique_ptr<Settings> createChild(const std::string& name) override;

public:
    S(bool, UnhideNPCs, true, "Unhide NPCs").onChanged(forceInvisibility);

    S(bool, UnhidePlayers, true, "Unhide players").onChanged(forceInvisibility);
    S(bool, PlayerOwned, true, "Characters that players own (pets, clones, minis etc) will also be unhidden.")
        .onChanged(forceInvisibility);

    S(bool, AlwaysShowTarget, true, "Always show the targeted character, even if it would be hidden.")
        .onChanged(forceInvisibility);

    S(bool, UnhideLowQuality, false, "Use basic models when unhiding all characters").onChanged(forceInvisibility);
    S(bool, UnhideMountLowQuality, false, "Use basic models when unhiding mounts").onChanged(forceInvisibility);

    S(int32_t, MinimumRank, 0, "Only NPCs that have at least this rank get unhidden.")
        .onChanged(forceInvisibility)
        .validator(
            [](auto& value)
            {
                if (value < 0 || value >= static_cast<int32_t>(re::gw2::ECharacterRankMax))
                {
                    value = 0;
                }
            });

    S(int32_t, Attackable, 0, "Only NPCs that match this get unhidden.")
        .onChanged(forceInvisibility)
        .validator(
            [](auto& value)
            {
                if (value < 0 || value > 2)
                {
                    value = 0;
                }
            });

    S(float, MaximumDistance, 0.0f, "Characters outside of this distance won't be shown. (0=unlimited)")
        .onChanged(forceInvisibility)
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value > 175)
                {
                    value = 175;
                }
            });

    S(bool, HidePlayers, false, "Hide all players (Not yourself)").onChanged(forceInvisibility);

    S(bool, HidePlayerOwned, false, "Hide all characters owned by players, except yourself (pets, clones, minis etc)")
        .onChanged(forceInvisibility);

    S(bool, HideBlockedPlayers, true, "Hide any players that you have blocked").onChanged(forceInvisibility);
    S(bool,
      HideBlockedPlayersOwned,
      true,
      "Hide any characters that are owned by blocked players (pets, clones, minis etc)")
        .onChanged(forceInvisibility);

    S(bool, HideNonGroupMembers, false, "Hide any players who are not in the same group as you (Party or Squad)")
        .onChanged(forceInvisibility);

    S(bool,
      HideNonGroupMembersOwned,
      false,
      "Hide any characters that are owned by non-group members (pets, clones, minis etc)")
        .onChanged(forceInvisibility);

    S(bool, HideNonGuildMembers, false, "Hide any players that aren't guild members").onChanged(forceInvisibility);

    S(bool,
      HideNonGuildMembersOwned,
      false,
      "Hide any characters that are owned by non-guild members (pets, clones, minis etc)")
        .onChanged(forceInvisibility);

    S(bool, HideNonFriends, false, "Hide any players that aren't friends").onChanged(forceInvisibility);

    S(bool,
      HideNonFriendsOwned,
      true,
      "Hide any characters that are owned by non-friend players (pets, clones, minis etc)")
        .onChanged(forceInvisibility);

    S(bool, HideStrangers, false, "Hide any players who are not: friends, guild, party or squad members")
        .onChanged(forceInvisibility);

    S(bool, HideStrangersOwned, false, "Hide any characters that are owned by strangers (pets, clones, minis etc)")
        .onChanged(forceInvisibility);

    S(bool, HidePlayerOwnedSelf, false, "Hide characters that are owned by you").onChanged(forceInvisibility);

    S(bool, HideOwnedInstances, false, "Hide characters owned by other players while you are in an instance")
        .onChanged(forceInvisibility);

    S(bool, HidePlayersInCombat, false, "Hide players when you are in combat").onChanged(forceInvisibility);

    S(bool, HideOffScreen, true, "Hide any off-screen characters").onChanged(forceInvisibility);

    // Nametag hiding settings intentionally do not trigger forceInvisibility: the nametag hook
    // re-evaluates every tick, so changes take effect immediately without hiding models.
    S(bool, HideNameTagsHiddenOnly, true, "Only hide nametags of characters whose models are already hidden.");

    S(bool, HideNameTagsCombatOnly, false, "Only hide nametags while you are in combat.");

    S(bool, HideNameTagsPlayers, false, "Hide nametags for players.");

    S(bool, HideNameTagsPlayerOwned, false, "Hide nametags for player-owned characters.");

    S(bool, HideNameTagsNPCs, false, "Hide nametags for NPCs.");

    S(bool, HideNameTagsBlockedPlayers, false, "Hide nametags for blocked players.");

    S(bool, HideNameTagsBlockedPlayerOwned, false, "Hide nametags for characters owned by blocked players.");

    S(bool, HideNameTagsNonGroupPlayers, false, "Hide nametags for players who are not in your party or squad.");

    S(bool,
      HideNameTagsNonGroupPlayerOwned,
      false,
      "Hide nametags for characters owned by players who are not in your party or squad.");

    S(bool,
      HideNameTagsStrangers,
      false,
      "Hide nametags for stranger players (not friends, active guild, party, or squad).");

    S(bool,
      HideNameTagsStrangersPlayerOwned,
      false,
      "Hide nametags for characters owned by strangers (not friends, active guild, party, or squad).");

    S(bool, HideNameTagsNonGuildPlayers, false, "Hide nametags for players who are not active guild members.");

    S(bool,
      HideNameTagsNonGuildPlayerOwned,
      false,
      "Hide nametags for characters owned by players who are not active guild members.");

    S(bool, HideNameTagsNonFriendsPlayers, false, "Hide nametags for players who are not friends.");

    S(bool,
      HideNameTagsNonFriendsPlayerOwned,
      false,
      "Hide nametags for characters owned by players who are not friends.");

    S(bool, HideNameTagsAltUnhide, false, "Temporarily unhide nametags while holding Alt.");

    S(int32_t, MaxPlayerNameTags, 0, "Maximum number of player nametags to show. (0=unlimited)")
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value > 500)
                {
                    value = 500;
                }
            });

    S(int32_t, MaxPlayerOwnedNameTags, 0, "Maximum number of player-owned nametags to show. (0=unlimited)")
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value > 500)
                {
                    value = 500;
                }
            });

    S(int32_t, MaxNpcNameTags, 0, "Maximum number of NPC nametags to show. (0=unlimited)")
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value > 500)
                {
                    value = 500;
                }
            });

    S(bool, HidePlayerOwnedInCombat, false, "Hide player-owned characters when you are in combat")
        .onChanged(forceInvisibility);

    S(int32_t, MaxPlayersVisible, 50, "Maximum number of visible players. (0=unlimited)")
        .onChanged(forceInvisibility)
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value > 1000)
                {
                    value = 1000;
                }
            });

    S(int32_t, MaxPlayerOwnedVisible, 0, "Maximum number of visible player-owned characters. (0=unlimited)")
        .onChanged(forceInvisibility)
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value > 1000)
                {
                    value = 1000;
                }
            });

    S(int32_t, MaxNpcs, 0, "Maximum number of visible NPCs. (0=unlimited)")
        .onChanged(forceInvisibility)
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value > 1000)
                {
                    value = 1000;
                }
            });

    S(int32_t, InstanceBehaviour, 0, "0: Always On\n1: Disabled in instances\n2: Instances only")
        .onChanged(forceInvisibility)
        .validator(
            [](auto& value)
            {
                if (value < 0 || value > 2)
                {
                    value = 0;
                }
            });

    S(int32_t,
      CharacterPriorityMode,
      0,
      "Character priority mode.\n0: Original - no priority ordering of characters\n1: Custom - order characters by the "
      "priorities below")
        .validator(
            [](auto& value)
            {
                if (value < 0 || value > 1)
                {
                    value = 0;
                }
            });

    // Custom priority ranks, only used when CharacterPriorityMode is Custom. 0 = highest
    // priority. The UI keeps these as a permutation of 0..5; equal ranks simply tie and fall
    // back to distance ordering. The local player is always processed first and is not
    // grouped into one of these categories.
    S(int32_t, PriorityTarget, 0, "Custom priority rank for the targeted character. (0 = highest)")
        .validator(clampPriorityRank);
    S(int32_t, PriorityParty, 1, "Custom priority rank for party members. (0 = highest)").validator(clampPriorityRank);
    S(int32_t, PrioritySquad, 2, "Custom priority rank for squad members. (0 = highest)").validator(clampPriorityRank);
    S(int32_t, PriorityFriends, 3, "Custom priority rank for friends. (0 = highest)").validator(clampPriorityRank);
    S(int32_t, PriorityActiveGuild, 4, "Custom priority rank for active guild members. (0 = highest)")
        .validator(clampPriorityRank);
    S(int32_t,
      PriorityStrangers,
      5,
      "Custom priority rank for everyone else, including other guilds and NPCs. (0 = highest)")
        .validator(clampPriorityRank);

#ifndef BUILDING_ON_GITHUB
    S(bool, DebugRenderVisible, false, "Render debug info for visible characters");
    S(bool, DebugRenderHidden, false, "Render debug info for hidden characters");
#endif

    explicit SettingsProfile(Settings* owner, const std::string& name) : Settings(owner, name, "") {}
};

class Settings : public fw::Settings
{
protected:
    std::unique_ptr<fw::Settings> createChild(const std::string& name) override;

public:
    S(bool,
      ForceConsole,
      false,
      "Create a console window.\nNote: If the console window is exited, then the game will exit as well.");

    S(bool,
      LoadScreenBoost,
      true,
      "Speed up loading screens by temporarily limiting number of characters to 0 when one is triggered.\nNote: This "
      "will cause characters to start loading after the loading screen is finished,\nmeaning there will be invisible "
      "characters for a bit after loading.");

    S(bool, CloseOnEscape, true, "Close the overlay when Escape is pressed");

    S(bool, DisableNexusQuickAccessMenu, false, "Do not add the profile switcher to the Nexus Quick Access menu.")
        .onChanged(updateNexusQuickAccessMenu);

    S(bool,
      ConfirmRemovePlayerEntry,
      true,
      "Ask for confirmation before removing an entry from the custom player list");

    S(float, OverlayFontSize, 14.0f, "The font size used for the overlay")
        .validator(
            [](auto& value)
            {
                if (value < 10)
                {
                    value = 10;
                }
                else if (value > 20)
                {
                    value = 20;
                }
            });

    S(bool, OverlayOpen, true, "Overlay opened/closed");

    S(int32_t, LastTab, 0, "The last selected settings tab.")
        .validator(
            [](auto& value)
            {
                if (value < 0)
                {
                    value = 0;
                }
                else if (value >= kSettingsTabCount)
                {
                    value = kSettingsTabCount - 1;
                }
            });

    S(int32_t, ActiveProfile, 0, "The currently active profile index")
        .validator(
            [&](auto& value)
            {
                if (value < 0 || value >= static_cast<int32_t>(childCount()))
                {
                    value = 0;
                }
            });

    [[nodiscard]] SettingsProfile& profile() const;

    explicit Settings(const std::filesystem::path& filePath);

    [[nodiscard]] bool profileExists(const std::string& name) const;
    void               addProfile(const std::string& name);
    void               removeProfile(const std::string& name);
    void               renameProfile(const std::string& oldName, const std::string& newName) const;
    void               resetProfile(const std::string& name);
};

inline std::unique_ptr<fw::Settings> SettingsProfile::createChild(const std::string& name)
{
    return std::make_unique<SettingsProfile>(this, name);
}

inline std::unique_ptr<fw::Settings> Settings::createChild(const std::string& name)
{
    return std::make_unique<SettingsProfile>(this, name);
}

inline SettingsProfile& Settings::profile() const
{
    // The reference stays valid even if another thread removes the profile, see retireChild().
    std::lock_guard lock(_childrenMutex);
    const auto      idx = ActiveProfile.get() % _children.size();
    return *dynamic_cast<SettingsProfile*>(_children[idx].get());
}

inline Settings::Settings(const std::filesystem::path& filePath) : fw::Settings(nullptr, "", filePath)
{
    addChild<SettingsProfile>(this, "Default");

    if (!std::filesystem::exists(filePath))
    {
        this->save(true);
        this->load();
        return;
    }

    this->load();
    this->save(true);
}

inline bool Settings::profileExists(const std::string& name) const
{
    for (const auto* child : childPointers())
    {
        if (child->name() == name)
        {
            return true;
        }
    }
    return false;
}

inline void Settings::addProfile(const std::string& name)
{
    if (name.empty() || profileExists(name))
    {
        return;
    }

    auto child = createChild(name);
    child->copyValuesFrom(profile());
    appendChild(std::move(child));
    needSave();
}

inline void Settings::removeProfile(const std::string& name)
{
    if (name.empty())
    {
        return;
    }

    if (retireChild(name))
    {
        needSave();
    }
}

inline void Settings::resetProfile(const std::string& name)
{
    if (name.empty())
    {
        return;
    }

    for (auto* child : childPointers())
    {
        if (child->name() != name)
        {
            continue;
        }

        for (auto& setting : child->settings())
        {
            std::visit(
                [](auto&& s)
                {
                    s->set(s->defaultValue());
                },
                setting);
        }
        return;
    }
}

inline void Settings::renameProfile(const std::string& oldName, const std::string& newName) const
{
    if (oldName.empty() || newName.empty())
    {
        return;
    }

    if (profileExists(newName))
    {
        return;
    }

    for (auto* child : childPointers())
    {
        if (child->name() == oldName)
        {
            child->setName(newName);
        }
    }
}

#undef S

#endif // UNHIDENPCS_SETTINGS_HPP
