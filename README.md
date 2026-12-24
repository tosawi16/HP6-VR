# HP6VR for Harry Potter and the Half-Blood Prince

Play *Harry Potter and the Half-Blood Prince* (2009, PC) in first person with SteamVR, tracked hands and a wand that casts with the movement of your right arm.

**[Download the latest release](https://github.com/tosawi16/HP6-VR/releases/latest)** · [Installation](#installation) · [Controls](#controls) · [Credits](#credits)

[![Watch the HP6VR gameplay video](https://img.youtube.com/vi/ABaqSkJXLPE/maxresdefault.jpg)](https://www.youtube.com/watch?v=ABaqSkJXLPE)

[Watch the gameplay video on YouTube](https://www.youtube.com/watch?v=ABaqSkJXLPE)

![Lifting a cauldron with Wingardium Leviosa, and heating a potion](hp6vr_pictures.jpg)

## Features

- **First person, true stereo.** Hogwarts is drawn once for each eye and follows your head. Only broom flights and potions keep the game's third-person view.
- **Spells with your arm.** Hold the trigger and draw the spell the game asks for. *Wingardium Leviosa* lifts what the wand points at; reach out or pull back to steer it, swing and let go to throw it.
- **Potions with your hands.** Point at a bottle, hold it, turn your wrist to pour, shake it, stir in circles, fan the fire and wave the smoke away. If you would rather not brew, hold **A** to skip.
- **Menus and videos on a screen in front of you**, with a pointer for the menus. Right **A** skips videos, talks and scenes.
- **VR Options inside the game's own menu**, with a picture of the controls. The game's tutorials show VR controllers instead of the mouse.

## Installation

You need:

- *Harry Potter and the Half-Blood Prince* for PC, installed, in the version named under [Supported game version](#supported-game-version)
- SteamVR and a VR headset with two tracked controllers
- Windows 10 or 11 and a graphics card with a current Vulkan driver

Steps:

1. Download **HP6VR-v0.15.zip** from the [latest release](https://github.com/tosawi16/HP6-VR/releases/latest).
2. Extract it into the game's main folder, the one that contains the `pc` folder. If Windows asks, let it merge the `pc` folders. No game file is replaced.
3. Start SteamVR with the headset connected, then start the game as usual.

The mod's files must end up next to `hp6.exe`:

```text
<your game folder>\pc\hp6.exe
<your game folder>\pc\d3d9.dll
<your game folder>\pc\dxvk_d3d9.dll
<your game folder>\pc\openvr_api.dll
```

There is no installer and no launcher. If SteamVR isn't running, the game may start it; without a headset, the game runs on your monitor as before.

**To uninstall**, delete these from `pc`: `d3d9.dll`, `dxvk_d3d9.dll`, `openvr_api.dll` and everything that begins with `HP6VR`, `hp6vr` or `LICENSE`. To play without VR once, rename `d3d9.dll`.

### Supported game version

HP6VR changes the running game at fixed places, so it only works with the one `hp6.exe` it was made for:

| | |
|---|---|
| Size | 5,054,644 bytes |
| SHA-256 | `41CBB7AD4B08F6EDEB5C2A06AEA037D1C0634E9B71DF093CC9A26B2287916E10` |

To check yours, open PowerShell in the `pc` folder and run `Get-FileHash hp6.exe`.

With any other `hp6.exe`, HP6VR says so, stays off, and the game runs without VR. If that happens, please [open an issue](https://github.com/tosawi16/HP6-VR/issues) with the line `unknown game exe` from `pc\HP6VR.log` and where your copy of the game comes from. Please don't upload the exe itself.

## VR Options

Open **Options > VR Options** in the main menu or the pause menu:

| Option | Values | Default |
|---|---|---|
| Turning | Snap 15, 30 or 45 degrees, smooth 60, 100 or 150 degrees a second | Smooth 60 |
| Walk speed | 40 to 100% of the speed Harry runs at | 70% |
| Motion vignette | Off, low, medium, high | Medium |
| Height | 120 to 200 cm | 170 cm, eyes level with Harry's |
| Play mode | Seated or standing | Seated |
| Controls | Shows the controls as a picture | |

The settings are kept in `pc\HP6VR.ini`.

## Controls

Names follow Meta Touch controllers.

| Input | Action |
|---|---|
| Left stick | Walk; press to run |
| Right stick | Turn; press to centre the view |
| Right trigger | Click in menus; hold and move your arm to cast |
| Left trigger | Interact; shield in duels |
| Right A | Confirm; skip videos, talks and scenes; hold for a second to skip a potion |
| Right B | Pause menu, back |
| Left X | Next target or page |
| Left grip | Previous target or page |
| Left Y | Call Nearly Headless Nick |

**Wingardium Leviosa:** look at an object about three metres away, hold the right trigger and swing your arm left and right. It floats for as long as you hold the trigger. Reach out or pull back to move it, or use the left stick. To throw it, swing your arm and let go of the trigger while it moves; it flies straight away from you. That works once it has floated for 2 seconds. Let go earlier, or with a still hand, and it comes down.

**Potions:** point at a bottle and hold the right trigger or grip. The left stick sends it away or brings it nearer, your wrist pours. With nothing in your hand, hold the trigger and move your hand: circles stir, up and down fans the fire. Wave to clear smoke, no button needed. A skipped potion counts as brewed.

**Duels:** click the right trigger to cast, or hold it with a still hand and let go for a stronger spell. For *Expelliarmus* hold it and draw a circle in the air. Tap the left trigger to shield. Squeeze the left or right grip to leap to that side. When a spell has caught you, hold the right trigger and swing your arm left and right.

**Broom:** point the right controller where you want to fly.

You can change the bindings in SteamVR under **Controllers**. HP6VR brings bindings for Touch; for other controllers SteamVR offers its own conversion, which hasn't been tried with this mod.

## Compatibility and troubleshooting

- HP6VR is an experimental, unofficial mod. It has been tried with a Quest 2 over Steam Link and an NVIDIA RTX 3060 Laptop graphics card. Other headsets and graphics cards may work.
- Not everything has been played through in VR yet. Quidditch matches, the duels of the story and some later spells are untested.
- **The game doesn't run smoothly:** lower the resolution in SteamVR. The mod's picture grows with that setting, from 2560x1440 to 3200x1800 for each eye.
- **No texts in the game at all:** the language chosen at the start isn't installed. Start again and choose the one you installed.
- **Settings aren't kept and there is no log:** the game folder can't be written to. Move the game out of a protected folder, or give your user account write access to `pc`.
- **No VR:** look at `pc\HP6VR.log`. It says whether the game version, the headset and DXVK were found. Add it to your issue, together with `pc\HP6VR-crash.txt` if there is one.
- The game keeps using its normal save folder, so your saves work with and without the mod.

## Building from source

You need Visual Studio 2022 Community with the C++ desktop workload. The scripts call it at its default location.

```text
src\build.cmd      builds a test version into build\ and runs its tests
src\release.cmd    builds the release into release\HP6VR-v0.15.zip
```

`build.cmd` also copies the test version into `..\pc` if a copy of the game lies next to the repository. The test version keeps its saves apart from the normal ones and doesn't react to the real mouse and keyboard, so use `release.cmd` for a version to play. `src\pictures.py` draws the controller pictures.

This repository contains no files of the game.

## Credits

- **[HP2VR](https://github.com/tosawi16/HP2-VR)**, the VR mod for *Chamber of Secrets*: the model for the controls, the options, the 2D screen and the vignette.
- **[OBVR](https://github.com/Naragorn/OBVR)**, a VR mod for *Oblivion* by Naragorn: its documents show how DXVK and SteamVR work together in a 32-bit Direct3D 9 game. No code was taken from it.
- **[DXVK](https://github.com/doitsujin/dxvk)** 3.2.1 by Philip Rebohle, Joshua Ashton and contributors: draws the game through Vulkan. Included unchanged as `dxvk_d3d9.dll`, [zlib license](dxvk/LICENSE-DXVK.txt).
- **[OpenVR](https://github.com/ValveSoftware/openvr)** by Valve: connects the mod to SteamVR. [BSD 3-Clause license](openvr/LICENSE-OpenVR.txt).

This fan project is unaffiliated with Warner Bros., EA or the developers of the game. Harry Potter is a trademark of Warner Bros. Entertainment.
