#include "player_list.hpp"

#include "fw.hpp"
#include "unpc_private_key.hpp"

#include <bcrypt.h>
#include <fstream>
#include <iomanip>
#include <system_error>
#include <windows.h>

#include <nlohmann/json.hpp>

namespace
{
    bool computeDigest(const PlayerId& id, PlayerListDigest& out)
    {
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
        {
            return false;
        }

        BCRYPT_HASH_HANDLE hash    = nullptr;
        const auto         key     = const_cast<PUCHAR>(unpc::private_key::kPlayerListKey.data());
        const auto         keySize = static_cast<ULONG>(unpc::private_key::kPlayerListKey.size());
        if (BCryptCreateHash(algorithm, &hash, nullptr, 0, key, keySize, 0) < 0)
        {
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return false;
        }

        const auto              domain = std::string_view(unpc::private_key::kPlayerListDomain);
        std::array<uint8_t, 16> idBytes {};
        for (size_t i = 0; i < 8; ++i)
        {
            idBytes[i]     = static_cast<uint8_t>((id.hi >> (56 - i * 8)) & 0xFF);
            idBytes[8 + i] = static_cast<uint8_t>((id.lo >> (56 - i * 8)) & 0xFF);
        }

        bool ok = BCryptHashData(hash,
                                 const_cast<PUCHAR>(reinterpret_cast<const uint8_t*>(domain.data())),
                                 static_cast<ULONG>(domain.size()),
                                 0)
               >= 0;
        if (ok)
        {
            ok = BCryptHashData(hash, idBytes.data(), static_cast<ULONG>(idBytes.size()), 0) >= 0;
        }

        std::array<uint8_t, 32> fullDigest {};
        if (ok)
        {
            ok = BCryptFinishHash(hash, fullDigest.data(), static_cast<ULONG>(fullDigest.size()), 0) >= 0;
        }

        BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(algorithm, 0);

        if (!ok)
        {
            return false;
        }

        std::copy_n(fullDigest.begin(), out.size(), out.begin());
        return true;
    }
} // namespace

void PlayerList::load()
{
    std::filesystem::path path;
    {
        std::shared_lock lock(_mutex);
        path = _filePath;
    }

    if (path.empty())
    {
        std::unique_lock lock(_mutex);
        _loaded = true;
        return;
    }

    std::ifstream file(path);
    if (!file.is_open())
    {
        std::unique_lock lock(_mutex);
        _loaded = true;
        return;
    }

    const auto json = nlohmann::json::parse(file, nullptr, false);
    if (json.is_discarded() || !json.is_object())
    {
        LOG_ERR("Failed to parse player list {}", path.string());
        std::unique_lock lock(_mutex);
        _loaded = true;
        return;
    }

    std::vector<PlayerListEntry> loadedEntries;
    if (json.contains("entries") && json["entries"].is_array())
    {
        for (const auto& item : json["entries"])
        {
            if (!item.is_object())
            {
                continue;
            }

            const auto idText = item.value("id", std::string {});
            const auto digest = parseDigest(idText);
            if (!digest)
            {
                LOG_WARN("Skipping player list entry with invalid id");
                continue;
            }

            PlayerListEntry entry {};
            entry.id    = *digest;
            entry.label = item.value("label", std::string {"Player"});
            entry.action =
                item.value("mode", std::string {"hide"}) == "show" ? PlayerListAction::Show : PlayerListAction::Hide;
            entry.applyToOwned   = item.value("applyToOwned", true);
            entry.applyToNameTag = item.value("applyToNameTag", false);
            loadedEntries.push_back(std::move(entry));
        }
    }

    std::unique_lock lock(_mutex);
    _entries  = std::move(loadedEntries);
    _loaded   = true;
    _needSave = false;
    LOG_INFO("Loaded {} custom player list entries", _entries.size());
}

