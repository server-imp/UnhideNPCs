# UnhideNPCs UI screenshot tool

A standalone Linux/desktop tool that renders the plugin's real ImGui interface off-screen
without Guild Wars 2, a Windows build, or a GPU. It compiles the production `src/ui.cpp`,
`src/ui_render.cpp`, and `src/hotkey.cpp` against small compatibility shims, rasterizes the
resulting ImGui draw data with a built-in software rasterizer, and writes PNG files.

## Build

```sh
cmake -S tools/ui-screenshot -B /tmp/unpc-ui-build -G Ninja
cmake --build /tmp/unpc-ui-build
```

The build reuses `build/release/_deps/imgui_1800-src` when present. Otherwise it fetches the
same ImGui v1.80 revision as the plugin build. Pass `-DUNPC_UI_TOOL_IMGUI_DIR=/path/to/imgui`
to use an existing checkout.

## Usage

```sh
# Render the default Characters tab
/tmp/unpc-ui-build/unpc-ui-screenshot -o characters.png

# Render a specific tab
/tmp/unpc-ui-build/unpc-ui-screenshot --tab Limits -o limits.png

# Render every tab into a directory
/tmp/unpc-ui-build/unpc-ui-screenshot --all-tabs --out-dir shots/

# Other useful options
/tmp/unpc-ui-build/unpc-ui-screenshot --help
/tmp/unpc-ui-build/unpc-ui-screenshot --list-tabs
```

Options include canvas size (`--width`, `--height`), window position (`--window-pos X,Y`),
font size (`--font-size`), background color (`--background '#232833'`), transparent output
(`--transparent`), cropping to the overlay window (`--crop-window`), and runtime mode (`--mode injected|proxy|nexus|arcdps`).

> The interactive widgets are rendered but not clicked; the tool is intended for visual
> verification/screenshot generation of the current UI code and theme. Screenshots use the
> release UI (the Developer tab is excluded) and enable `Custom` priority mode so the priority
> ordering chips are visible on the Limits tab.
