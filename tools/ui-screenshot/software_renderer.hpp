#ifndef UNPC_UI_PREVIEW_SOFTWARE_RENDERER_HPP
#define UNPC_UI_PREVIEW_SOFTWARE_RENDERER_HPP
#pragma once

#include <cstdint>
#include <vector>

struct ImDrawData;

namespace unpc_ui_preview
{
    struct Texture
    {
        int                  width {};
        int                  height {};
        std::vector<uint8_t> alpha;
    };

    // Rasterizes ImGui draw data into an RGBA8 image using the supplied alpha8 font atlas.
    // The background color is straight RGBA; if transparentBackground is true the background
    // starts fully transparent.
    void renderImGui(ImDrawData*           drawData,
                     int                   width,
                     int                   height,
                     const Texture&        atlas,
                     uint8_t               backgroundR,
                     uint8_t               backgroundG,
                     uint8_t               backgroundB,
                     bool                  transparentBackground,
                     std::vector<uint8_t>& outRgba);
} // namespace unpc_ui_preview

#endif
