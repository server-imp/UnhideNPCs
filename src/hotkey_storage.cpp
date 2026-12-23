#include "hotkey.hpp"

#include <iomanip>

#include "fw.hpp"
#include "nlohmann/json.hpp"

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Hotkey, vkCode, ctrl, shift, alt)

void HotkeyManager::save()
{
    const std::filesystem::path dir = _filePath.parent_path();
    if (!exists(dir))
    {
        create_directories(dir);
    }

    std::ofstream file(_filePath);
    if (!file.is_open())
    {
        LOG_ERR("Failed to open {} for writing", _filePath.string());
        return;
    }

    const nlohmann::json json = _hotkeys;

    file << std::setw(4) << json << '\n';

    _needSave = false;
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

    nlohmann::json json;
    file >> json;

    std::vector<std::pair<std::string, Hotkey>> hotkeys = json;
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
