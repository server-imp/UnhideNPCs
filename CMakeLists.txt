cmake_minimum_required(VERSION 3.31)
set(PROJECT_NAME "UnhideNPCs")
project(${PROJECT_NAME} LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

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

file(WRITE "${CMAKE_BINARY_DIR}/version.txt" "${UNPC_VER_STRING}")

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/version.rc @ONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/version.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/version.hpp @ONLY)

if (DEFINED ENV{GITHUB_ACTIONS} AND "$ENV{GITHUB_ACTIONS}" STREQUAL "true")
    set(BUILDING_ON_GITHUB TRUE)
    add_compile_definitions(BUILDING_ON_GITHUB)
else ()
    set(BUILDING_ON_GITHUB FALSE)
endif ()
message(STATUS "Building on GitHub Actions: ${BUILDING_ON_GITHUB}")

# Only GitHub release builds need both the proxy/nexus DLL and the ArcDPS DLL.
# Local development builds only the default UnhideNPCs target unless explicitly enabled.
if (BUILDING_ON_GITHUB)
    set(UNPC_BUILD_ARCDPS ON)
else ()
    option(UNPC_BUILD_ARCDPS "Build the ArcDPS variant as well" OFF)
endif ()
message(STATUS "Building ArcDPS variant: ${UNPC_BUILD_ARCDPS}")

option(UNPC_ENABLE_LTO "Enable MSVC link-time optimization (/GL /LTCG)" ${BUILDING_ON_GITHUB})

include(FetchContent)
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "" FORCE)

