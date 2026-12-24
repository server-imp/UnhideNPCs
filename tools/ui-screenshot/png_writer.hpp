#ifndef UNPC_UI_PREVIEW_PNG_WRITER_HPP
#define UNPC_UI_PREVIEW_PNG_WRITER_HPP
#pragma once

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace unpc_ui_preview
{
    inline uint32_t crc32(const uint8_t* data, const size_t size)
    {
        static uint32_t table[256] {};
        static bool     ready = false;
        if (!ready)
        {
            for (uint32_t n = 0; n < 256; ++n)
            {
                uint32_t c = n;
                for (int k = 0; k < 8; ++k)
                {
                    c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                }
                table[n] = c;
            }
            ready = true;
        }

        uint32_t crc = 0xFFFFFFFFu;
        for (size_t i = 0; i < size; ++i)
        {
            crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
        }
        return crc ^ 0xFFFFFFFFu;
    }

    inline uint32_t adler32(const uint8_t* data, const size_t size)
    {
        uint32_t a = 1;
        uint32_t b = 0;
        for (size_t i = 0; i < size; ++i)
        {
            a = (a + data[i]) % 65521u;
            b = (b + a) % 65521u;
        }
        return (b << 16) | a;
    }

    inline void appendBE32(std::vector<uint8_t>& out, const uint32_t value)
    {
        out.push_back(static_cast<uint8_t>((value >> 24) & 0xFFu));
        out.push_back(static_cast<uint8_t>((value >> 16) & 0xFFu));
        out.push_back(static_cast<uint8_t>((value >> 8) & 0xFFu));
        out.push_back(static_cast<uint8_t>(value & 0xFFu));
    }

    inline void appendChunk(std::vector<uint8_t>& out, const char type[4], const std::vector<uint8_t>& data)
    {
        appendBE32(out, static_cast<uint32_t>(data.size()));
        const size_t typeStart = out.size();
        out.insert(out.end(), type, type + 4);
        out.insert(out.end(), data.begin(), data.end());
        const uint32_t crc = crc32(out.data() + typeStart, 4 + data.size());
        appendBE32(out, crc);
    }

    // Writes a valid RGBA8 PNG using uncompressed (stored) DEFLATE blocks. This keeps the
    // tool completely self-contained (no zlib/libpng dependency).
    inline void writePng(const std::string& path, const int width, const int height, const std::vector<uint8_t>& rgba)
    {
        if (width <= 0 || height <= 0)
        {
            throw std::runtime_error("invalid image size");
        }
        if (rgba.size() != static_cast<size_t>(width) * static_cast<size_t>(height) * 4u)
        {
            throw std::runtime_error("RGBA buffer size mismatch");
        }

        std::vector<uint8_t> raw;
        raw.reserve(static_cast<size_t>(height) * (1u + static_cast<size_t>(width) * 4u));
        for (int y = 0; y < height; ++y)
        {
            raw.push_back(0); // filter type: None
            const auto* row = rgba.data() + static_cast<size_t>(y) * static_cast<size_t>(width) * 4u;
            raw.insert(raw.end(), row, row + static_cast<size_t>(width) * 4u);
        }

        std::vector<uint8_t> zlib;
        zlib.push_back(0x78); // CMF: deflate, 32K window
        zlib.push_back(0x01); // FLG: no dict, fastest compression

        size_t offset = 0;
        while (offset < raw.size() || raw.empty())
        {
            const size_t remaining  = raw.size() - offset;
            const size_t blockSize  = remaining > 65535u ? 65535u : remaining;
            const bool   finalBlock = offset + blockSize >= raw.size();
            zlib.push_back(finalBlock ? 0x01 : 0x00); // BFINAL + BTYPE=00 (stored)

            const uint16_t len  = static_cast<uint16_t>(blockSize);
            const uint16_t nlen = static_cast<uint16_t>(~len);
            zlib.push_back(static_cast<uint8_t>(len & 0xFFu));
            zlib.push_back(static_cast<uint8_t>((len >> 8) & 0xFFu));
            zlib.push_back(static_cast<uint8_t>(nlen & 0xFFu));
            zlib.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFFu));
            zlib.insert(zlib.end(),
                        raw.begin() + static_cast<ptrdiff_t>(offset),
                        raw.begin() + static_cast<ptrdiff_t>(offset + blockSize));
            offset += blockSize;
            if (raw.empty())
            {
                break;
            }
        }

        appendBE32(zlib, adler32(raw.data(), raw.size()));

        std::vector<uint8_t> png;
        const uint8_t        signature[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
        png.insert(png.end(), signature, signature + 8);

        std::vector<uint8_t> ihdr;
        appendBE32(ihdr, static_cast<uint32_t>(width));
        appendBE32(ihdr, static_cast<uint32_t>(height));
        ihdr.push_back(8); // bit depth
        ihdr.push_back(6); // color type: RGBA
        ihdr.push_back(0); // compression
        ihdr.push_back(0); // filter
        ihdr.push_back(0); // interlace
        appendChunk(png, "IHDR", ihdr);
        appendChunk(png, "IDAT", zlib);
        appendChunk(png, "IEND", {});

        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file)
        {
            throw std::runtime_error("failed to open output file: " + path);
        }
        file.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        if (!file)
        {
            throw std::runtime_error("failed to write output file: " + path);
        }
    }
} // namespace unpc_ui_preview

#endif
