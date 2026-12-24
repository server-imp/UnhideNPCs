#ifndef UNHIDENPCS_PLAYER_LIST_HPP
#define UNHIDENPCS_PLAYER_LIST_HPP
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

struct PlayerId
{
    uint64_t hi {};
    uint64_t lo {};

    bool operator==(const PlayerId& other) const
    {
        return hi == other.hi && lo == other.lo;
    }
};

struct PlayerIdHash
{
    size_t operator()(const PlayerId& id) const noexcept
    {
        const uint64_t mixed = id.hi ^ (id.lo + 0x9e3779b97f4a7c15ULL + (id.hi << 6) + (id.hi >> 2));
        return static_cast<size_t>(mixed ^ (mixed >> 32));
    }
};

using PlayerListDigest = std::array<uint8_t, 16>;

enum class PlayerListAction : uint8_t
{
    Hide,
    Show,
};

struct PlayerListEntry
{
    PlayerListDigest id {};
    std::string      label {};
    PlayerListAction action {PlayerListAction::Hide};
    bool             applyToOwned {true};
    bool             applyToNameTag {false};
};

class PlayerList
{
private:
    mutable std::shared_mutex                                            _mutex {};
    mutable std::shared_mutex                                            _digestMutex {};
    mutable std::unordered_map<PlayerId, PlayerListDigest, PlayerIdHash> _digestCache {};
    std::filesystem::path                                                _filePath {};
    std::vector<PlayerListEntry>                                         _entries {};
    bool                                                                 _loaded {false};
    bool                                                                 _needSave {false};

    static int hexValue(const char c)
    {
        if (c >= '0' && c <= '9')
        {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f')
        {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F')
        {
            return c - 'A' + 10;
        }
        return -1;
    }

    static char hexDigit(const int value)
    {
        static constexpr char digits[] = "0123456789abcdef";
        return digits[value & 0xF];
    }

public:
    explicit PlayerList(std::filesystem::path filePath = {}) : _filePath(std::move(filePath)) {}

    void load();
    void save();

    [[nodiscard]] bool loaded() const
    {
        std::shared_lock lock(_mutex);
        return _loaded;
    }

    [[nodiscard]] bool empty() const
    {
        std::shared_lock lock(_mutex);
        return _entries.empty();
    }

    // Returns the configured action if the player ID matches an entry. For player-owned
    // characters (not the player themselves), entries only apply when applyToOwned is set.
    [[nodiscard]] std::optional<PlayerListAction>
    findAction(const PlayerId& id, bool isPlayer, bool isPlayerOwned) const;

    [[nodiscard]] std::optional<PlayerListAction>
    findNameTagAction(const PlayerId& id, bool isPlayer, bool isPlayerOwned) const;

    [[nodiscard]] std::optional<PlayerListDigest> digestFor(const PlayerId& id) const;

    // Computes the keyed digest and inserts a new entry. Returns false if the ID is already
    // present or the digest could not be computed.
    bool addEntry(const PlayerId&    id,
                  const std::string& label,
                  PlayerListAction   action,
                  bool               applyToOwned,
                  bool               applyToNameTag = false);

    bool addDigest(const PlayerListDigest& digest,
                   const std::string&      label,
                   PlayerListAction        action,
                   bool                    applyToOwned,
                   bool                    applyToNameTag = false)
    {
        std::unique_lock lock(_mutex);
        for (const auto& entry : _entries)
        {
            if (entry.id == digest)
            {
                return false;
            }
        }
        _entries.push_back(PlayerListEntry {digest, label, action, applyToOwned, applyToNameTag});
        _needSave = true;
        return true;
    }

    bool updateEntry(const PlayerListDigest& digest,
                     const std::string&      label,
                     PlayerListAction        action,
                     bool                    applyToOwned,
                     bool                    applyToNameTag = false)
    {
        std::unique_lock lock(_mutex);
        for (auto& entry : _entries)
        {
            if (entry.id == digest)
            {
                entry.label          = label;
                entry.action         = action;
                entry.applyToOwned   = applyToOwned;
                entry.applyToNameTag = applyToNameTag;
                _needSave            = true;
                return true;
            }
        }
        return false;
    }

    bool removeEntry(const PlayerListDigest& digest)
    {
        std::unique_lock lock(_mutex);
        for (auto it = _entries.begin(); it != _entries.end(); ++it)
        {
            if (it->id == digest)
            {
                _entries.erase(it);
                _needSave = true;
                return true;
            }
        }
        return false;
    }

    [[nodiscard]] std::vector<PlayerListEntry> entries() const
    {
        std::shared_lock lock(_mutex);
        return _entries;
    }

    [[nodiscard]] std::filesystem::path filePath() const
    {
        std::shared_lock lock(_mutex);
        return _filePath;
    }

    static std::string formatDigest(const PlayerListDigest& digest)
    {
        std::string result;
        result.reserve(digest.size() * 2);
        for (const auto byte : digest)
        {
            result.push_back(hexDigit(byte >> 4));
            result.push_back(hexDigit(byte & 0xF));
        }
        return result;
    }

    static std::optional<PlayerListDigest> parseDigest(const std::string_view text)
    {
        if (text.size() != 32)
        {
            return std::nullopt;
        }

        PlayerListDigest digest {};
        for (size_t i = 0; i < digest.size(); ++i)
        {
            const int high = hexValue(text[i * 2]);
            const int low  = hexValue(text[i * 2 + 1]);
            if (high < 0 || low < 0)
            {
                return std::nullopt;
            }
            digest[i] = static_cast<uint8_t>((high << 4) | low);
        }
        return digest;
    }

    static std::string fingerprint(const PlayerListDigest& digest, const size_t bytes = 4)
    {
        const size_t count = std::min(bytes, digest.size());
        std::string  result;
        result.reserve(count * 2);
        for (size_t i = 0; i < count; ++i)
        {
            result.push_back(hexDigit(digest[i] >> 4));
            result.push_back(hexDigit(digest[i] & 0xF));
        }
        return result;
    }
};

#endif // UNHIDENPCS_PLAYER_LIST_HPP
