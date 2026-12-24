# UnhideNPCs

Ever been annoyed that enemies, bosses and NPCs disappear when many players are nearby?  
UnhideNPCs keeps them visible.

Using this, you could even put `Character Model Limit` to `Lowest` and still see all enemies/bosses/NPCs!

It also includes optional filters for hiding players, player-owned characters, and nametags.

## Features

- Keep NPCs, players, and player-owned characters (pets, clones, minis, etc.) visible even when the game would cull them.
- Always show your current target.
- Filter unhidden NPCs by rank, attackable state, and distance.
- Hide players and player-owned characters by relationship (blocked, party/squad, guild, friends, strangers), combat state, instance state, or off-screen status.
- Manually curate players to always hide or always show from the dedicated **Players** tab, with editable names and optional matching for player-owned characters and nametags.
- Hide nametags, with an option to temporarily reveal them while holding `Alt`.
- Limit visible characters by per-category counts.
- Per-profile configuration and configurable hotkeys saved between sessions.

## Notes

All functionality is disabled in competitive modes (PvP and WvW).

Tested on Windows 11 25H2 and Fedora Linux 43 (GE-Proton10-30).

## In-Game Configuration

This add-on includes an in-game configuration interface.

> **Note:** You can CTRL+Click the sliders if you prefer typing the numbers.
>
> The image below may or may not show an older version of the plugin

<img width="45%" src="https://github.com/user-attachments/assets/7e8a0c04-3eba-40c8-a452-dd118e9b586d" />


## Installation

There are four different ways to use UnhideNPCs; only follow one of them.

`UnhideNPCs.dll` is the general-purpose build for Nexus, DLL proxy, and manual injection. `UnhideNPCs_ArcDps.dll` is the ArcDPS plugin build.

### 1) Nexus (recommended)

1. It's available in-game in the Nexus Library

### 2) ArcDPS

1. Download `UnhideNPCs_ArcDps.dll` from [Releases](https://github.com/server-imp/UnhideNPCs/releases).
2. Place it in your game folder (e.g. `C:\Program Files\Guild Wars 2`).
3. ArcDPS will load the plugin automatically on the next launch.

### 3) DLL Proxy

1. Download `UnhideNPCs.dll` from [Releases](https://github.com/server-imp/UnhideNPCs/releases).
2. Rename it to one of the following: `dxgi.dll`/`midimap.dll`/`d3d9.dll`.
    - Note: `midimap.dll` does not appear to work on Linux/Proton in my tests
3. Place it in your game folder.
4. The game will load it automatically on the next launch.

### 4) Manual injection (for developers/testing mainly)

1. Inject `UnhideNPCs.dll` using your injector of choice, a simple one is included in the project for convenience.
2. When injected:
    - Press `END` to unload the plugin so it can be reloaded without restarting the game.

## Configuration

Hotkeys are saved at `<game folder>/addons/UnhideNPCs/hotkeys.json`.

Settings are saved at `<game folder>/addons/UnhideNPCs/settings.json`.

The curated player list is saved separately at `<game folder>/addons/UnhideNPCs/player-list.json`. Raw player IDs are never stored; entries contain only keyed digests and your editable labels.

## License

This project is licensed under the **GNU General Public License v3.0 (GPLv3)**.  
You are free to use, modify and distribute this software under the terms of the GPLv3.  
See the [LICENSE](LICENSE) file for full details.

## Development

To preview or capture screenshots of the in-game UI without launching Guild Wars 2, see
[`tools/ui-screenshot`](tools/ui-screenshot/README.md).

## Contact / Issues

If you encounter issues or have questions, please open an issue in this repository.  
When reporting a problem, include these if relevant:

- Steps to reproduce the issue.
- Relevant logs from `<game folder>/addons/UnhideNPCs/log.txt`.
