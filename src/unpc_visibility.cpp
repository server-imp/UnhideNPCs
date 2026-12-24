#include "unpc.hpp"

using namespace unpc;

const char* unpc::reason = "NONE";

#ifndef BUILDING_ON_GITHUB
#define REASON(text) unpc::reason = text
#else
#define REASON(text)
#endif

static std::optional<PlayerListAction> manualPlayerListAction(const re::CharacterEntry& c)
{
    if (!playerList || !c.playerOwner || (!c.isPlayer && !c.isPlayerOwned))
    {
        return std::nullopt;
    }

    return playerList->findAction(PlayerId {c.playerOwner->id.hi, c.playerOwner->id.lo}, c.isPlayer, c.isPlayerOwned);
}

bool unpc::shouldHide(const re::CharacterEntry& c, const bool instanced)
{
    if (!settings)
    {
        return false;
    }

    REASON(nullptr);

    const auto& profile = settings->profile();

    if (const auto manual = manualPlayerListAction(c))
    {
        if (*manual == PlayerListAction::Hide)
        {
            REASON("PlayerListHide");
            return true;
        }
        REASON("PlayerListShow");
        return false;
    }

    if (c.isTarget && profile.AlwaysShowTarget.get())
    {
        REASON("AlwaysShowTarget");
        return false;
    }

    if (!c.isOnScreen && profile.HideOffScreen.get())
    {
        REASON("HideOffScreen");
        return true;
    }

    if (profile.MaximumDistance.get() > 0 && c.distance >= profile.MaximumDistance.get())
    {
        REASON("MaximumDistance");
        return true;
    }

    if (c.isPlayer)
    {
        const auto maxVisible = profile.MaxPlayersVisible.get();
        if (maxVisible > 0 && numPlayersVisible >= static_cast<uint32_t>(maxVisible))
        {
            REASON("MaxPlayersVisible");
            return true;
        }

        if (profile.HidePlayers.get())
        {
            REASON("HidePlayers");
            return true;
        }

        if (profile.HideNonFriends.get() && !c.isFriend)
        {
            REASON("HideNonFriends");
            return true;
        }

        if (profile.HideBlockedPlayers.get() && c.isBlocked)
        {
            REASON("HideBlockedPlayers");
            return true;
        }

        if (profile.HideNonGuildMembers.get() && !(c.isActiveGuildMember || c.isGuildMember))
        {
            REASON("HideNonGuildMembers");
            return true;
        }

        const bool groupMember = c.isPartyMember || c.isSquadMember;
        if (profile.HideNonGroupMembers.get() && !groupMember)
        {
            REASON("HideNonGroupMembers");
            return true;
        }

        if (profile.HideStrangers.get() && !c.isFriend && !c.isPartyMember && !c.isSquadMember
            && !(c.isActiveGuildMember || c.isGuildMember))
        {
            REASON("HideStrangers");
            return true;
        }

        if (profile.HidePlayersInCombat.get() && mumbleLink && mumbleLink->getContext().isInCombat())
        {
            REASON("HidePlayersInCombat");
            return true;
        }

        return false;
    }

    if (c.isPlayerOwned)
    {
        const auto maxVisible = profile.MaxPlayerOwnedVisible.get();
        if (maxVisible > 0 && numPlayerOwnedVisible >= static_cast<uint32_t>(maxVisible))
        {
            REASON("MaxPlayerOwnedVisible");
            return true;
        }

        if (profile.HideOwnedInstances.get() && instanced && !c.isOwnerLocalPlayer)
        {
            REASON("HideOwnedInstances");
            return true;
        }

        if (c.isOwnerLocalPlayer && profile.HidePlayerOwnedSelf.get())
        {
            REASON("HidePlayerOwnedSelf");
            return true;
        }

        if (profile.HidePlayerOwned.get() && !c.isOwnerLocalPlayer)
        {
            REASON("HidePlayerOwned");
            return true;
        }

        if (profile.HideNonFriendsOwned.get() && !c.isFriend)
        {
            REASON("HideNonFriendsOwned");
            return true;
        }

        if (profile.HideBlockedPlayersOwned.get() && c.isBlocked)
        {
            REASON("HideBlockedPlayersOwned");
            return true;
        }

        if (profile.HideNonGuildMembersOwned.get() && !(c.isActiveGuildMember || c.isGuildMember))
        {
            REASON("HideNonGuildMembersOwned");
            return true;
        }

        const bool groupMember = c.isPartyMember || c.isSquadMember;
        if (profile.HideNonGroupMembersOwned.get() && !groupMember)
        {
            REASON("HideNonGroupMembersOwned");
            return true;
        }

        if (profile.HideStrangersOwned.get() && !c.isOwnerLocalPlayer && !c.isFriend && !c.isPartyMember
            && !c.isSquadMember && !(c.isActiveGuildMember || c.isGuildMember))
        {
            REASON("HideStrangersOwned");
            return true;
        }

        if (!c.isOwnerLocalPlayer && profile.HidePlayerOwnedInCombat.get() && mumbleLink
            && mumbleLink->getContext().isInCombat())
        {
            REASON("HidePlayerOwnedInCombat");
            return true;
        }

        return false;
    }

    const auto maxVisible = profile.MaxNpcs.get();
    if (maxVisible > 0 && numNPCVisible >= static_cast<uint32_t>(maxVisible))
    {
        REASON("MaxNpcs");
        return true;
    }

    return false;
}

