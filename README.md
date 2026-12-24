> **Note:** This project was vibe-coded with **Gemini Neon**.

# mc-nx-jvm

Minecraft: Java Edition on **Nintendo Switch** (Horizon OS / Atmosphère) running directly on an **OpenJDK 25 HotSpot Server VM** (AArch64 C1+C2 dual-mapped RW/RX JIT), Mesa OpenGL 4.3 (`libEGL`/`nvc0`), OpenAL Soft, and a native SDL2 launcher with Fabric + Modrinth support.

## Features

- **OpenJDK 25 HotSpot Server JIT on Horizon OS** (`lxnx` Linux AArch64 syscall/pthread/JIT dual-mapping compatibility layer over `libnx`, signal-free `SafeFetch`/null-check handling, `virtmem`-tracked lazy reservations, `-XX:-VMContinuations` support).
- **Hardware-accelerated OpenGL 4.3** via Mesa Nouveau (`GL=1` / `switch-mesa`) with selectable **GL Driver** (`NVC0` native or **Zink (NVK)** over Vulkan, auto-falling back to NVC0 if unavailable) and safe automatic **DXT5 (`GL_COMPRESSED_RGBA_S3TC_DXT5_EXT`)** compression for large static RGBA8 textures (`>= 64x64`, multiple-of-4); auto-DXT disables itself when Iris Shaders is detected to protect shader normal/specular/LUT textures.
- **Non-mod performance levers**:
  - Mesa threaded context via explicit `MESA_SWITCH_GLTHREAD` / `GALLIUM_THREAD=1` + `mesa_glthread=true`; display VSync override (`Game Default`, `Force OFF (Max FPS)`, `Force 60Hz`, `Half 30Hz (Shaders)` via `eglSwapInterval`).
  - JVM GC/young-gen tuning (`-XX:NewRatio=2`, `-XX:SurvivorRatio=6`, selectable **SerialGC**, **ParallelGC (2T)**, or low-pause **G1GC** with `-XX:MaxGCPauseMillis=20 -XX:G1HeapRegionSize=4m -XX:+ParallelRefProcEnabled -XX:+UseStringDeduplication`), `-XX:+DisableExplicitGC` to eliminate explicit `System.gc()` stutters, `-XX:CICompilerCount=2`, `-XX:+UseSIMDForMemoryOps`, `-XX:+OptimizeStringConcat`, lighter `-Xms` (128/192 MiB), and automatic lazy `-Xmx` stack-hole capping so the heap stays lazily reserved instead of eager-backed.
  - Lazy heap `madvise(MADV_DONTNEED)` unmap support releases freed 2 MiB heap granules back to physical Switch RAM for Mesa/GPU; optional prebuilt AOT cache at `sdmc:/mc/aot/<version>.aot` is enabled automatically via `-XX:AOTCache=/aot/<version>.aot`.
  - Idle GPU BO cache capped at 32 MiB via `NOUVEAU_HORIZON_BO_CACHE_MB=32`; read-only **32 KiB × 32 LRU `pread64` block cache** (1 MiB slab) for Java `ZipFile`/classloading and `.mca` chunk reads.
- **Native SDL2 Switch Launcher**:
  - Downloads any Mojang release/snapshot directly from `version_manifest_v2.json` to `sdmc:/mc/`, with instant offline fast-start (`nifm`), parallel `curl_multi` asset downloads, and an asset verification stamp cache.
  - **One-button Fabric Installer (`[ZR]`)**: fetches latest Fabric Loader & profile JSON from `meta.fabricmc.net` for any version.
  - **Built-in Mod Manager (`[ZL]` in launcher)**: per-version mods folders (`sdmc:/mc/mods/<mc_version>`) with seamless legacy `sdmc:/mc/mods/` fallback, **Switch Performance Pack (`[+]`, 6 mods including ModernFix)**, 3 tabs for Installed Mods / Modrinth Mods / **Modrinth Shaders (Iris)** with dependency tracking, metadata-backed installed badges, one-click Iris install, `shaderpacks/shaders_meta.json` and `config/iris.properties` tuning, and two-step delete confirmation.
  - **Scrollable Settings & Tuning Modal (`[Y]`)**: username (`swkbd`), JVM RAM, Auto docked/handheld / 720p / 540p / 360p resolution, gyro aim + sensitivity + invert Y, controller mode, button layout, Mesa GLThread, perf/GC logging, audio toggle, VSync mode, GC mode, Texture DXT mode, GL Driver (NVC0 / Zink NVK), CPU preset, asset verify-cache reset, and manifest refresh.
  - **Touch-first modern UI** (Midnight Slate + Minecraft Emerald palette): rounded cards, semantic pills, graphical battery widget, scrollbars, and tactile press feedback on every button. Tap or swipe to drag-scroll every list, tap inline mod actions (`Enable`/`Disable`, `Delete`, `Install`/`Update`), tap Settings value arrows, and cancel downloads with the on-screen `Cancel` button (in addition to `[Hold B]`).
  - **Event-driven rendering**, smooth key-repeat scrolling with page jumps (`StickR Up/Down`, `[ZL]/[ZR]`), touchscreen tap + drag-scroll navigation, and a 4-tab Crash/Log Viewer (`latest.log`, Crash Report, `lx.prev.log`, Mesa `h.prev.log`) with error-line jump (`[X]`) and top/bottom toggle (`[Y]`).
  - Tunable JVM RAM limit (`-XX:MinHeapFreeRatio=20 -XX:MaxHeapFreeRatio=50`, 64 MiB code cache), offline UUIDv3 (`OfflinePlayer:<name>`), and Switch battery + charger indicator in the header.
