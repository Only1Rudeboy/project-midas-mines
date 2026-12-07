# Copy-paste prompt for an AI coding agent

Paste everything inside the box below into an AI coding agent that can run commands on your computer
(for example Grok Bot, Claude Code, Cursor). It will build and set up Project Midas with the Mines mod for you.
You only have to tell it where your own GoldenEye 007 (USA) ROM is.

```text
You are setting up the GoldenEye 007 PC port "Project Midas" for me. Follow these rules strictly:

SAFETY RULES
- NEVER download, search for, or ask me to download a ROM. Ask me for the path to MY OWN legally dumped
  GoldenEye 007 (USA) ROM file (.z64/.v64/.n64, 12,582,912 bytes) and use only that file.
- Never modify the ROM file. Only copy it. Never commit or upload it; never commit build folders, .exe or .z64 files.
- Before you overwrite an existing installation folder, make a full backup copy of it (folder name + date) and tell me where it is.
- Do not delete anything outside the folders you created, and ask me before deleting anything.
- Show me each step before running commands that install system packages.

GOAL
Build Project Midas with the Mines mod (original game + new Remote/Timed/Proximity mines) from GitHub branch main of https://github.com/Only1Rudeboy/project-midas-mines.git
and install it into a game folder I choose (default on Windows: D:\Games\Project Midas; on Linux: ~/Games/ProjectMidas).

STEPS
1. Ask me: (a) my operating system if you cannot detect it, (b) the full path to my ROM, (c) the install folder.
   Check that the ROM exists and is 12,582,912 bytes; its first 4 bytes are 80 37 12 40 (.z64), 37 80 40 12 (.v64) or 40 12 37 80 (.n64).
2. Clone: git clone https://github.com/Only1Rudeboy/project-midas-mines.git   (then: cd project-midas-mines)
3. Build environment: use the repository's Dockerfile (Ubuntu 24.04, gcc multilib, mingw-w64 i686, SDL2 2.30.11).
   - Windows: use Docker Desktop (or WSL2 Ubuntu and install the packages from the Dockerfile there). The Windows exe is
     cross-compiled with MinGW i686; there is no native MSVC build.
   - Linux: Docker, or install the Dockerfile's packages (i386 multilib) and build SDL2 2.30.11 for i686 as it does.
4. Inside the build environment, in the repo root:
   - copy my ROM to baserom.u.z64 in the repo root (it is git-ignored; never git add it)
   - make extract_u convert_props convert_chrs convert_guns     (extracts the assets from my ROM)
   - Windows target: write a CMake toolchain file with CMAKE_SYSTEM_NAME Windows, CMAKE_SYSTEM_PROCESSOR x86 and the
     i686-w64-mingw32-gcc / -g++ / -windres / -ar / -ranlib tools, then
     cmake -S . -B build/win -DCMAKE_TOOLCHAIN_FILE=<that file> -DGE_VIDEO=ON -DSDL2_MINGW_ROOT=<sdl2-mingw>/SDL2-2.30.11/i686-w64-mingw32
     cmake --build build/win -j
   - Linux target: cmake -S . -B build/linux -DGE_VIDEO=ON -DSDL2_LINUX_ROOT=<sdl2 i686 prefix> ; cmake --build build/linux -j
   - Leave MIDAS_DEV_HARNESS off (default).
   - The mod is on by default (midas.ini [display] mod_mines=1); do not change other midas.ini keys.
   - If the build fails, show me the first error and try at most two fixes, then stop and report.
5. Install (back up the install folder first if it exists):
   - copy from the build folder: ProjectMidas.exe (Linux: ProjectMidas), SDL2.dll (Windows), gamecontrollerdb.txt,
     gamecontrollerdefault.txt, midas_ini_help.txt
   - create Data/, Data/Models/, Data/Sounds/
   - copy my ROM into Data/ (a copy, unchanged)
   - copy port/assets/custom_props/Models/* into Data/Models/
   - copy Data/Sounds/remote_mine_beep.wav from the repo into Data/Sounds/
6. Launch the game from the install folder (Windows: ProjectMidas.exe; Linux: ./ProjectMidas) only after asking me.
   Check the console/log for "ge: romdata: ROM = ..." and "ge: mineprops: Data/Sounds/remote_mine_beep.wav loaded".
7. Report: install path, backup path, the exact files copied, and anything that failed.

Details for checking your work are in mods/mines/INSTALL.md of the same branch.
```

Notes
- Windows is the primary target; Linux builds are 32-bit (i686) and need the i386 libraries from the Dockerfile.
- The agent must never fetch a ROM from the internet. If it offers to, stop it.
