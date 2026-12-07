# Mines - new Remote, Timed and Proximity Mines for GoldenEye 007

**A GoldenEye 007 mod by Rudeboy.**

<p align="center"><img src="mods/mines/images/mines_hero_remote_blast.gif" width="640" alt="A planted Remote Mine chases its LEDs, then goes off"></p>

Bond's three mines, rebuilt. New detailed models and textures, mines that **light up and beep**:
a Remote Mine with a running LED ring, a Timed Mine with a real countdown display, and a Proximity Mine
that shows you when it is arming and when it is live. Everything else stays original GoldenEye: same fuses,
same blast, same trigger radius.

- [Highlights](#highlights)
- [The three mines](#the-three-mines)
- [HQ vs LQ models](#hq-vs-lq-models)
- [What changes, what stays original](#what-changes-what-stays-original)
- [Install](#install)
- [Switches](#switches)

## Highlights

| | |
|---|---|
| 🔴 **Remote Mine** | six LEDs chase round it, one step every 0.19 s, with a recorded beep on every step |
| ⏱️ **Timed Mine** | a 30-segment countdown ring over the original fuse: green, then yellow, then red; the beep speeds up and climbs in pitch over the last 2 seconds |
| 📡 **Proximity Mine** | eight sensor windows blink amber while it arms, then a red sweep and a red dome flash with a sonar ping once it is live |
| 🧱 **New models** | detailed (high-poly) and low-poly versions of all six mine models (planted and held), switchable |
| 🎮 **Original gameplay** | fuses, damage, blast, trigger radius, pickups and loadouts are the stock ones |
| 🆓 **Free assets** | models, textures and the beep are free for anyone to use in their own mods |

## The three mines

### Remote Mine

<p align="center"><img src="mods/mines/images/mines_remote_led_chase.jpg" width="480" alt="Remote Mine on the ground, one of its six LEDs lit"></p>

Once thrown, the Remote Mine runs a light round its six LEDs - one LED at a time, a new one every **0.19 s** -
and plays a short recorded beep on every step, so you can hear where you left it. Mines in Bond's hand and
pickups lying in a level stay dark; the chase starts with the throw. Set it off with the detonator as always:

<p align="center"><img src="mods/mines/images/mines_remote_detonation.jpg" width="640" alt="The Remote Mine going off"></p>

### Timed Mine

The Timed Mine gets a **30-segment countdown ring**. All segments light up when it is planted; each countdown
tick over the original fuse turns one off, and the last one goes dark with the explosion. The colour tells you how
much time is left:

| Segments lit | Ring colour |
|---|---|
| 16 - 30 | green |
| 6 - 15 | yellow |
| 5 or fewer | red |

Every tick plays the same beep as the Remote Mine, faster and faster as the fuse runs down, and over the last
2 seconds the pitch climbs (1.0 -> 1.8).

### Proximity Mine

<table><tr>
<td align="center"><img src="mods/mines/images/mines_proximity_arming.jpg" width="420" alt="Proximity Mine arming, amber sensor lights"><br><b>Arming:</b> amber sensor lights</td>
<td align="center"><img src="mods/mines/images/mines_proximity_armed.jpg" width="420" alt="Proximity Mine armed, red dome flash"><br><b>Armed:</b> red sweep and dome flash</td>
</tr></table>

While the Proximity Mine arms, its **eight sensor windows blink amber**, twice a second. Once it is live, a
**red light sweeps round the windows** (0.1 s per window, with a fading trail) and the sensor dome **flashes red
every 1.2 s with a sonar ping**. Detection is the original one: anyone who walks within range sets it off.

<p align="center"><img src="mods/mines/images/mines_proximity_trigger.gif" width="640" alt="Proximity Mine arming, going live and being triggered"></p>

## HQ vs LQ models

Every mine comes in two model variants: a **detailed HQ model** (the default) and a **simple low-poly LQ model**
for weaker PCs. The lights, ring, sounds and gameplay are the same in both. In-game close-ups, same mine,
same camera, seen from an angle - look at the rounded edges, the feet and the grip grooves:

| Mine | HQ (`mines_hq=1`, default) | LQ (`mines_hq=0`) |
|---|---|---|
| **Remote Mine** | <img src="mods/mines/images/mines_remote_hq.jpg" width="420" alt="Remote Mine, HQ model"> | <img src="mods/mines/images/mines_remote_lq.jpg" width="420" alt="Remote Mine, LQ model"> |
| **Timed Mine** | <img src="mods/mines/images/mines_timed_hq.jpg" width="420" alt="Timed Mine, HQ model"> | <img src="mods/mines/images/mines_timed_lq.jpg" width="420" alt="Timed Mine, LQ model"> |
| **Proximity Mine** | <img src="mods/mines/images/mines_proximity_hq.jpg" width="420" alt="Proximity Mine, HQ model"> | <img src="mods/mines/images/mines_proximity_lq.jpg" width="420" alt="Proximity Mine, LQ model"> |
| Triangles (planted model) | Remote 9,364 / Timed 11,034 / Proximity 10,578 | Remote 1,269 / Timed 1,269 / Proximity 1,249 |

**Toggle:** `mines_hq` in `midas.ini` (section `[display]`): `1` = HQ (default), `0` = LQ. It is an ini setting only
(no menu entry) and takes effect at the next level start. The original N64 mines come back with `mod_mines=0`.

## What changes, what stays original

| | Original GoldenEye 007 | With Mines |
|---|---|---|
| Mine models | stock N64 models | new detailed models and textures (or low-poly, `mines_hq=0`) |
| Remote Mine | no lights, no sound while waiting | six-LED chase + beep |
| Timed Mine | no visible countdown | 30-segment ring (green/yellow/red) + beep countdown |
| Proximity Mine | no arming / armed indicator | amber while arming, red sweep + sonar ping when live |
| Fuses, damage, blast, trigger radius | stock | **unchanged** |
| Pickups and loadouts | stock | **unchanged** |

With the mod switched off (`mod_mines=0`) the game is the stock one.

## Install

- **Players, manual install:** [INSTALL.md](mods/mines/INSTALL.md) (step by step, no programming needed)
- **Let an AI agent do it:** [AI_INSTALL_PROMPT.md](mods/mines/AI_INSTALL_PROMPT.md) (copy-paste prompt for Grok Bot, Claude Code, Cursor, ...)
- **Modders:** see [For modders](#for-modders) below

Repository: [project-midas-mines](https://github.com/Only1Rudeboy/project-midas-mines), branch `main`.

### Requirements

- Your own **GoldenEye 007 (USA)** ROM (12,582,912 bytes, `.z64`/`.v64`/`.n64`). It is never included, and nobody may send or upload it.
- Windows 10/11 or Linux, a GPU with OpenGL 3.x.
- A Project Midas build from this repository (build it yourself or let an AI agent do it, see the guides above).
- The mine files from this repository: `port/assets/custom_props/Models/*` -> `Data/Models/`, `Data/Sounds/remote_mine_beep.wav` -> `Data/Sounds/`.

## Switches

`midas.ini` `[display]`: `mod_mines=1` (default) / `0` = original mines, also in the game under
watch > Options > Gameplay > Port Options > **New Mines**. `mines_hq=1` (default) detailed meshes, `0` low-poly
(ini only, see [HQ vs LQ models](#hq-vs-lq-models)).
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

---

*Built on [Project Midas](https://github.com/murkantor/Project-Midas), the GoldenEye 007 PC port.*
