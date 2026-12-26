#ifndef UNHIDENPCS_UI_HPP
#define UNHIDENPCS_UI_HPP
#pragma once
#include "fw.hpp"

namespace ui
{
    extern float labelOffset;
    extern float fieldWidth;

    extern std::optional<std::unique_ptr<memory::hooks::D3D11>> d3dHook;
    extern std::optional<memory::hooks::WndProc>                wndProcHook;

    void tooltip(const char* text);

    bool checkbox(const char* label, const char* id, bool& value, const char* tip);

    struct CheckboxGroupEntry
    {
        const char* label {};
        const char* tooltip {};
        bool*       value {};
        bool*       changed {};

        CheckboxGroupEntry(const char* label, const char* tooltip, bool* value, bool* changed);
    };

    bool checkboxGroup(const char* label, const char* tooltip, const std::vector<CheckboxGroupEntry>& items);

    bool combo(const char* label, const char* id, int& value, const char* const* items, size_t count, const char* tip);

    bool sliderInt(
        const char* label, const char* id, int32_t& value, int32_t min, int32_t max, const char* fmt, const char* tip);

    bool sliderFloat(
        const char* label, const char* id, float& value, float min, float max, const char* fmt, const char* tip);

    bool button(const char* label);

    bool textbox(const char* tag, char* buffer, size_t bufferSize);

    bool textboxButton(const char* tag, const char* hint, char* buffer, size_t bufferSize, const char* buttonText);

    void separatorText(const char* text);

    bool textLink(const char* label, bool centered = false);

    void errorText(const char* text, bool& trigger, size_t displayTime);

    // Auto-size width helper: returns the content width the window needs (labelled column +
    // window padding) as cached on the last rendered frame.
    float contentWidth();

    void applyTheme();

    void renderOptions();

    void renderWindow();

    bool wasKeyPressed(int vKey);

    bool wasComboPressed(const std::initializer_list<int>& combo);

    uintptr_t onWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    uint32_t onWndProcNexus(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void onD3DPresent();

    void onD3DResizeBuffers(const memory::hooks::D3D11* hk, bool pre);

    bool onD3DStarted(const memory::hooks::D3D11* hk);

    bool onD3DShutdown(const memory::hooks::D3D11* hk);
} // namespace ui

#endif // UNHIDENPCS_UI_HPP
