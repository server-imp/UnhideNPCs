#ifndef UNHIDENPCS_HOTKEY_HPP
#define UNHIDENPCS_HOTKEY_HPP

#include "nlohmann/json_fwd.hpp"

struct Hotkey
{
    std::string label {};
    uint32_t    vkCode {};

    bool ctrl {};
    bool shift {};
    bool alt {};

    bool active {};

    [[nodiscard]] std::string toString() const;
};

class HotkeyManager
{
private:
    struct
    {
        bool down[256] {};
        bool pressed[256] {};
    } _keyStates {};

    std::vector<std::pair<std::string, Hotkey>>          _hotkeys {};
    std::vector<std::function<void(const std::string&)>> _callbacks {};

    std::string _requiredWndClassName {};
    bool        _wndClassActive = true;

    std::string _hotkeyCapturing {};
    bool        _captureJustStarted {};

    std::filesystem::path _filePath;
    bool                  _needSave = false;

    // Key presses arrive on the game's window thread, rendering happens on another one. Guards all
    // of the above except for the callbacks, which are only registered during startup.
    mutable std::mutex _mutex {};

    // These require _mutex to be held.
    void                  renderHotkey(const std::string& id, Hotkey& hotkey);
    void                  stopCapturingLocked(bool clearHotkey);
    [[nodiscard]] Hotkey* getHotkey(const std::string& id);

    bool isHotkeyPressed(Hotkey& hotkey) const;

public:
    explicit HotkeyManager(const std::string& requiredWndClassName = "", std::filesystem::path filePath = "");

    uintptr_t onWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void               setRequiredWndClassName(const std::string& className);
    void               registerHotkey(const std::string& id, const std::string& label);
    void               unregisterHotkey(const std::string& id);
    void               triggerCallbacks(const std::string& id) const;
    void               registerCallback(const std::function<void(const std::string&)>& callback);
    void               update();
    void               renderHotkeys(float height = 150.0f);
    void               stopCapturing(bool clearHotkey = false);
    [[nodiscard]] bool isCapturing() const;

    void save();
    void load();
};

#endif // UNHIDENPCS_HOTKEY_HPP
