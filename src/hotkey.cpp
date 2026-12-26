#include "hotkey.hpp"

#include "fw.hpp"
#include "imgui.h"
#include "ui.hpp"
#include "ui_input.hpp"
#include "unpc.hpp"

std::string Hotkey::toString() const
{
    if (vkCode == 0)
    {
        return "None";
    }

    std::string s;

    if (ctrl)
    {
        s += "Ctrl + ";
    }
    if (shift)
    {
        s += "Shift + ";
    }
    if (alt)
    {
        s += "Alt + ";
    }

    char       name[64] {};
    const auto scan = MapVirtualKey(vkCode, MAPVK_VK_TO_VSC);
    GetKeyNameTextA(scan << 16, name, 64);

    s += name;

    return s;
}

bool HotkeyManager::isHotkeyPressed(Hotkey& hotkey) const
{
    if (!_wndClassActive)
    {
        return false;
    }

    if (hotkey.vkCode == 0)
    {
        return false;
    }

    const bool pressed = _keyStates.down[hotkey.vkCode] && _keyStates.down[VK_CONTROL] == hotkey.ctrl
                      && _keyStates.down[VK_SHIFT] == hotkey.shift && _keyStates.down[VK_MENU] == hotkey.alt;

    if (pressed && !hotkey.active)
    {
        hotkey.active = true;
        return true;
    }

    if (!pressed)
    {
        hotkey.active = false;
    }

    return false;
}

HotkeyManager::HotkeyManager(const std::string& requiredWndClassName, std::filesystem::path filePath)
{
    setRequiredWndClassName(requiredWndClassName);
    _filePath = std::move(filePath);
}

uintptr_t HotkeyManager::onWndProc(HWND hWnd, const UINT msg, const WPARAM wParam, const LPARAM lParam)
{
    // key presses while Alt is held (and F10) arrive as WM_SYSKEYDOWN
    if (msg != WM_KEYDOWN && msg != WM_SYSKEYDOWN)
    {
        return msg;
    }

    const bool justPressed = (lParam & (1 << 30)) == 0;
    if (!justPressed)
    {
        return msg;
    }

    if (unpc::mumbleLink && unpc::mumbleLink->getContext().isTextboxFocused())
    {
        return msg;
    }

    if (ui::input::wantsKeyboard())
    {
        return msg;
    }

    std::unique_lock lock(_mutex);

    if (wParam == VK_ESCAPE && !_hotkeyCapturing.empty())
    {
        stopCapturingLocked(false); // cancel the capture, keep the previous binding
        return 0;
    }

    const auto vkCode = wParam;

    switch (vkCode)
    {
    case 0:
    case VK_LBUTTON:
    case VK_RBUTTON:
    case VK_MBUTTON:
    case VK_XBUTTON1:
    case VK_XBUTTON2:
    case VK_BACK:
    case VK_TAB:
    case VK_RETURN:
    case VK_PAUSE:
    case VK_CAPITAL:
    case VK_NONAME:
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
        return msg;
    default:
        break;
    }

    const bool ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt   = (GetKeyState(VK_MENU) & 0x8000) != 0;

    // never take Alt+F4 away from the game
    if (alt && vkCode == VK_F4)
    {
        return msg;
    }

    if (!_hotkeyCapturing.empty())
    {
        const auto hotkey = getHotkey(_hotkeyCapturing);
        if (!hotkey)
        {
            _hotkeyCapturing = "";
            return 0;
        }

        hotkey->vkCode = vkCode;
        hotkey->ctrl   = ctrl;
        hotkey->shift  = shift;
        hotkey->alt    = alt;
        hotkey->active = true; // prevent it from activating immediately

        LOG_INFO("Updated hotkey \"{}\" to {}", _hotkeyCapturing, hotkey->toString());

        _hotkeyCapturing = "";
        _needSave        = true;

        return 0;
    }

    std::vector<std::string> triggered;
    for (auto& [id, hotkey] : _hotkeys)
    {
        if (hotkey.vkCode == 0)
        {
            continue;
        }

        if (hotkey.vkCode != vkCode)
        {
            continue;
        }

        if (hotkey.ctrl != ctrl)
        {
            continue;
        }

        if (hotkey.shift != shift)
        {
            continue;
        }

        if (hotkey.alt != alt)
        {
            continue;
        }

        triggered.push_back(id);
    }

    // The callbacks call back into this class
    lock.unlock();
    for (const auto& id : triggered)
    {
        triggerCallbacks(id);
    }

    return msg;
}

void HotkeyManager::setRequiredWndClassName(const std::string& className)
{
    _requiredWndClassName = className;
}

void HotkeyManager::registerHotkey(const std::string& id, const std::string& label)
{
    std::lock_guard lock(_mutex);

    if (getHotkey(id))
    {
        LOG_WARN("Hotkey \"{}\" already registered", id);
        return;
    }

    _hotkeys.emplace_back(id, Hotkey {.label = label});
}

void HotkeyManager::unregisterHotkey(const std::string& id)
{
    std::lock_guard lock(_mutex);

    _hotkeys.erase(std::remove_if(_hotkeys.begin(),
                                  _hotkeys.end(),
                                  [&](const auto& pair)
                                  {
                                      return pair.first == id;
                                  }),
                   _hotkeys.end());
}

