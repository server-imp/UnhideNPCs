#ifndef UNPC_UI_PREVIEW_HOOK_HPP
#define UNPC_UI_PREVIEW_HOOK_HPP
#pragma once

#include <atomic>

namespace re
{
    inline std::atomic_int forceVisibility {};
    inline std::atomic_int forceInvisibility {};

    inline void debugMenu() {}
} // namespace re

#endif
