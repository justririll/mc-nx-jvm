> **Note:** This project was vibe-coded with **Gemini Neon**.

# mc-nx-jvm

Minecraft: Java Edition on **Nintendo Switch** (Horizon OS / Atmosphère) running directly on an **OpenJDK 25 HotSpot Server VM** (AArch64 C1+C2 dual-mapped RW/RX JIT), Mesa OpenGL 4.3 (`libEGL`/`nvc0`), OpenAL Soft, and a native SDL2 launcher with Fabric + Modrinth support.

## Features

- **OpenJDK 25 HotSpot Server JIT on Horizon OS** (`lxnx` Linux AArch64 syscall/pthread/JIT dual-mapping compatibility layer over `libnx`, signal-free `SafeFetch`/null-check handling, `virtmem`-tracked lazy reservations, `-XX:-VMContinuations` support).
- **Hardware-accelerated OpenGL 4.3** via Mesa Nouveau (`GL=1` / `switch-mesa`) with safe automatic **DXT5 (`GL_COMPRESSED_RGBA_S3TC_DXT5_EXT`)** compression for large static RGBA8 textures (`>= 64x64`, multiple-of-4).
- **Native SDL2 Switch Launcher**:
  - Downloads any Mojang release/snapshot directly from `version_manifest_v2.json` to `sdmc:/mc/`.
  - **One-button Fabric Installer (`[ZR]`)**: fetches latest Fabric Loader & profile JSON from `meta.fabricmc.net` for any version.
  - **Built-in Mod Manager (`[ZL]`)**: enable/disable/delete local mods in `sdmc:/mc/mods/` and browse/search/install Fabric mods from **Modrinth**.
  - Tunable JVM RAM limit, username (`swkbd`), gyroscope aim sensitivity, and Switch battery + charger indicator in the header.
- **Gamepad & 6-Axis Gyroscope Aim**:
  - Native GLFW Switch Pro controller mapping (works out of the box with mods like MidnightControls) plus Pad-KBM fallback and visible software menu cursor for vanilla versions.
  - Built-in Joy-Con / handheld 6-axis IMU fine aim.

## Repository Layout

- `horizon/lxnx/` — Horizon OS compatibility personality (`lx_main.c`, `lx_mem.c`, `lx_thread.c`, `lx_fs.c`, `lx_jit.c`, `lx_glfw.c`, `lx_alsa.c`, `lx_tarfs.c`, `lx_launcher.c`)
- `horizon/jside/` — musl/Java-side shim (`lx_entry.c`, `lx_dl.c`, `lx_ffi.c`, `lx_compat.c`)
- `horizon/app/` — devkitA64 homebrew `Makefile` & embedded font data
- `patches/jdk25u-hotspot-nx.patch` — OpenJDK 25 HotSpot dual-mapped RW/RX JIT & signal-free patches for Horizon OS
- `config/sodium-options.json` — Switch-tuned Sodium 0.8.9 settings (`chunk_builder_threads: 2`, `cpu_render_ahead_limit: 2`, etc.)

## Quick Install (Nintendo Switch)

1. Download `mc-nx-jvm.nro` from Releases and copy it to `sdmc:/switch/mc-nx-jvm.nro`.
2. *(Optional for Sodium)* Copy `sodium-options.json` to `sdmc:/mc/config/sodium-options.json`.
3. Launch via **Atmosphère Title Override** (hold `R` while opening any game — do **not** run in applet mode due to memory limits).
4. In the launcher:
   - `[D-Pad Up/Down]` — select Minecraft version (`[L/R]` filter tabs)
   - `[ZR]` — install Fabric Loader profile for selected version
   - `[ZL]` — open Mod Manager (Local Mods / Modrinth browser)
   - `[A]` / `[+]` — download & launch
   - `[D-Pad Left]` / `[D-Pad Right]` — adjust JVM RAM / Gyro sensitivity
   - `[X]` — edit username, `[Y]` — toggle gyro, `[-]` — quit

## Building

Requires **devkitPro (`devkitA64`)**, Switch portlibs (`SDL2`, `SDL2_ttf`, `libcurl`, `jansson`, `mesa`, `libdrm_nouveau`, `openal-soft`), and a pre-linked OpenJDK 25 HotSpot + musl + LWJGL static object (`j-server.o`, built with `patches/jdk25u-hotspot-nx.patch` applied to `jdk25u`):

```bash
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
cd horizon/app
make -j$(nproc) NAME=mc-nx-jvm J_OBJ=/path/to/j-server.o GL=1
```