- **Multiplayer & LAN (IPv4 BSD sockets)**: persistent `libnx` `bsd:u` socket service across launcher and JVM with expanded concurrent BSD sessions (8 sessions, 128 KiB TCP buffer caps), Linux syscall shims for `AF_INET` TCP/UDP (`socket`, `bind`, `connect`, `listen`, `accept4`, `sendto`/`recvfrom`, `sendmsg`/`recvmsg`, `setsockopt`/`getsockopt`, `dup3`), virtual `/etc/hosts` and `/etc/resolv.conf` (DNS from `nifm` with public fallback), and hardened socket readiness integrated into `epoll_pwait`/`ppoll`/`pselect6` (concurrent close cleanup) for Minecraft LAN discovery and online servers.
- **Gamepad & 6-Axis Gyroscope Aim**:
  - Native GLFW Switch Pro controller mapping (works out of the box with mods like MidnightControls) plus Pad-KBM fallback and visible software menu cursor for vanilla versions.
  - Built-in Joy-Con / handheld 6-axis IMU fine aim (per-sensor-mode tracking, optional Y inversion, D-Pad Down chord modifier with gyro suppression: X=Offhand, Y=Chat, A=Screenshot, B=HUD, Minus=Gyro toggle).
- **Boot & runtime**: stock Horizon `FastLoad` CPU boost during JVM/mod loading restored at frame 30, auto docked/handheld resolution (`AppletOperationMode`), rotated `lx.prev.log` / `h.prev.log` crash logs, and hardware OfflinePlayer UUIDv3.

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
   - `[D-Pad Up/Down]` — select Minecraft version (`StickR Up/Down` page jump, `[L/R]` filter tabs, touchscreen tap to select/launch, drag list to scroll)
   - `[ZR]` — install Fabric Loader profile for selected version
   - `[ZL]` — open Mod Manager (Local Mods / Modrinth Mods / Modrinth Shaders; `[ZL]/[ZR]` page jump, `[+]` Switch Performance Pack, `[X]` Install Iris in Shaders tab)
   - `[A]` / `[+]` — download & launch
   - `[D-Pad Left]` / `[D-Pad Right]` — adjust JVM RAM / Gyro sensitivity
   - `[X]` — edit username, `[Y]` — Settings & Tuning modal, `[B]` — 4-tab Crash/Log Viewer, `[-]` — quit
   - Click the **left stick** to cycle the framebuffer between Auto (720p docked / 540p handheld), 720p, 540p, and 360p. The launcher saves the selection and uses it on the next launch.
   - Click the **right stick** to apply the CPU preset. It caps render distance at 8 chunks and simulation distance at 5 in `sdmc:/mc/options.txt`. You can still change both in Minecraft.

For vanilla **Minecraft 1.5.2**, select the **Classic 1.5.2** tab with `[L/R]` and press `[A]`. The launcher downloads Mojang's client and resources and starts it through the included LWJGL compatibility layer. Its worlds, texture packs, and options live under `sdmc:/mc/legacy/1.5.2/`.

`sdmc:/mc/lx.log` (with the previous boot rotated to `lx.prev.log`, Mesa stderr to `h.prev.log`) reports FPS, frames over 33.3 ms, and average/maximum time inside EGL swap. The `cpu:` line shows the busiest tracked JVM/shim threads and the render thread's CPU usage. 100% is one CPU core. Compare several consecutive samples because the kernel can post CPU time when a thread is descheduled. Total CPU usage covers tracked threads only. Time inside EGL swap includes presentation or VSync waits and is separate from GPU execution time.

Compare resolutions on the same scene after chunks load, and compare the CPU preset at the same resolution during movement. To also log GC and safepoint pauses, create the empty file `sdmc:/mc/perf` before using the launcher. With `autolaunch`, add `-Xlog:gc,safepoint=info:stdout:uptimemillis,tags` to `args.txt` before the main class.

## Building

Requires **devkitPro (`devkitA64`)**, Switch portlibs (`SDL2`, `SDL2_ttf`, `libcurl`, `jansson`, `mesa`, `libdrm_nouveau`, `openal-soft`), and a pre-linked OpenJDK 25 HotSpot + musl + LWJGL static object (`j-server.o`, built with `patches/jdk25u-hotspot-nx.patch` applied to `jdk25u`):

The embedded 1.5.2 bridge also requires a host JDK 25 or newer. The build downloads LWJGL 3.4.1 Java jars into the build directory. Set `LWJGL_JAVA_DIR` to an existing `libraries/org/lwjgl` directory to build offline.

```bash
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
cd horizon/app
make -j$(nproc) NAME=mc-nx-jvm J_OBJ=/path/to/j-server.o GL=1
```