# If compiled on GitHub Actions, fetch UnhideNPCs-RE and fw
if (BUILDING_ON_GITHUB)
    FetchContent_Declare(
            UnhideNPCs_RE
            GIT_REPOSITORY "https://github.com/server-imp/UnhideNPCs-RE.git"
            GIT_TAG "main"
            GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(UnhideNPCs_RE)
    FetchContent_Declare(
            fw
            GIT_REPOSITORY "https://github.com/server-imp/fw.git"
            GIT_TAG "master"
            GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(fw)
    set(UNPC_RE_SOURCE_DIR "${UnhideNPCs_RE_SOURCE_DIR}")
else ()
    set(UNPC_RE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../UnhideNPCs-RE")
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../fw ${CMAKE_BINARY_DIR}/_deps/fw-build)
endif ()

FetchContent_Declare(
        imgui_1800
        URL "https://github.com/ocornut/imgui/archive/58075c4414b985b352d10718b02a8c43f25efd7c.tar.gz" # v1.80
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        PATCH_COMMAND git apply --ignore-whitespace "${CMAKE_SOURCE_DIR}/patches/imgui-xinput-lowercase.patch"
)
FetchContent_MakeAvailable(imgui_1800)
add_library(imgui_1800 STATIC
        ${imgui_1800_SOURCE_DIR}/imgui.cpp
        ${imgui_1800_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_1800_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_1800_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_1800_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
        ${imgui_1800_SOURCE_DIR}/backends/imgui_impl_win32.cpp
)
target_include_directories(imgui_1800 PUBLIC ${imgui_1800_SOURCE_DIR})
target_compile_definitions(imgui_1800 PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)

if (UNPC_BUILD_ARCDPS)
    FetchContent_Declare(
            imgui_19270
            URL "https://github.com/ocornut/imgui/archive/dac07199cfd761113d966eb8ad739254e10df2fe.tar.gz" # v1.92.7
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            #PATCH_COMMAND git apply --ignore-whitespace "${CMAKE_SOURCE_DIR}/patches/imgui-xinput-lowercase.patch"
    )
    FetchContent_MakeAvailable(imgui_19270)
    add_library(imgui_19270 STATIC
            ${imgui_19270_SOURCE_DIR}/imgui.cpp
            ${imgui_19270_SOURCE_DIR}/imgui_draw.cpp
            ${imgui_19270_SOURCE_DIR}/imgui_tables.cpp
            ${imgui_19270_SOURCE_DIR}/imgui_widgets.cpp
            ${imgui_19270_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
            ${imgui_19270_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    )
    target_include_directories(imgui_19270 PUBLIC ${imgui_19270_SOURCE_DIR})
    target_compile_definitions(imgui_19270 PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
endif ()

FetchContent_Declare(
        Nexus
        URL "https://github.com/RaidcoreGG/RCGG-lib-nexus-api/archive/refs/tags/v6.1.tar.gz"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(Nexus)

function(apply_unpc_compile_options TARGET_NAME)
    if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(${TARGET_NAME} PRIVATE
                -ffunction-sections
                -fdata-sections
                -fno-strict-aliasing
        )
    endif ()

    if (MSVC)
        target_compile_options(${TARGET_NAME} PRIVATE
                /O2
                /Ob2
                /Oi
                /Ot
                /Gw
                /Gy
                /Zi
        )

        if (UNPC_ENABLE_LTO)
            target_compile_options(${TARGET_NAME} PRIVATE /GL)
        endif ()
    endif ()
endfunction()

set(UNPC_COMMON_SOURCES
        src/dllmain.cpp
        src/unpc.cpp
        src/unpc_visibility.cpp
        src/hotkey_storage.cpp
        src/player_list.cpp
        src/MumbleLink.cpp
        ${UNPC_RE_SOURCE_DIR}/src/gw2.cpp
        ${UNPC_RE_SOURCE_DIR}/src/hook.cpp
)

set(UNPC_IMGUI_SOURCES
        src/hotkey.cpp
        src/integration/arcdps.cpp
        src/integration/nexus.cpp
        src/ui.cpp
        src/ui_input.cpp
        src/ui_render.cpp
        ${UNPC_RE_SOURCE_DIR}/src/debug.cpp
)

if (UNPC_BUILD_ARCDPS)
    add_library(unpc_common OBJECT ${UNPC_COMMON_SOURCES})
    target_include_directories(unpc_common PRIVATE
            src
            ${UNPC_RE_SOURCE_DIR}/src
            ${nexus_SOURCE_DIR}
            ${CMAKE_CURRENT_BINARY_DIR}
    )
    target_link_libraries(unpc_common PRIVATE fw)
    target_precompile_headers(unpc_common PRIVATE src/pch.hpp)
    apply_unpc_compile_options(unpc_common)
    set(UNPC_SINGLE_TARGET_COMMON_SOURCES "")
else ()
    set(UNPC_SINGLE_TARGET_COMMON_SOURCES ${UNPC_COMMON_SOURCES})
endif ()

function(add_unhidenpcs_dll TARGET_NAME IMGUI_TARGET OUTPUT_NAME)
    add_library(${TARGET_NAME} SHARED
            ${UNPC_IMGUI_SOURCES}
            ${UNPC_SINGLE_TARGET_COMMON_SOURCES}
            ${CMAKE_CURRENT_BINARY_DIR}/version.rc
    )

    if (UNPC_IMGUI_VERSION)
        target_compile_definitions(${TARGET_NAME} PRIVATE UNPC_IMGUI_VERSION=${UNPC_IMGUI_VERSION})
    endif ()

    apply_unpc_compile_options(${TARGET_NAME})

    if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_link_options(${TARGET_NAME} PRIVATE
                -static
                -static-libgcc
                -static-libstdc++
                -Wl,--gc-sections
                "${CMAKE_SOURCE_DIR}/src/proxy/d3d9.def"
                "${CMAKE_SOURCE_DIR}/src/proxy/dxgi.def"
                "${CMAKE_SOURCE_DIR}/src/proxy/midimap.def"
        )
    endif ()

    if (MSVC)
        target_link_options(${TARGET_NAME} PRIVATE
                /OPT:REF
                /OPT:ICF
                /DEBUG
        )

        if (UNPC_ENABLE_LTO)
            target_link_options(${TARGET_NAME} PRIVATE /LTCG)
        endif ()
    endif ()

    set_target_properties(${TARGET_NAME} PROPERTIES
            PREFIX ""
            OUTPUT_NAME "${OUTPUT_NAME}"
            SUFFIX ".dll"
    )

    target_include_directories(${TARGET_NAME} PRIVATE
            src
            ${UNPC_RE_SOURCE_DIR}/src
            ${nexus_SOURCE_DIR}
            ${CMAKE_CURRENT_BINARY_DIR}
    )

    target_precompile_headers(${TARGET_NAME} PRIVATE src/pch_imgui.hpp)

    target_link_libraries(${TARGET_NAME} PRIVATE
            ${IMGUI_TARGET}
            fw
            bcrypt
    )

    if (UNPC_BUILD_ARCDPS)
        target_link_libraries(${TARGET_NAME} PRIVATE unpc_common)
    endif ()

    if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
                COMMAND ${CMAKE_OBJCOPY} --only-keep-debug $<TARGET_FILE:${TARGET_NAME}> $<TARGET_FILE:${TARGET_NAME}>.debug
                COMMAND ${CMAKE_STRIP} --strip-debug $<TARGET_FILE:${TARGET_NAME}>
                COMMAND ${CMAKE_OBJCOPY} --add-gnu-debuglink=$<TARGET_FILE_NAME:${TARGET_NAME}>.debug $<TARGET_FILE:${TARGET_NAME}>
        )
    endif ()
endfunction()

set(UNPC_IMGUI_VERSION 1800)
add_unhidenpcs_dll(
        UnhideNPCs
        imgui_1800
        UnhideNPCs
)

if (UNPC_BUILD_ARCDPS)
    set(UNPC_IMGUI_VERSION 19270)
    add_unhidenpcs_dll(
            UnhideNPCs_ArcDps
            imgui_19270
            UnhideNPCs_ArcDps
    )
endif ()
