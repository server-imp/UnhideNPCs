#ifndef UNPC_UI_PREVIEW_IMGUI_IMPL_WIN32_H
#define UNPC_UI_PREVIEW_IMGUI_IMPL_WIN32_H
#pragma once

#include <windows.h>
#include "imgui.h"

IMGUI_IMPL_API bool    ImGui_ImplWin32_Init(void* hwnd);
IMGUI_IMPL_API void    ImGui_ImplWin32_Shutdown();
IMGUI_IMPL_API void    ImGui_ImplWin32_NewFrame();
IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

#endif
