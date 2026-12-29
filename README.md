# Tom Clancy's Splinter Cell: Pandora Tomorrow - XBE Recomp

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

An unofficial native Windows port of the original Xbox version of Splinter Cell: Pandora Tomorrow (USA, Europe), made by static recompilation: the game's x86 code is translated to C++ and built for 64-bit Windows, and the Xbox's system, Direct3D and DirectSound calls are answered by a native runtime.

This port was created using the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

The disc holds three programs, and so does the port. Start `SplinterCellPT.exe`; it starts the others by itself.

| On the disc | Here | |
|---|---|---|
| `default.xbe` | `SplinterCellPT.exe` | Title, main menu |
| `Offline.xbe` | `SplinterCellPT_Campaign.exe` | Single player |
| `Online.xbe` | `SplinterCellPT_Versus.exe` | Versus, spies against mercenaries |

## Playing

1. Download the Windows zip from [Releases](https://github.com/jeremybris/SplinterCellPT-Recompiled/releases) and extract it into a folder you can write to. It needs 64-bit Windows 10 or later, a graphics card with Direct3D 12, Direct3D 11 or Vulkan 1.3, and about 5 GB of free space with your disc image.
2. Put your disc image (`.iso`), or the game's extracted files, in the `assets` folder beside the exe.
3. Run `SplinterCellPT.exe`. The first start translates the game's code from your copy, which can take 10 minutes or more and happens once per version. The compiler is included.

- **F10** opens Recomp Settings anywhere.
- Recomp Settings is in the game's own menus too: in the campaign, pause, then **Options**, **Video**, **Recomp Settings**; in Versus, **Y** on the **Options** page. The controller works it: d-pad to choose and change, X to apply a new display, B to go back.
- **Quit Game** is at the bottom of the menus: **B** on the main menu, **Y** on the Single Player menu, the pause menu, the Multiplayer menu and the menu within a match. Press it twice; unsaved progress is lost.
- Saves are in `hdd`, settings in `settings.toml` and logs in `logs`, all beside the exe. With [RecompLauncher](https://recomplauncher.com) they are in `recompdata`; it reads `recomplauncher.json` to ask for your copy, prepare the game and show the settings.

### Settings

- **Display**: monitor, windowed or borderless or fullscreen, resolution, render resolution, V-Sync, HDR, colour blind modes.
- **Widescreen**: Automatic, On or Off. The original is 4:3 only. In play the view shows more to the sides, with the HUD in proportion. Menus and films stay 4:3.
- **Renderer**: DirectX 12, DirectX 11 or Vulkan.
- **Mouse** sensitivity and inversion.
- **Skip intro videos**, on by default: leaves out the Ubisoft logo and the intro film of the title screen, both after START and when it is left alone, and the film before Versus. The story's films still play, and **Introduction** in the campaign menu shows the intro.

### Keyboard and mouse

The mouse turns the view directly, without the stick's ramp or speed limit.

| In play | Xbox | | In menus | Xbox |
|---|---|---|---|---|
| W A S D | Left stick | | Arrows, W A S D | Move |
| Mouse, I J K L | Look | | Enter, Space | A |
| Left / right button | Right / left trigger | | Esc, Backspace | B |
| E | A | | Q / R | X / Y |
| C, left Ctrl | B | | P | START |
| F | X | | Tab | BACK |
| Space | Y | | | |
| Q / H | White / black | | | |
| X | Left stick click | | | |
| V, middle button | Right stick click | | | |
| 1, N | Night vision (D-pad left) | | | |
| 2, T | Thermal vision (D-pad right) | | | |
| Esc, P / Tab | START / BACK | | | |

As on the console, a level ignores the D-pad and START until you move or press a face button once: that is how the game picks its controller.

## Status

Checked with scripted input, mostly on DirectX 12:

- Title, films and main menu; a new profile into the first mission; the front end into Versus.
- All 19 campaign maps load and draw. Only the embassy was played, for a short while: walking, both goggles, aiming, firing.
- Saving at a checkpoint and loading that save again; profiles survive a restart.
- Versus: menus, both tutorials start, the in-game menu, quitting back to the menus. A profile made in the campaign works in Versus.
- Mouse look, widescreen with its return to 4:3 in menus, and Recomp Settings.
- DirectX 11 and Vulkan draw the embassy, with both goggles.
- Sound plays. Nobody has listened to it: only its level was measured.

Not checked yet: a playthrough, finishing a map and moving to the next, a real controller, a real keyboard and mouse, matches over system link, long sessions, other releases of the game. Xbox Live does not work. There is no Linux build.

## Building

1. Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows**.
2. Put `default.xbe`, `Offline.xbe` and `Online.xbe` from your disc in `assets`.
3. Run `tools\build.bat`. The programs are written to `out\build\release`. The disc image goes in `out\build\release\assets`.
4. `release.bat v0.1.0` packs a zip, with 7-Zip. It holds no game code: the first start makes that from the player's own copy.

The functions and hooks of each program are in `config/`; `src/campaign`, `src/versus` and `src/common` hold the port's own code. `shader_list.inc` lists how the game was seen to draw, as settings and hashes without any of its shaders, so that they are built from your own disc image while the game starts and not in the middle of play. The configs were completed by hand after the scan, so do not generate them again.

## Testing tools

- `tools/test.sh <name> <seconds,...> [level] [input script]` runs a separate copy and saves frames to `analysis/`. The notes at its top list the options.
- `tools/shader_list.sh` records the kinds of draw the game makes, for the lists in `src/*/shader_list.inc`. The notes at its top list the options.
- `SCPT_LEVEL=1_1_1_EMBASSY` in the environment starts the campaign in that map.
- `tools/uobj.py` lists Unreal objects by name in a Versus capture.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis), [toml++](https://github.com/marzer/tomlplusplus), [Dear ImGui](https://github.com/ocornut/imgui) and [SDL](https://github.com/libsdl-org/SDL).

The port's own code is under the MIT licence, [LICENSE](LICENSE). The SDK in `sdk/` has its own MIT licence, [sdk/LICENSE](sdk/LICENSE). The game belongs to its owners.