void PlayerList::save()
{
    std::unique_lock lock(_mutex);
    if (!_needSave)
    {
        return;
    }

    if (_filePath.empty())
    {
        _needSave = false;
        return;
    }

    const auto parent = _filePath.parent_path();
    if (!parent.empty())
    {
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
    }

    nlohmann::json json;
    json["entries"] = nlohmann::json::array();

    for (const auto& entry : _entries)
    {
        json["entries"].push_back({
            {            "id",                                   formatDigest(entry.id)},
            {         "label",                                              entry.label},
            {          "mode", entry.action == PlayerListAction::Show ? "show" : "hide"},
            {  "applyToOwned",                                       entry.applyToOwned},
            {"applyToNameTag",                                     entry.applyToNameTag},
        });
    }

    std::filesystem::path tempPath = _filePath;
    tempPath += ".tmp";

    std::ofstream file(tempPath, std::ios::binary | std::ios::trunc);
    if (!file.is_open())
    {
        LOG_ERR("Failed to open {} for writing", tempPath.string());
        return;
    }

    file << std::setw(4) << json << '\n';
    file.close();
    if (!file)
    {
        LOG_ERR("Failed to write {}", tempPath.string());
        std::error_code ec;
        std::filesystem::remove(tempPath, ec);
        return;
    }

    if (!MoveFileExW(tempPath.c_str(), _filePath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        LOG_ERR("Failed to replace {} (error {})", _filePath.string(), GetLastError());
        std::error_code ec;
        std::filesystem::remove(tempPath, ec);
        return;
    }

    _needSave = false;
}

std::optional<PlayerListAction>
PlayerList::findAction(const PlayerId& id, const bool isPlayer, const bool isPlayerOwned) const
{
    if (!isPlayer && !isPlayerOwned)
    {
        return std::nullopt;
    }

    std::shared_lock lock(_mutex);
    if (_entries.empty())
    {
        return std::nullopt;
    }

    const auto digest = digestFor(id);
    if (!digest)
    {
        return std::nullopt;
    }

    for (const auto& entry : _entries)
    {
        if (entry.id != *digest)
        {
            continue;
        }
        if (isPlayer || entry.applyToOwned)
        {
            return entry.action;
        }
    }
    return std::nullopt;
}

std::optional<PlayerListAction>
PlayerList::findNameTagAction(const PlayerId& id, const bool isPlayer, const bool isPlayerOwned) const
{
    if (!isPlayer && !isPlayerOwned)
    {
        return std::nullopt;
    }

    std::shared_lock lock(_mutex);
    if (_entries.empty())
    {
        return std::nullopt;
    }

    const auto digest = digestFor(id);
    if (!digest)
    {
        return std::nullopt;
    }

    for (const auto& entry : _entries)
    {
        if (entry.id != *digest || !entry.applyToNameTag)
        {
            continue;
        }
        if (isPlayer || entry.applyToOwned)
        {
            return entry.action;
        }
    }
    return std::nullopt;
}

std::optional<PlayerListDigest> PlayerList::digestFor(const PlayerId& id) const
{
    {
        std::shared_lock lock(_digestMutex);
        const auto       it = _digestCache.find(id);
        if (it != _digestCache.end())
        {
            return it->second;
        }
    }

    PlayerListDigest digest {};
    if (!computeDigest(id, digest))
    {
        return std::nullopt;
    }

    {
        std::unique_lock lock(_digestMutex);
        if (_digestCache.size() >= 4096)
        {
            _digestCache.clear();
        }
        _digestCache.emplace(id, digest);
    }
    return digest;
}

bool PlayerList::addEntry(
    const PlayerId& id, const std::string& label, PlayerListAction action, bool applyToOwned, bool applyToNameTag)
{
    PlayerListDigest digest {};
    if (!computeDigest(id, digest))
    {
        LOG_ERR("Failed to compute player list digest");
        return false;
    }
    return addDigest(digest, label, action, applyToOwned, applyToNameTag);
}
