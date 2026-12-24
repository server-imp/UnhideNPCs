#ifndef UNPC_UI_PREVIEW_IMGUI_IMPL_DX11_H
#define UNPC_UI_PREVIEW_IMGUI_IMPL_DX11_H
#pragma once

#include "imgui.h"

IMGUI_IMPL_API bool ImGui_ImplDX11_Init(void* device, void* device_context);
IMGUI_IMPL_API void ImGui_ImplDX11_Shutdown();
IMGUI_IMPL_API void ImGui_ImplDX11_NewFrame();
IMGUI_IMPL_API void ImGui_ImplDX11_RenderDrawData(ImDrawData* draw_data);
IMGUI_IMPL_API void ImGui_ImplDX11_InvalidateDeviceObjects();

#endif
