#ifndef UNHIDENPCS_UI_INPUT_HPP
#define UNHIDENPCS_UI_INPUT_HPP
#pragma once

#include <windows.h>

// Input for the overlay when it owns its ImGui context (proxy and injected mode).
//
// Window messages arrive on the game thread, rendering happens on another one, and ImGui is not
// thread safe. Messages are therefore queued and replayed by the render thread, which in turn
// publishes what the game thread needs to know. No lock is held while calling into Windows or
// ImGui, so the two threads can not block each other.
namespace ui::input
{
    // Window thread: returns true if the message belongs to the overlay and must not reach the game.
    bool onWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

    // Any thread: whether ImGui wants the keyboard. In the other modes this asks the host's context.
    bool wantsKeyboard();

    // Render thread: applies the queued messages, call before starting a new ImGui frame.
    void replay();

    // Render thread: publishes the state of ImGui, call after ending the frame.
    void publish();

    // Forgets everything. Only call while no window messages are being received.
    void reset();
} // namespace ui::input

#endif // UNHIDENPCS_UI_INPUT_HPP
