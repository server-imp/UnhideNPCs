cmake_minimum_required(VERSION 3.20)
project(unpc_ui_screenshot LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(UNPC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")

# Reuse the ImGui checkout fetched by the main build if it exists; otherwise fetch the
# same v1.80 revision used by the plugin so the rendered UI matches production.
set(UNPC_UI_TOOL_IMGUI_DIR "" CACHE PATH "Path to an ImGui v1.80 source tree")
if (NOT UNPC_UI_TOOL_IMGUI_DIR)
    set(_imgui_candidate "${UNPC_ROOT}/build/release/_deps/imgui_1800-src")
    if (EXISTS "${_imgui_candidate}/imgui.cpp")
        set(UNPC_UI_TOOL_IMGUI_DIR "${_imgui_candidate}")
    endif ()
endif ()
if (NOT UNPC_UI_TOOL_IMGUI_DIR)
    include(FetchContent)
    FetchContent_Declare(
            imgui_1800
            URL "https://github.com/ocornut/imgui/archive/58075c4414b985b352d10718b02a8c43f25efd7c.tar.gz"
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(imgui_1800)
    set(UNPC_UI_TOOL_IMGUI_DIR "${imgui_1800_SOURCE_DIR}")
endif ()

string(TIMESTAMP UNPC_VER_YEAR "%Y" UTC)
string(TIMESTAMP UNPC_VER_MONTH "%m" UTC)
string(REGEX REPLACE "^0" "" UNPC_VER_MONTH "${UNPC_VER_MONTH}")
string(TIMESTAMP UNPC_VER_DAY "%d" UTC)
string(REGEX REPLACE "^0" "" UNPC_VER_DAY "${UNPC_VER_DAY}")
string(TIMESTAMP UNPC_VER_HOUR "%H" UTC)
string(REGEX REPLACE "^0" "" UNPC_VER_HOUR "${UNPC_VER_HOUR}")
string(TIMESTAMP UNPC_VER_MINUTE "%M" UTC)
set(UNPC_VER_BUILD "${UNPC_VER_HOUR}${UNPC_VER_MINUTE}")
set(UNPC_VER_STRING "${UNPC_VER_YEAR}.${UNPC_VER_MONTH}.${UNPC_VER_DAY}.${UNPC_VER_BUILD}")
configure_file("${UNPC_ROOT}/src/version.hpp.in" "${CMAKE_CURRENT_BINARY_DIR}/generated/version.hpp" @ONLY)

add_executable(unpc-ui-screenshot
        main.cpp
        software_renderer.cpp
        stubs.cpp
        "${UNPC_ROOT}/src/ui.cpp"
        "${UNPC_ROOT}/src/ui_render.cpp"
        "${UNPC_ROOT}/src/hotkey.cpp"
        "${UNPC_UI_TOOL_IMGUI_DIR}/imgui.cpp"
        "${UNPC_UI_TOOL_IMGUI_DIR}/imgui_draw.cpp"
        "${UNPC_UI_TOOL_IMGUI_DIR}/imgui_tables.cpp"
        "${UNPC_UI_TOOL_IMGUI_DIR}/imgui_widgets.cpp"
)

target_include_directories(unpc-ui-screenshot PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/shim"
        "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
        "${UNPC_ROOT}/src"
        "${UNPC_UI_TOOL_IMGUI_DIR}"
)

target_precompile_headers(unpc-ui-screenshot PRIVATE "${UNPC_ROOT}/src/pch_imgui.hpp")

# Match the release UI: the Developer tab is not part of screenshots.
target_compile_definitions(unpc-ui-screenshot PRIVATE BUILDING_ON_GITHUB=1)

if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(unpc-ui-screenshot PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare)
endif ()