bool unpc::shouldShow(const re::CharacterEntry& c, const bool instanced)
{
    if (!settings)
    {
        return false;
    }

    REASON(nullptr);

    const auto& profile = settings->profile();

    if (const auto manual = manualPlayerListAction(c))
    {
        if (*manual == PlayerListAction::Hide)
        {
            REASON("PlayerListHide");
            return false;
        }
        REASON("PlayerListShow");
        return true;
    }

    if (c.isTarget && profile.AlwaysShowTarget.get())
    {
        REASON("AlwaysShowTarget");
        return true;
    }

    if (!c.isOnScreen && profile.HideOffScreen.get())
    {
        REASON("HideOffScreen");
        return false;
    }

    if (profile.MaximumDistance.get() > 0 && c.distance >= profile.MaximumDistance.get())
    {
        REASON("MaximumDistance");
        return false;
    }

    if (c.isPlayer)
    {
        if (!profile.UnhidePlayers.get())
        {
            REASON("UnhidePlayers");
            return false;
        }

        const auto maxVisible = profile.MaxPlayersVisible.get();
        if (maxVisible > 0 && numPlayersVisible >= static_cast<uint32_t>(maxVisible))
        {
            REASON("MaxPlayersVisible");
            return false;
        }

        if (profile.HidePlayers.get())
        {
            REASON("HidePlayers");
            return false;
        }

        if (profile.HideNonFriends.get() && !c.isFriend)
        {
            REASON("HideNonFriends");
            return false;
        }

        if (profile.HideBlockedPlayers.get() && c.isBlocked)
        {
            REASON("HideBlockedPlayers");
            return false;
        }

        if (profile.HideNonGuildMembers.get() && !(c.isActiveGuildMember || c.isGuildMember))
        {
            REASON("HideNonGuildMembers");
            return false;
        }

        const bool groupMember = c.isPartyMember || c.isSquadMember;
        if (profile.HideNonGroupMembers.get() && !groupMember)
        {
            REASON("HideNonGroupMembers");
            return false;
        }

        if (profile.HideStrangers.get()
            && (!c.isFriend && !c.isPartyMember && !c.isSquadMember && !(c.isActiveGuildMember || c.isGuildMember)))
        {
            REASON("HideStrangers");
            return false;
        }

        if (profile.HidePlayersInCombat.get() && mumbleLink && mumbleLink->getContext().isInCombat())
        {
            REASON("HidePlayersInCombat");
            return false;
        }

        return true;
    }

    if (c.isPlayerOwned)
    {
        if (!profile.PlayerOwned.get())
        {
            REASON("PlayerOwned");
            return false;
        }

        const auto maxVisible = profile.MaxPlayerOwnedVisible.get();
        if (maxVisible > 0 && numPlayerOwnedVisible >= static_cast<uint32_t>(maxVisible))
        {
            REASON("MaxPlayerOwnedVisible");
            return false;
        }

        if (profile.HideOwnedInstances.get() && instanced && !c.isOwnerLocalPlayer)
        {
            REASON("HideOwnedInstances");
            return false;
        }

        if (profile.HidePlayerOwnedSelf.get() && c.isOwnerLocalPlayer)
        {
            REASON("HidePlayerOwnedSelf");
            return false;
        }

        if (profile.HidePlayerOwned.get() && !c.isOwnerLocalPlayer)
        {
            REASON("HidePlayerOwned");
            return false;
        }

        if (profile.HideNonFriendsOwned.get() && !c.isFriend)
        {
            REASON("HideNonFriendsOwned");
            return false;
        }

        if (profile.HideBlockedPlayersOwned.get() && c.isBlocked)
        {
            REASON("HideBlockedPlayersOwned");
            return false;
        }

        if (profile.HideNonGuildMembersOwned.get() && !(c.isActiveGuildMember || c.isGuildMember))
        {
            REASON("HideNonGuildMembersOwned");
            return false;
        }

        const bool groupMember = c.isPartyMember || c.isSquadMember;
        if (profile.HideNonGroupMembersOwned.get() && !groupMember)
        {
            REASON("HideNonGroupMembersOwned");
            return false;
        }

        if (profile.HideStrangersOwned.get() && !c.isOwnerLocalPlayer && !c.isFriend && !c.isPartyMember
            && !c.isSquadMember && !(c.isActiveGuildMember || c.isGuildMember))
        {
            REASON("HideStrangersOwned");
            return false;
        }

        if (!c.isOwnerLocalPlayer && profile.HidePlayerOwnedInCombat.get() && mumbleLink
            && mumbleLink->getContext().isInCombat())
        {
            REASON("HidePlayerOwnedInCombat");
            return false;
        }

        return true;
    }

    if (!profile.UnhideNPCs.get())
    {
        REASON("UnhideNPCs");
        return false;
    }

    const auto maxVisible = profile.MaxNpcs.get();
    if (maxVisible > 0 && numNPCVisible >= static_cast<uint32_t>(maxVisible))
    {
        REASON("MaxNpcs");
        return false;
    }

    if (c.rank < profile.MinimumRank.get())
    {
        REASON("MinimumRank");
        return false;
    }

    if (profile.Attackable.get() == 1 && !c.isAttackable)
    {
        REASON("Attackable");
        return false;
    }
    if (profile.Attackable.get() == 2 && c.isAttackable)
    {
        REASON("Attackable");
        return false;
    }

    return true;
}

#undef REASON
