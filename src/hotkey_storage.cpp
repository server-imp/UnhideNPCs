#include "hotkey.hpp"

#include "fw.hpp"
#include "nlohmann/json.hpp"

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Hotkey, vkCode, ctrl, shift, alt)

void HotkeyManager::save()
{
    nlohmann::json json;
    {
        std::lock_guard lock(_mutex);
        // Not retried on failure, this is called every tick. The next change tries again.
        _needSave = false;
        json      = _hotkeys;
    }

    util::writeFileAtomic(_filePath, json.dump(4) + '\n');
}

void HotkeyManager::load()
{
    if (!exists(_filePath))
    {
        return;
    }

    std::ifstream file(_filePath);
    if (!file.is_open())
    {
        LOG_ERR("Failed to open {} for reading", _filePath.string());
        return;
    }

    std::vector<std::pair<std::string, Hotkey>> hotkeys {};
    try
    {
        hotkeys = nlohmann::json::parse(file).get<decltype(hotkeys)>();
    }
    catch (const std::exception& e)
    {
        LOG_ERR("Failed to load hotkeys, using defaults: {}", e.what());
        file.close();
        util::backupFile(_filePath);
        return;
    }

    std::lock_guard lock(_mutex);
    for (auto& [id, hotkey] : hotkeys)
    {
        const auto hk = getHotkey(id);
        if (!hk)
        {
            LOG_WARN("Unknown hotkey \"{}\"", id);
            continue;
        }

        const Hotkey temp = hotkey;

        hk->vkCode = temp.vkCode;
        hk->ctrl   = temp.ctrl;
        hk->shift  = temp.shift;
        hk->alt    = temp.alt;

        if (hk->vkCode)
        {
            LOG_INFO("Loaded hotkey \"{}\": {}", id, hk->toString());
        }
    }
}