void HotkeyManager::triggerCallbacks(const std::string& id) const
{
    for (const auto& callback : _callbacks)
    {
        callback(id);
    }
}

void HotkeyManager::registerCallback(const std::function<void(const std::string&)>& callback)
{
    _callbacks.push_back(callback);
}

void HotkeyManager::update()
{
    {
        std::lock_guard lock(_mutex);
        if (!_needSave)
        {
            return;
        }
    }

    save();
}

void HotkeyManager::renderHotkey(const std::string& id, Hotkey& hotkey)
{
    ImGui::TableSetColumnIndex(0);
    ImGui::AlignTextToFramePadding();
    const bool capturing = _hotkeyCapturing == id;
    ImGui::TextUnformatted(capturing ? "Esc to cancel" : id.c_str());
    ui::tooltip(hotkey.label.c_str());
    ImGui::TableSetColumnIndex(1);

    ImGui::PushID(id.c_str());
    if (capturing)
    {
        if (ImGui::Button("Cancel", ImVec2(-FLT_MIN, 0)))
        {
            stopCapturingLocked(false); // keep the previous binding
        }
        ui::tooltip("Cancel capturing, keep the previous binding");
    }
    else
    {
        if (ImGui::Button(hotkey.toString().c_str(), ImVec2(-FLT_MIN, 0)))
        {
            _hotkeyCapturing    = id;
            _captureJustStarted = true;
        }
        ui::tooltip(hotkey.label.c_str());

        if (hotkey.vkCode != 0 && ImGui::BeginPopupContextItem("##reset"))
        {
            if (ImGui::MenuItem("Reset to None"))
            {
                hotkey.vkCode = 0;
                hotkey.ctrl   = false;
                hotkey.shift  = false;
                hotkey.alt    = false;
                hotkey.active = false;
                LOG_INFO("Updated hotkey \"{}\" to {}", id, hotkey.toString());
                _needSave = true;
            }
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();

    ImGui::TableSetColumnIndex(2);
    if (!capturing && hotkey.vkCode != 0)
    {
        ImGui::PushID((id + "_reset").c_str());
        if (ImGui::Button("x", ImVec2(-FLT_MIN, 0)))
        {
            hotkey.vkCode = 0;
            hotkey.ctrl   = false;
            hotkey.shift  = false;
            hotkey.alt    = false;
            hotkey.active = false;
            LOG_INFO("Updated hotkey \"{}\" to {}", id, hotkey.toString());
            _needSave = true;
        }
        ui::tooltip("Reset to None");
        ImGui::PopID();
    }
}

void HotkeyManager::renderHotkeys(const float height)
{
    std::lock_guard lock(_mutex);

    static char filter[128] {};

    const float initialCursorX = ImGui::GetCursorPosX();
    const float filterHeight   = ImGui::GetFrameHeightWithSpacing();

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Filter");
    ui::tooltip("Filter hotkeys by name or description");
    ImGui::SameLine();
    ImGui::SetCursorPosX(initialCursorX + ui::labelOffset);
    ImGui::PushItemWidth(ui::fieldWidth);
    ImGui::InputTextWithHint("##hotkeyFilter", "Search hotkeys", filter, std::size(filter));
    ImGui::PopItemWidth();

    std::string query = filter;
    std::transform(query.begin(),
                   query.end(),
                   query.begin(),
                   [](const unsigned char c)
                   {
                       return static_cast<char>(std::tolower(c));
                   });

    const float tableHeight = std::max(80.0f, height - filterHeight);

    if (ImGui::BeginTable("hotkey_table",
                          3,
                          ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoBordersInBody | ImGuiTableFlags_ScrollY,
                          ImVec2(ui::labelOffset + ui::fieldWidth, tableHeight)))
    {
        ImGui::TableSetupColumn("Text", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Button", ImGuiTableColumnFlags_WidthFixed, ui::fieldWidth);
        ImGui::TableSetupColumn("Reset", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        for (auto& [id, hotkey] : _hotkeys)
        {
            if (!query.empty())
            {
                std::string haystack = id + " " + hotkey.label;
                std::transform(haystack.begin(),
                               haystack.end(),
                               haystack.begin(),
                               [](const unsigned char c)
                               {
                                   return static_cast<char>(std::tolower(c));
                               });
                if (haystack.find(query) == std::string::npos)
                {
                    continue;
                }
            }
            ImGui::TableNextRow();
            renderHotkey(id, hotkey);
        }
        ImGui::EndTable();
    }
}

void HotkeyManager::stopCapturing(const bool clearHotkey)
{
    std::lock_guard lock(_mutex);
    stopCapturingLocked(clearHotkey);
}

void HotkeyManager::stopCapturingLocked(const bool clearHotkey)
{
    if (!_hotkeyCapturing.empty())
    {
        if (clearHotkey)
        {
            const auto hotkey = getHotkey(_hotkeyCapturing);
            if (hotkey)
            {
                hotkey->vkCode = 0;
                _needSave      = true;
            }
        }

        _hotkeyCapturing = "";
    }
}

bool HotkeyManager::isCapturing() const
{
    std::lock_guard lock(_mutex);
    return !_hotkeyCapturing.empty();
}

Hotkey* HotkeyManager::getHotkey(const std::string& id)
{
    for (auto& [key, hotkey] : _hotkeys)
    {
        if (key == id)
        {
            return &hotkey;
        }
    }

    return nullptr;
}
