#ifndef UNPC_UI_PREVIEW_GW2_HPP
#define UNPC_UI_PREVIEW_GW2_HPP
#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace re::gw2
{
    enum ECharacterRank : uint8_t
    {
        ECharacterRankNormal,
        ECharacterRankVeteran,
        ECharacterRankElite,
        ECharacterRankChampion,
        ECharacterRankLegendary,
        ECharacterRankMax
    };

    struct TargetPlayerInfo
    {
        uint64_t    idHi {};
        uint64_t    idLo {};
        std::string name {};
    };

    std::optional<TargetPlayerInfo> getTargetPlayerInfo();
} // namespace re::gw2

#endif
