# Plasma Terminal Demo — ascii-kicker-2026

![screenshot](screenshot.png)

```
       _    ____   ____ ___ ___ 
      / \  / ___| / ___|_ _|_ _|
     / _ \ \___ \| |    | | | | 
    / ___ \ ___) | |___ | | | | 
   /_/   \_\____/ \____|___|___|

   _  _____ ____ _  _______ ____  
  | |/ /_ _/ ___| |/ / ____|  _ \ 
  | ' / | | |   | ' /|  _| | |_) |
  | . \ | | |___| . \| |___|  _ < 
  |_|\_\___\____|_|\_\_____|_| \_\
  
  

     ____       _  _   _  _____  _   _ 
    / __ \     | || \ | || ____|| \ | |
   | |  | | _  | ||  \| ||  _|  |  \| |
   | |__| || |_| || |\  || |___ | |\  |
    \____/  \___/ |_| \_||_____||_| \_|

        ___     ___   ___     __   
       |__ \   / _ \ |__ \   / /_  
          ) | | | | |   ) | | '_ \ 
         / /  | |_| |  / /  | (_) |
        |____| \___/ |____|  \___/
```

A C++17 ANSI/ASCII demoscene-style terminal renderer with a plasma background, depth-tested rotating cube, and staged effects director.

## What This Project Does

- Renders a real-time animated scene directly in the terminal using 24-bit ANSI colors.
- Combines multiple layers:
  - plasma field
  - rotating cube (filled faces + visible edges, depth-tested)
  - staged effect overlays (flare, tunnel, metaballs, starfield, Gouraud shading)
  - post FX (scanline + beat pulse)
- Uses an automatic "director" timeline that switches effect stages every few seconds.

## Code Overview

- `plasma.cpp`: single-source implementation (math, scene update, rasterization, effects, terminal output, timing, signal handling).
- `CMakeLists.txt`: minimal CMake build config for a single executable target.

Runtime characteristics:

- Resolution: `160x80` character cells.
- Frame pacing: ~30 ms sleep per frame (~33 FPS target).
- Terminal mode:
  - alternate screen enabled while demo runs
  - cursor hidden during playback
  - line wrap disabled during playback
  - terminal state restored on exit

## Dependencies

- **C++17 compiler** (GCC 8+, Clang 7+, Apple Clang 14+)
- **CMake** ≥ 3.16
- **SDL2** and **SDL2_mixer** development libraries

### Auto-install (Linux, macOS, FreeBSD)

```bash
bash install_deps.sh
```

The script detects your system and runs the right package manager. Supports Debian/Ubuntu, Fedora, Arch, openSUSE, Alpine, Void, Gentoo, NixOS (via nix-shell), macOS (Homebrew), and FreeBSD.

### Manual install

| System | Command |
| **Debian / Ubuntu** | `sudo apt install cmake build-essential libsdl2-dev libsdl2-mixer-dev` |
| **Fedora / RHEL** | `sudo dnf install cmake gcc-c++ SDL2-devel SDL2_mixer-devel` |
| **Arch Linux** | `sudo pacman -S cmake base-devel sdl2 sdl2_mixer` |
| **macOS (Homebrew)** | `brew install cmake sdl2 sdl2_mixer` |
| **FreeBSD** | `pkg install cmake sdl2 sdl2_mixer` |

## Build

```bash
# Option 1 — build helper (recommended)
chmod +x build.sh
./build.sh

# Option 2 — manual CMake
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

## Run

```bash
./build.sh run       # via build helper (assets resolved automatically)
# or:
cd build && ./plasma # binary reads assets from its own directory
```

## Demo Controls

There are currently no interactive per-key controls (no pause/next-stage hotkeys yet).  
Playback is driven automatically by time.

- `Ctrl+C`: stop demo cleanly (SIGINT handled, terminal restored).
- Automatic stage progression:
  - Stage 0: `PLASMA` (base scene, logos)
  - Stage 1: `FLARE`
  - Stage 2: `TUNNEL` (cube ↔ pyramid morph)
  - Stage 3: `METABALL`
  - Stage 4: `GOURAUD` (per-vertex lighting on cube)

Stage labels are shown in the top-left badge during playback.

## Tuning Controls (Edit Constants)

In `plasma.cpp`:

- `DIRECTOR_STAGE_SECONDS`: duration of each stage.
- `DIRECTOR_FADE_SECONDS`: crossfade in/out envelope for stage transitions.
- `width`, `height`: terminal render resolution.
- `scale`, `distance`: cube projection size/depth.

Useful example:

- Faster stage cycling: lower `DIRECTOR_STAGE_SECONDS` (for example `5.0f -> 3.0f`).
- Softer transitions: increase `DIRECTOR_FADE_SECONDS`.

## Notes / Troubleshooting

- If the terminal appears visually unstable, use a modern terminal with truecolor support.
- If glyph artifacts appear after an abnormal stop, run `reset` in the terminal.
- For consistent layout, use a window at least `160x80` cells.
