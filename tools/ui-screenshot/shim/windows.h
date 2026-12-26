#ifndef UNPC_UI_PREVIEW_WINDOWS_H
#define UNPC_UI_PREVIEW_WINDOWS_H
#pragma once

// Minimal Windows compatibility layer for the standalone UI screenshot tool.
// It only provides the types, constants and functions used by the UI translation
// units; none of the win32 functionality is actually performed.

#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>

using BOOL      = int;
using BYTE      = uint8_t;
using DWORD     = uint32_t;
using HANDLE    = void*;
using HGLOBAL   = void*;
using HINSTANCE = void*;
using HMODULE   = void*;
using HWND      = void*;
using LONG      = long;
using LRESULT   = intptr_t;
using LPARAM    = intptr_t;
using LPCVOID   = const void*;
using LPVOID    = void*;
using SHORT     = short;
using UINT      = unsigned int;
using ULONG     = unsigned long;
using WPARAM    = uintptr_t;
using WORD      = uint16_t;
using WCHAR     = wchar_t;

#ifndef FALSE
#define FALSE 0
#endif
#ifndef TRUE
#define TRUE 1
#endif
#ifndef WINAPI
#define WINAPI
#endif
#ifndef CALLBACK
#define CALLBACK
#endif
#ifndef INVALID_HANDLE_VALUE
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#endif

#define PAGE_READWRITE      0x04
#define FILE_MAP_ALL_ACCESS 0xF001F
#define FILE_MAP_READ       0x0004

#define LOWORD(l)           (static_cast<WORD>((static_cast<uintptr_t>(l)) & 0xFFFFu))
#define HIWORD(l)           (static_cast<WORD>(((static_cast<uintptr_t>(l)) >> 16) & 0xFFFFu))

// Virtual keys
#define VK_LBUTTON          0x01
#define VK_RBUTTON          0x02
#define VK_MBUTTON          0x04
#define VK_XBUTTON1         0x05
#define VK_XBUTTON2         0x06
#define VK_BACK             0x08
#define VK_TAB              0x09
#define VK_RETURN           0x0D
#define VK_SHIFT            0x10
#define VK_CONTROL          0x11
#define VK_MENU             0x12
#define VK_PAUSE            0x13
#define VK_CAPITAL          0x14
#define VK_ESCAPE           0x1B
#define VK_F4               0x73
#define VK_SPACE            0x20
#define VK_END              0x23
#define VK_HOME             0x24
#define VK_LEFT             0x25
#define VK_UP               0x26
#define VK_RIGHT            0x27
#define VK_DOWN             0x28
#define VK_A                0x41
#define VK_U                0x55
#define VK_LSHIFT           0xA0
#define VK_RSHIFT           0xA1
#define VK_LCONTROL         0xA2
#define VK_RCONTROL         0xA3
#define VK_LMENU            0xA4
#define VK_RMENU            0xA5
#define VK_NONAME           0xFC

// Window messages
#define WM_SETCURSOR        0x0020
#define WM_KEYDOWN          0x0100
#define WM_KEYUP            0x0101
#define WM_CHAR             0x0102
#define WM_SYSKEYDOWN       0x0104
#define WM_SYSKEYUP         0x0105
#define WM_SYSCHAR          0x0106
#define WM_MOUSEMOVE        0x0200
#define WM_LBUTTONDOWN      0x0201
#define WM_LBUTTONUP        0x0202
#define WM_LBUTTONDBLCLK    0x0203
#define WM_RBUTTONDOWN      0x0204
#define WM_RBUTTONUP        0x0205
#define WM_RBUTTONDBLCLK    0x0206
#define WM_MBUTTONDOWN      0x0207
#define WM_MBUTTONUP        0x0208
#define WM_MBUTTONDBLCLK    0x0209
#define WM_MOUSEWHEEL       0x020A
#define WM_XBUTTONDOWN      0x020B
#define WM_XBUTTONUP        0x020C
#define WM_XBUTTONDBLCLK    0x020D
#define WM_MOUSEHWHEEL      0x020E

#define SW_SHOWNORMAL       1
#define MAPVK_VK_TO_VSC     0

inline SHORT GetAsyncKeyState(int)
{
    return 0;
}

inline SHORT GetKeyState(int)
{
    return 0;
}

inline uint64_t GetTickCount64()
{
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

inline UINT MapVirtualKey(UINT vk, UINT)
{
    return vk;
}

inline int GetKeyNameTextA(LONG lParam, char* buffer, int size)
{
    if (!buffer || size <= 0)
    {
        return 0;
    }
    const int vk      = static_cast<int>((static_cast<uintptr_t>(lParam) >> 16) & 0xFFu);
    const int written = std::snprintf(buffer, static_cast<size_t>(size), "Key %d", vk);
    return written > 0 ? written : 0;
}

inline DWORD GetLastError()
{
    return 0;
}

inline HANDLE OpenFileMappingA(DWORD, BOOL, const char*)
{
    return nullptr;
}

inline HANDLE CreateFileMappingA(HANDLE, void*, DWORD, DWORD, DWORD, const char*)
{
    return nullptr;
}

inline LPVOID MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, size_t)
{
    return nullptr;
}

inline BOOL CloseHandle(HANDLE)
{
    return TRUE;
}

inline HINSTANCE ShellExecuteA(HWND, const char*, const char*, const char*, const char*, int)
{
    return nullptr;
}

inline int strcpy_s(char* destination, size_t destinationSize, const char* source)
{
    if (!destination || destinationSize == 0)
    {
        return 0;
    }
    if (!source)
    {
        destination[0] = '\0';
        return 0;
    }
    std::snprintf(destination, destinationSize, "%s", source);
    return 0;
}

#endif // UNPC_UI_PREVIEW_WINDOWS_H
