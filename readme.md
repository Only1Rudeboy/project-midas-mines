# Mines - new Remote, Timed and Proximity Mines for GoldenEye 007

A GoldenEye 007 mod by **Rudeboy** - repository [project-midas-mines](https://github.com/Only1Rudeboy/project-midas-mines), branch `main`.

*Built on [Project Midas](https://github.com/murkantor/Project-Midas), the GoldenEye 007 PC port.*

The **original GoldenEye 007** (PC port, base Project Midas 1.0.2b) plus **only** the new mines:

| Mine | What is new |
|------|-------------|
| Remote Mine | new model and textures, six LEDs chase round it (0.19 s a step), a real recorded beep on every step |
| Timed Mine | new model and textures, a 30-segment countdown ring over its original fuse, the beep as its countdown tick (faster and faster, higher over the last 2 s) |
| Proximity Mine | new model and textures, amber sensor lights while arming, a red sweep and a sonar ping once armed |

Gameplay stays original: same fuses, damage, blast, trigger radius, pickups and loadouts. Nothing else in the game
is changed; with the mod switched off (`mod_mines=0`) the game is the stock 1.0.2b one.

- **Players, manual install:** [INSTALL.md](mods/mines/INSTALL.md) (step by step, no programming needed)
- **Let an AI agent do it:** [AI_INSTALL_PROMPT.md](mods/mines/AI_INSTALL_PROMPT.md) (copy-paste prompt for Grok Bot, Claude Code, Cursor, ...)
- **Modders:** see [For modders](#for-modders) below

## Requirements

- Your own **GoldenEye 007 (USA)** ROM (12,582,912 bytes, `.z64`/`.v64`/`.n64`). It is never included, and nobody may send or upload it.
- Windows 10/11 or Linux, a GPU with OpenGL 3.x.
- A Project Midas build from this repository (build it yourself or let an AI agent do it, see the guides above).
- The mine files from this repository: `port/assets/custom_props/Models/*` -> `Data/Models/`, `Data/Sounds/remote_mine_beep.wav` -> `Data/Sounds/`.

Mod by **Rudeboy**.

## Switches

`midas.ini` `[display]`: `mod_mines=1` (default) / `0` = original mines, also in the game under
watch > Options > Gameplay > Port Options > **New Mines**. `mines_hq=1` (default) detailed meshes, `0` low-poly.
Both take effect at the next level start.

## Licence of the mine assets

**The mine models and textures (Remote, Timed and Proximity Mine) were made for Project Midas by Rudeboy and are
free for anyone to use, modify and share in their own mods. No permission or credit is required.**
The beep `Data/Sounds/remote_mine_beep.wav` ships with them under the same terms. The code follows the licence of
this repository (see `LICENSE`).

## For modders

You can reuse the mines in your own Project Midas mod in two ways.

**Only the assets** (your build already loads OBJ models, e.g. another Midas branch): copy
`port/assets/custom_props/Models/` (12 `.obj` + 10 `.bmp`) and `Data/Sounds/remote_mine_beep.wav`. File names:

| ROM model | low-poly | high detail |
|-----------|----------|-------------|
| PchrremotemineZ / PchrtimedmineZ / PchrproximitymineZ (planted, pickup) | `chrremotemine.obj` `chrtimedmine.obj` `chrproximitymine.obj` | `*_hq.obj` |
| GremotemineZ / GtimedmineZ / GproximitymineZ (held) | `remotemine.obj` `timedmine.obj` `proximitymine.obj` | `*_hq.obj` |

The OBJs are in N64 model units, fitted to the stock bounding boxes; `usemtl secN_vcol tex=<bmp> wrap=...` names the
picture per display-list section (see the comment at the top of `port/src/port_models.c`).

**The code** (stock 1.0.2b based mod): take these files, they have no other dependencies:

| File | Job |
|------|-----|
| `port/src/mod_mines.c/.h` | the `mod_mines` / `mines_hq` switch and the list of the six mine models |
| `port/src/port_models.c` | OBJ replacement loader, limited to the models `portMinesObjFor()` names (extend that list to replace more models) |
| `port/src/port_modeltex.c` | BMP -> CI4/CI8 textures for the OBJs (texture numbers 0xD00..) |
| `port/src/port_mineprops.c/.h` | LED chase, countdown ring, proximity lights, the beep mixer |
| `port/src/port_timedmine.c/.h` | the 30-tick countdown maths (the fuse itself stays stock) |

and these hooks in stock files (each marked `Mines mod` in the source, all `#ifndef TARGET_N64`):

- `src/game/objecthandler_2.c` `load_object_fill_header`: `portModelHeaderPristine` before the root is placed,
  `portModelReplaceCompiled` after the pointer promote (ROM-served and compiled-in paths)
- `src/game/image.c` `texLoad`: `portModelTexServe` (the own pictures)
- `src/game/propobj.c`: `portMinePropsDraw` after `sub_GAME_7F04AC20` (props and stuck children),
  `portMinePropsHitDl` in `propobjFindHit` (shots hit the stock mesh under the new one),
  `portMinePropsTick` after `check_guard_detonate_proxmine`
- `port/src/audio_pc.c` `portAudioPump`: `portMinePropsMix` after the synth
- option plumbing as for any port option: `video.c`, `port_options.c`, `port_option_help.c`, `port_watchpages.c`, `front.c`

Self-check on a dev build (`-DMIDAS_DEV_HARNESS=ON`): `GE_STAGE=dam GE_DIFF=3 GE_MINEPROPS_CHECK=1
GE_MINEPROPS_TIMEDTIMER=900 GE_MINEPROPS_LOG=1 [GE_MINEPROPS_RESTART=1]` plants one mine of each kind in front of
Bond and logs models, LEDs, ring, beeps and explosions.

## Changes

See [CHANGELOG.md](mods/mines/CHANGELOG.md).
