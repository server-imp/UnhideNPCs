#include "software_renderer.hpp"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>

namespace unpc_ui_preview
{
    namespace
    {
        struct Color
        {
            float r {};
            float g {};
            float b {};
            float a {};
        };

        Color unpackColor(const ImU32 col)
        {
            return {static_cast<float>(col & 0xFFu) / 255.0f,
                    static_cast<float>((col >> 8) & 0xFFu) / 255.0f,
                    static_cast<float>((col >> 16) & 0xFFu) / 255.0f,
                    static_cast<float>((col >> 24) & 0xFFu) / 255.0f};
        }

        float sampleTextureLinear(const Texture& texture, const float u, const float v)
        {
            if (texture.width <= 0 || texture.height <= 0 || texture.alpha.empty())
            {
                return 1.0f;
            }

            const float px = u * static_cast<float>(texture.width) - 0.5f;
            const float py = v * static_cast<float>(texture.height) - 0.5f;
            const int   x0 = static_cast<int>(std::floor(px));
            const int   y0 = static_cast<int>(std::floor(py));
            const float fx = px - static_cast<float>(x0);
            const float fy = py - static_cast<float>(y0);

            auto fetch = [&](const int x, const int y)
            {
                const int cx = std::clamp(x, 0, texture.width - 1);
                const int cy = std::clamp(y, 0, texture.height - 1);
                return static_cast<float>(texture.alpha[static_cast<size_t>(cy) * static_cast<size_t>(texture.width)
                                                        + static_cast<size_t>(cx)])
                     / 255.0f;
            };

            const float top    = fetch(x0, y0) + (fetch(x0 + 1, y0) - fetch(x0, y0)) * fx;
            const float bottom = fetch(x0, y0 + 1) + (fetch(x0 + 1, y0 + 1) - fetch(x0, y0 + 1)) * fx;
            return top + (bottom - top) * fy;
        }

        void blendPixel(std::vector<uint8_t>& out,
                        const int             width,
                        const int             x,
                        const int             y,
                        const float           srcR,
                        const float           srcG,
                        const float           srcB,
                        const float           srcA)
        {
            if (srcA <= 0.0f)
            {
                return;
            }

            const size_t idx  = (static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4u;
            const float  dstR = static_cast<float>(out[idx + 0]) / 255.0f;
            const float  dstG = static_cast<float>(out[idx + 1]) / 255.0f;
            const float  dstB = static_cast<float>(out[idx + 2]) / 255.0f;
            const float  dstA = static_cast<float>(out[idx + 3]) / 255.0f;

            const float a = srcA + dstA * (1.0f - srcA);
            if (a <= 0.0f)
            {
                out[idx + 0] = out[idx + 1] = out[idx + 2] = out[idx + 3] = 0;
                return;
            }

            const float r = (srcR * srcA + dstR * dstA * (1.0f - srcA)) / a;
            const float g = (srcG * srcA + dstG * dstA * (1.0f - srcA)) / a;
            const float b = (srcB * srcA + dstB * dstA * (1.0f - srcA)) / a;

            out[idx + 0] = static_cast<uint8_t>(std::clamp(std::lround(r * 255.0f), 0L, 255L));
            out[idx + 1] = static_cast<uint8_t>(std::clamp(std::lround(g * 255.0f), 0L, 255L));
            out[idx + 2] = static_cast<uint8_t>(std::clamp(std::lround(b * 255.0f), 0L, 255L));
            out[idx + 3] = static_cast<uint8_t>(std::clamp(std::lround(a * 255.0f), 0L, 255L));
        }

        void rasterTriangle(const ImDrawVert&     v0,
                            const ImDrawVert&     v1,
                            const ImDrawVert&     v2,
                            const ImVec2          displayPos,
                            const int             fbWidth,
                            const int             fbHeight,
                            const int             clipL,
                            const int             clipT,
                            const int             clipR,
                            const int             clipB,
                            const Texture&        atlas,
                            std::vector<uint8_t>& out)
        {
            const float x0 = v0.pos.x - displayPos.x;
            const float y0 = v0.pos.y - displayPos.y;
            const float x1 = v1.pos.x - displayPos.x;
            const float y1 = v1.pos.y - displayPos.y;
            const float x2 = v2.pos.x - displayPos.x;
            const float y2 = v2.pos.y - displayPos.y;

            const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
            if (std::fabs(area) < 1e-7f)
            {
                return;
            }

            const int minX = std::max(clipL, static_cast<int>(std::floor(std::min({x0, x1, x2}))));
            const int maxX = std::min(clipR - 1, static_cast<int>(std::ceil(std::max({x0, x1, x2}))));
            const int minY = std::max(clipT, static_cast<int>(std::floor(std::min({y0, y1, y2}))));
            const int maxY = std::min(clipB - 1, static_cast<int>(std::ceil(std::max({y0, y1, y2}))));
            if (minX > maxX || minY > maxY)
            {
                return;
            }

            const Color c0 = unpackColor(v0.col);
            const Color c1 = unpackColor(v1.col);
            const Color c2 = unpackColor(v2.col);

            const float invArea = 1.0f / area;
            for (int y = minY; y <= maxY; ++y)
            {
                const float py = static_cast<float>(y) + 0.5f;
                for (int x = minX; x <= maxX; ++x)
                {
                    const float px = static_cast<float>(x) + 0.5f;

                    const float w0 = ((x1 - px) * (y2 - py) - (y1 - py) * (x2 - px)) * invArea;
                    const float w1 = ((x2 - px) * (y0 - py) - (y2 - py) * (x0 - px)) * invArea;
                    const float w2 = 1.0f - w0 - w1;

                    if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f)
                    {
                        continue;
                    }

                    const float u = v0.uv.x * w0 + v1.uv.x * w1 + v2.uv.x * w2;
                    const float v = v0.uv.y * w0 + v1.uv.y * w1 + v2.uv.y * w2;

                    const float texA = sampleTextureLinear(atlas, u, v);

                    const float r = c0.r * w0 + c1.r * w1 + c2.r * w2;
                    const float g = c0.g * w0 + c1.g * w1 + c2.g * w2;
                    const float b = c0.b * w0 + c1.b * w1 + c2.b * w2;
                    const float a = (c0.a * w0 + c1.a * w1 + c2.a * w2) * texA;

                    blendPixel(out, fbWidth, x, y, r, g, b, a);
                }
            }
        }
    } // namespace

