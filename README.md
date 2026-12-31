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
- The last checkpoint of each profile is kept, also when the game is closed and also when **Save Checkpoint?** is answered with NO. Choosing the profile in the campaign menu goes on from there at once, without the **Load Game** page, and a new checkpoint takes the old one's place. To play another mission, pause, then **Load Game**, **Levels**. The three saves of the game work as before
- Saves are in `hdd`, settings in `settings.toml` and logs in `logs`, all beside the exe. With [RecompLauncher](https://recomplauncher.com) they are in `recompdata`; it reads `recomplauncher.json` to ask for your copy, prepare the game and show the settings.

### Settings

- **Display**: monitor, windowed or borderless or fullscreen, resolution, render resolution, V-Sync, HDR, colour blind modes.
- **Widescreen**: Automatic, On or Off. The original is 4:3 only. In play the view shows more to the sides, and the HUD keeps its proportions and moves out to the corners. Menus and films stay 4:3.
- **Max frame rate**: 60 by default. The game's physics and A.I. run on the frame rate, so going higher may break them; Recomp Settings says so when you do.
- **Renderer**: DirectX 12, DirectX 11 or Vulkan.
- **Field of view**, 45 to 140 degrees; 75 is the original. Aiming and scopes keep their own zoom.
- **Shadow resolution**: Automatic follows the render resolution, Console is the original, 2x to 8x is sharper.
- **Shadow distance**, campaign only: how far from the player lights still cast shadows.
- **Shadow filter**: Soft smooths the shadows' edges.
- **Ambient occlusion**: SSAO or GTAO darkens corners and where things meet. Off is the original.
- **Shader model**: 1.1 is the original. 3.0 is an effect this port adds: the light is worked out in high dynamic range and then fitted to the screen. It does not need the PC version.
- **Texture replacement** and **texture dumping**: dumped textures go to `textures`, and `.dds` or `.png` images in `textures/replacement` are used in place of the game's own.
- **Keyboard** is a page of its own, LB / RB or a click changes to it: two keys for each action, mouse sensitivity, also apart for aiming, and inversion.
- **Skip intro videos**, on by default: leaves out the Ubisoft logo and the intro film of the title screen, both after START and when it is left alone, and the film before Versus. The story's films still play, and **Introduction** in the campaign menu shows the intro.
- **Persistent checkpoints**, on by default: choosing a profile goes on from its last checkpoint, also after the game was closed. Off, a profile starts as on the Xbox: in the opening scene, in the first mission or with the **Load Game** page. Checkpoints are kept either way

### Keyboard and mouse

Both are always on, beside any controller, and every key can be changed in Recomp Settings, **Keyboard**. The mouse turns the view directly, without the stick's ramp or speed limit. While the keyboard or mouse was used last, the campaign's prompts name keys instead of buttons.

| Campaign | | Versus | |
|---|---|---|---|
| W A S D | Move | W A S D | Move |
| Mouse wheel | Walking speed, zoom | Mouse wheel | Walking speed, zoom |
| Space, Enter | Interact | Left Shift | Interact |
| Left Shift | Jump | Space | Jump |
| C | Crouch | C | Crouch, roll |
| Q | Back to wall | Q (hold) | Choose gadget |
| Left / right button | Fire / alternate fire | Left / right button | Fire / alternate fire |
| E, middle button | Use, equip | E | Use, equip |
| R / 4 | Reload / fire mode | R / 4 | Reload / fire mode |
| 1 | Snipe, zoom | Middle button | Binoculars |
| 2 / 3 | Night / thermal vision | 2 / 3 | Headset left / right |
| Up / Down | D-pad up / down | Up / Down | Laser / torch |
| V | Whistle | V | Listen, next player |
| Ctrl | Quick inventory | H | Enhanced reality |
| F1 | OPSAT | F1 | Show controls |
| F5 / F8 | Quick save / quick load | | |
| Esc | Pause | Esc | Pause |

In menus the mouse points and clicks. The arrows or W A S D move, Enter or Space is A, Esc or Backspace is B, Q is X, R is Y, P is START and Tab is BACK.

Windows asks about Sticky Keys when Shift is pressed five times in a row. Turn that shortcut off in Windows' accessibility settings, or give Jump another key.

As on the console, a level ignores the D-pad and START until you move or press a face button once: that is how the game picks its controller.

## Status

Checked with scripted input, mostly on DirectX 12:

- Title, films and main menu; a new profile into the first mission; the front end into Versus.
- All 19 campaign maps load and draw. Only the embassy was played, for a short while: walking, both goggles, aiming, firing.
- Saving at a checkpoint and loading that save again; profiles survive a restart.
- Starting at the last checkpoint after a restart, and going back to it after dying.
- Versus: menus, both tutorials start, the in-game menu, quitting back to the menus. A profile made in the campaign works in Versus.
- Mouse look, widescreen with its return to 4:3 in menus, and Recomp Settings.
- Keyboard and mouse: walking, looking, firing, quick save and load, the menus of all three programs, changing a key.
- Field of view, shadows, ambient occlusion and shader model 3.0, in campaign maps and a Versus tutorial, also on DirectX 11 and Vulkan.
- The HUD in the corners in widescreen: two campaign maps and both Versus tutorials. Not seen yet: the timers, the radar, the interaction list and the turret's panel.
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
- `SCPT_COMMAND=300:SAVEGAME FILENAME=TEMP` runs that console command of the game after 300 ticks of play.
- `tools/uobj.py` lists Unreal objects by name in a Versus capture.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on.
- [SCDA-XBERecomp](https://github.com/TGP482/SCDA-XBERecomp) by TGP482 and Joshhhuaaa, for the keyboard and mouse controls, the field of view, the shadow settings, ambient occlusion and shader model 3.0, adapted from it.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis), [toml++](https://github.com/marzer/tomlplusplus), [Dear ImGui](https://github.com/ocornut/imgui) and [SDL](https://github.com/libsdl-org/SDL).

The port's own code is under the MIT licence, [LICENSE](LICENSE). The SDK in `sdk/` has its own MIT licence, [sdk/LICENSE](sdk/LICENSE). The game belongs to its owners.
