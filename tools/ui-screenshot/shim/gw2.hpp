#ifndef UNPC_UI_PREVIEW_GW2_HPP
#define UNPC_UI_PREVIEW_GW2_HPP
#pragma once

#include <cstdint>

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
} // namespace re::gw2

#endif