    void renderImGui(ImDrawData*           drawData,
                     const int             width,
                     const int             height,
                     const Texture&        atlas,
                     const uint8_t         backgroundR,
                     const uint8_t         backgroundG,
                     const uint8_t         backgroundB,
                     const bool            transparentBackground,
                     std::vector<uint8_t>& outRgba)
    {
        outRgba.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u, 0);

        if (!transparentBackground)
        {
            for (size_t i = 0; i < outRgba.size(); i += 4)
            {
                outRgba[i + 0] = backgroundR;
                outRgba[i + 1] = backgroundG;
                outRgba[i + 2] = backgroundB;
                outRgba[i + 3] = 255;
            }
        }

        if (!drawData)
        {
            return;
        }

        const ImVec2 displayPos = drawData->DisplayPos;

        for (int listIndex = 0; listIndex < drawData->CmdListsCount; ++listIndex)
        {
            const ImDrawList* list = drawData->CmdLists[listIndex];
            for (int cmdIndex = 0; cmdIndex < list->CmdBuffer.Size; ++cmdIndex)
            {
                const ImDrawCmd& cmd = list->CmdBuffer[cmdIndex];
                if (cmd.UserCallback)
                {
                    continue;
                }
                if (cmd.ElemCount == 0)
                {
                    continue;
                }

                const int clipL = std::max(0, static_cast<int>(std::floor(cmd.ClipRect.x - displayPos.x)));
                const int clipT = std::max(0, static_cast<int>(std::floor(cmd.ClipRect.y - displayPos.y)));
                const int clipR = std::min(width, static_cast<int>(std::ceil(cmd.ClipRect.z - displayPos.x)));
                const int clipB = std::min(height, static_cast<int>(std::ceil(cmd.ClipRect.w - displayPos.y)));
                if (clipL >= clipR || clipT >= clipB)
                {
                    continue;
                }

                for (unsigned int i = 0; i + 2 < cmd.ElemCount; i += 3)
                {
                    const ImDrawIdx i0 = list->IdxBuffer[cmd.IdxOffset + i + 0];
                    const ImDrawIdx i1 = list->IdxBuffer[cmd.IdxOffset + i + 1];
                    const ImDrawIdx i2 = list->IdxBuffer[cmd.IdxOffset + i + 2];

                    const ImDrawVert& v0 = list->VtxBuffer[cmd.VtxOffset + i0];
                    const ImDrawVert& v1 = list->VtxBuffer[cmd.VtxOffset + i1];
                    const ImDrawVert& v2 = list->VtxBuffer[cmd.VtxOffset + i2];

                    rasterTriangle(v0, v1, v2, displayPos, width, height, clipL, clipT, clipR, clipB, atlas, outRgba);
                }
            }
        }
    }
} // namespace unpc_ui_preview
