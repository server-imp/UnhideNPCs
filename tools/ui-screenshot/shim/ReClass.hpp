#ifndef UNPC_UI_PREVIEW_RECLASS_HPP
#define UNPC_UI_PREVIEW_RECLASS_HPP
#pragma once

#include <cstdint>

struct vec2
{
    float x {};
    float y {};

    vec2() = default;

    vec2(float x_, float y_) : x(x_), y(y_) {}
};

struct vec3
{
    float x {};
    float y {};
    float z {};
};

struct vec4
{
    float x {};
    float y {};
    float z {};
    float w {};
};

namespace re
{
    struct CharacterEntry;
}

#endif
