# Project Midas Mines mod – Installation guide (players)

Project Midas is a PC port of GoldenEye 007 (N64), rebuilt from decompiled C code. This branch
(`main` of https://github.com/Only1Rudeboy/project-midas-mines) is the **original game** plus only the new mines: Remote, Timed and Proximity
Mine with their own models, textures, lights and beep. Everything else plays exactly like the N64 game,
and the mines keep their original gameplay (same fuses, damage and triggers).

**The game data is NOT included.** You need your own legally dumped GoldenEye 007 **USA** cartridge ROM.
Nobody can give it to you and you must never upload it anywhere.

---

## 1. What you need

| Item | Where it comes from |
|------|--------------------|
| Windows 10/11 (64-bit is fine; the game is a 32-bit program) or Linux | – |
| A GPU with OpenGL 3.x drivers | your normal graphics driver |
| Your own **GoldenEye 007 (USA)** ROM, e.g. `GoldenEye 007 (USA).z64` (12,582,912 bytes). `.z64`, `.v64` and `.n64` byte orders all work | dumped from your own cartridge |
| `ProjectMidas.exe` built from this branch, plus `SDL2.dll` | a Windows download from the maintainer (Rudeboy), if one is offered for this branch, or build it yourself (section 8), or let an AI agent do it (`AI_INSTALL_PROMPT.md`) |
| The mod files from this branch (models, textures, mine sound) | GitHub: open branch `main` of https://github.com/Only1Rudeboy/project-midas-mines, green **Code** button > **Download ZIP**, unzip it |

## 2. Folder layout

Make one game folder, for example `D:\Games\Project Midas`. When you are done it looks like this:

```
D:\Games\Project Midas\
  ProjectMidas.exe
  SDL2.dll
  gamecontrollerdb.txt          (from the build, optional but recommended for gamepads)
  gamecontrollerdefault.txt     (from the build, optional)
  midas_ini_help.txt            (from the build: explains every midas.ini option)
  midas.ini                     (created by the game on first start)
  Data\
    GoldenEye 007 (USA).z64     (YOUR ROM - any file name works, see below)
    Models\                     (copy of port\assets\custom_props\Models\* from the ZIP)
      chrremotemine.obj, chrremotemine_hq.obj, remotemine.obj, remotemine_hq.obj
      chrtimedmine.obj, chrtimedmine_hq.obj, timedmine.obj, timedmine_hq.obj
      chrproximitymine.obj, chrproximitymine_hq.obj, proximitymine.obj, proximitymine_hq.obj
      mine_*_lq.bmp, mine_*_hq.bmp      (button, led, metal, plastic, rubber)
    Sounds\
      remote_mine_beep.wav      (copy of Data\Sounds\remote_mine_beep.wav from the ZIP)
```

**Where the ROM goes:** put it in the `Data` folder. The game checks, in this order: a ROM file dragged onto
`ProjectMidas.exe`, `--rom-file <path>`, the `GE_ROM` environment variable, `rom=<path>` under `[data]` in `midas.ini`,
then every file in `Data\` (the first valid GoldenEye USA image wins), then `baserom.u.z64` next to the exe.
The game only reads the ROM, it never changes it.

## 3. Step by step (Windows)

1. Create the game folder (e.g. `D:\Games\Project Midas`). If you already have one, **copy it to a backup folder first**.
2. Copy `ProjectMidas.exe`, `SDL2.dll` and the `.txt` files of the build into it.
3. Create the folder `Data` inside it, and inside `Data` the folders `Models` and `Sounds`.
4. Copy your ROM into `Data`.
5. From the unzipped branch download copy everything in `port\assets\custom_props\Models\` into `Data\Models\`.
6. From the unzipped branch download copy `Data\Sounds\remote_mine_beep.wav` into `Data\Sounds\`.
7. Double-click `ProjectMidas.exe`. On the first start it writes `midas.ini` next to the exe.

## 4. Options (midas.ini)

Open `midas.ini` with Notepad. Mine keys in `[display]` (the first one is also in the game:
watch > Options > Gameplay > Port Options > **New Mines**):

```
mod_mines=1   ; 1 = the new mines (default), 0 = the original N64 mines. Takes effect at the next level start.
mines_hq=1    ; 1 = high detail (*_hq) mine models (default), 0 = low detail.
```

All other keys are explained in `midas_ini_help.txt`.

## 5. Check that it works

1. The game starts to the GoldenEye title / menu. (If it says no ROM was found, see section 7.)
2. In a mission where Bond has mines (from the level's own loadout or pickups, or with the All Guns cheat),
   throw one:
   - **Remote Mine**: new model, six LEDs chase around it, a short recorded beep about five times per second.
   - **Timed Mine**: countdown ring on top (30 segments over its original fuse); beeps get faster, the last 2 seconds higher.
   - **Proximity Mine**: textured model, amber lights while arming, one chirp when armed, then a soft ping.
3. Log lines (window console / `Data\Logs`): `ge: romdata: ROM = ...` (ROM found),
   `ge: mineprops: Data/Sounds/remote_mine_beep.wav loaded: ...` (mine sound found).

## 6. Uninstall

- Whole game: delete the game folder (keep your ROM!). Restore your backup if you had an older version.
- Only the mines: set `mod_mines=0` (or switch **New Mines** off in the game), or delete the mine files in
  `Data\Models` (original N64 mines again) and `Data\Sounds\remote_mine_beep.wav` (built-in synth tick again).

## 7. Troubleshooting

| Problem | Fix |
|---------|-----|
| "NO ROM" / the game closes at once | The ROM is not in `Data\`, is not the **USA** version, or is damaged. Check the size (12,582,912 bytes). You can also set `rom=D:\path\to\your.z64` under `[data]` in `midas.ini`. |
| `SDL2.dll was not found` | Copy `SDL2.dll` from the build next to `ProjectMidas.exe`. |
| Mines look like the original N64 ones | `.obj` files not in `Data\Models` (no extra sub-folder!), `mod_mines=0`, or an exe that is not from this branch. A change only shows at the next level start. |
| Mines are white / untextured | The `mine_*.bmp` files are missing in `Data\Models`. |
| Remote mine has a plain electronic tick | `Data\Sounds\remote_mine_beep.wav` is missing; the built-in fallback tick plays (by design). |
| No sound at all | Check the SFX volume in the game options and your Windows output device. |
| Black screen / crash at start | Update your graphics driver. Send `Data\Logs` to the maintainer. |

## 8. Build from source (short, for developers)

The Windows exe is cross-compiled with MinGW (i686) on Linux; the Linux build is 32-bit (i686). The repo's
`Dockerfile` (Ubuntu 24.04) installs exactly the needed packages and SDL2 2.30.11 (Linux i686 + MinGW package).

```bash
git clone https://github.com/Only1Rudeboy/project-midas-mines.git
cd project-midas-mines
docker build -t midas-dev .          # or install the packages listed in the Dockerfile yourself
docker run --rm -it -v "$PWD":/home/dev/project midas-dev
# inside the container:
cp /path/to/your/rom.z64 baserom.u.z64      # NEVER commit it (it is git-ignored)
make extract_u convert_props convert_chrs convert_guns   # extracts the game assets from YOUR ROM
# Windows exe:
cmake -S . -B build/win -DCMAKE_TOOLCHAIN_FILE=<mingw-i686 toolchain file> -DGE_VIDEO=ON \
      -DSDL2_MINGW_ROOT=/home/dev/sdl2-mingw/SDL2-2.30.11/i686-w64-mingw32
cmake --build build/win -j
# Linux:
cmake -S . -B build/linux -DGE_VIDEO=ON -DSDL2_LINUX_ROOT=/home/dev/sdl2-linux-i686
cmake --build build/linux -j
```

The MinGW toolchain file only sets `CMAKE_SYSTEM_NAME Windows`, `CMAKE_SYSTEM_PROCESSOR x86` and the
`i686-w64-mingw32-gcc/g++/windres/ar/ranlib` compilers. The output folder (`build/win`) then holds `ProjectMidas.exe`,
`SDL2.dll` and the `.txt` files; add `Data\` as in section 2. The build does not copy the models or the mine sound.
Optional: `-DMIDAS_DEV_HARNESS=ON` compiles in the mine self-check (`GE_MINEPROPS_CHECK=1`, box tests only).
Never commit ROM data, `.z64` files, `.exe` files or build folders.
