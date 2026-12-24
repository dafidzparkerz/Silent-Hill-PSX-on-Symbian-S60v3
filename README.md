# Silent Hill: native port for Symbian S60v3 and Nokia E6

Silent Hill (PlayStation, 1999) running **natively on Symbian S60 3rd Edition phones**. This is not an emulator: the game's code, from the [silent-hill-decomp](https://github.com/shdecompilations/silent-hill-decomp) decompilation, is compiled for the phone's ARM11 processor, and the PlayStation's graphics, geometry, sound, film, disc and memory card parts are replaced by code written for the phone.

There are two builds from the same source:

| Build | Phone | Screen |
|---|---|---|
| `SilentHill_S60v3.sisx` | Nokia E72 and other S60 3rd Edition phones | 320x240 |
| `SilentHill_E6_640x480.sisx` | Nokia E6 (Symbian^3) | 320x240 picture, enlarged to the full 640x480 screen by the graphics chip; touch launcher |

**No game data is included**, and no ready-made .sisx. You need your own disc image: US version 1.1 (SLUS-00707), 2352 byte sectors (`.bin` of a `.bin`/`.cue` pair).

## Features
- Software renderer in whole-number and ARM assembler code: no graphics chip or float unit needed on the E72
- Films, music, speech and sound effects
- The game's own saves, in a memory card file as PS1 emulators use it (`card1.mcr`)
- Save states: 3 slots with a small picture, place and date, from almost anywhere in the game
- Cheats: unlimited health, unlimited ammo, never out of breath, all weapons, all maps
- 3D resolution 320x240, 256x192, 192x144 or 160x120: only the 3D world gets smaller, text, inventory and maps stay sharp
- Launcher: 3D resolution, dithering, volume, FPS display, key settings, cheats

## State
Version 1.0. An earlier build of it runs on a Nokia E72: 27 to 30 fps in the streets, 17 to 21 fps in the dark alley at the beginning. The alley has been made faster since then.

3D resolution, save states, cheats and the E6 build have been tested on a PC build and an ARM11 emulator, not yet on a phone. The endings have not been tested.

## Install
1. Make the folder `Data\silenthill` on the memory card (`E:\Data\silenthill`) and copy the `.bin` of your own disc into it. Any file name will do
2. Install the .sisx that fits the phone
3. Open "Silent Hill" and choose PLAY GAME. Start skips the opening film

If something goes wrong, `log.txt` and `crash.txt` in `Data\silenthill` tell where.

## Keys (all can be changed in the launcher)
| Key | Action |
|---|---|
| D-pad | walk, turn, menus |
| S or OK | action, accept, attack (X) |
| A, D or 0 (hold) | run (Square) |
| R (hold) | ready the weapon (R2), then S attacks |
| E | flashlight (Circle) |
| Q | map (Triangle) |
| W | look ahead (L2) |
| Z / X | step left / right (L1 / R1) |
| Right soft key or T | inventory (Select) |
| Left soft key, P or Enter | pause, skip a film (Start) |
| Space or # | save / load state |
| Call or H | FPS display |
| Volume keys | volume |
| Backspace | leave the game |

On the E6: P or Enter is pause, T or Space the inventory, F or # save / load state.

## Save states and cheats
- States lie in `Data\silenthill\states`, about 2 MB each. They hold everything except the memory card, and only fit the program that made them: after installing another build a slot says OTHER VERSION. For long-term saves use the game's own
- Cheats are chosen before PLAY GAME. Unlimited health is off in the first dark alley, where Harry has to lose for the story to go on. "All weapons" starts once Harry has the handgun from the cafe
- Weapons and maps from the cheats stay in the game's own saves

## Build
The build needs two copies of the decompilation next to this folder: `../decomp`, which stays untouched, and `../ref`, in which its own build has been run with your disc. `tools/patches.py` holds every change to the game's code; the changed copy goes to `build/gsrc`. Made with silent-hill-decomp at commit ae9ba34.

1. `git clone --recursive https://github.com/shdecompilations/silent-hill-decomp ../decomp`
2. `cp -r ../decomp ../ref`, put the disc image at `../ref/rom/image/SLUS-00707.bin` and run `make setup` and `make` in `../ref` (the tools it needs are described there)
3. `python3 tools/art.py` draws the launcher's background, `python3 tools/icon.py` makes the icon from the title screen of your disc
4. Put `SIGNKEY=<path of your .cer/.key without extension>` in `local.env`
5. `./build_symbian.sh` makes `dist/SilentHill_S60v3.sisx`, `./build_symbian.sh e6` makes `dist/SilentHill_E6_640x480.sisx`

Do not share the .sisx, the icon or anything in `build/`: they are made from the game.

Tools: GnuPoc with GCCE and the S60 3.2 SDK (`~/symbian/env.sh` sets the paths), clang of the Android NDK, Python 3 with Pillow, and the Unicorn library for the emulator in `pc/run.c`. The paths of the NDK and Unicorn are in `tools/build.py`, `tools/lib.sh`, `tools/link.sh`, `pc/mk.sh` and `pc/arm.sh`.

## How it fits together
| Path | Contents |
|---|---|
| `tools/build.py`, `tools/patches.py` | compiles the engine, the screens and the 43 maps, and every change to them |
| `tools/objc.py`, `tools/asmc.py` | turn the calculating parts of the console's libraries into C |
| `tools/layout.py`, `tools/ovl.py` | the place of each variable: the game relies on neighbours |
| `src/hle.c` | interrupts, clock, pads, events, disc drive, memory card, change of map |
| `src/gpu.c` | graphics: display lists, triangles, fog, low-resolution 3D |
| `src/gte.c` | geometry unit |
| `src/spu.c` | sound: voices, reverb, streamed music and speech |
| `src/mdec.c` | films |
| `src/show.c` | picture to the screen |
| `src/state.c`, `src/popup.c` | save states and their window |
| `symbian/src/main.cpp` | launcher, screen, sound output, keys, log |
| `symbian/src/e6gl.h` | Nokia E6: the graphics chip enlarges the picture |
| `pc/` | test program for Linux, random keys, save state checks, ARM11 emulator with a time estimate |

A file `prof.on` in `Data\silenthill` switches a profiler on: it writes `prof.bin`, and `tools/prof.py prof.bin <map file>` shows where the time went.

## License
GPL-3.0, as silent-hill-decomp (`LICENSE`). Parts from other projects: `THIRD_PARTY_NOTICES.md`.

This port was written with the help of AI. It is not connected with or endorsed by the silent-hill-decomp project; please do not report problems of this port there.

Silent Hill belongs to Konami. This is an unofficial fan project without any game files, not connected with Konami.
