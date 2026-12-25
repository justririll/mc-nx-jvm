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

1. Download `mc-nx-jvm.nro` from Releases and copy it to `sdmc:/switch/mc-nx-jvm.nro` (the NRO embeds the matching OpenJDK 25 `lib/modules` image, so no separate JVM payload download is needed).
2. *(Optional for Sodium)* Copy `sodium-options.json` to `sdmc:/mc/config/sodium-options.json`.
3. Launch via **Atmosphère Title Override** (hold `R` while opening any game). Starting from the Album applet shows only **Minecraft cannot run in Applet Mode.** and exits cleanly on a fresh `+` press; no files are modified in Album mode.
4. In the launcher:
   - `[D-Pad Up/Down]` — select Minecraft version (`StickR Up/Down` page jump, `[L/R]` filter tabs, touchscreen tap to select/launch, drag list to scroll)
   - `[ZR]` — install Fabric Loader profile for selected version
   - `[ZL]` — open Mod Manager (Local Mods / Modrinth Mods / Modrinth Shaders; `[ZL]/[ZR]` page jump, `[+]` Switch Performance Pack, `[X]` Install Iris in Shaders tab)
   - `[A]` / `[+]` — download & launch
   - `[D-Pad Left]` / `[D-Pad Right]` — adjust JVM RAM / Gyro sensitivity
   - `[X]` — edit username, `[Y]` — Settings & Tuning modal, `[B]` — 4-tab Crash/Log Viewer, `[-]` — quit
   - Click the **left stick** to cycle the framebuffer between Auto (720p docked / 540p handheld), 720p, 540p, and 360p. The launcher saves the selection and uses it on the next launch.
   - Click the **right stick** to apply the CPU preset. It caps render distance at 8 chunks and simulation distance at 5 in `sdmc:/mc/options.txt`. You can still change both in Minecraft.

For vanilla **Minecraft 1.5.2**, select the **Classic 1.5.2** tab with `[L/R]` and press `[A]`. The launcher downloads Mojang's client and resources and starts it through the included LWJGL compatibility layer (validated against the official 1.5.2 client jar SHA-1). Its worlds, texture packs, and options live under `sdmc:/mc/legacy/1.5.2/`.

The same bridge also has explicit generalized legacy launch modes for other old clients: LWJGL 2 `net.minecraft.client.main.Main` clients (1.6–1.12.2), default pre-1.6 LaunchWrapper clients without a `--tweakClass` (headless `net.minecraft.client.Minecraft` entry), and RubyDung clients. The bridge jar and LWJGL 3 jars stay on the system classpath; the client and non-LWJGL-2 game libraries are loaded by `GameLoader` via `-Dmcnx.legacy.gameClasspath`, with LWJGL 2 artifacts skipped. Pre-1.6 worlds/options are isolated under `sdmc:/mc/legacy/<version>/`, 1.6.4 virtual assets are read from `/assets/virtual/legacy`, and 1.5.2-specific class rewrites remain gated by the official 1.5.2 client SHA-1. Alpha/Indev versions whose metadata requests `net.minecraft.launchwrapper.AlphaVanillaTweaker` are rejected with a concrete blocker instead of starting an invalid headless entry.

### Automatic OpenJDK modules installation

On startup the launcher (before game downloads) or autolaunch (before JVM initialization) checks `sdmc:/mc/jre/lib/modules` against the size and SHA-256 of the payload embedded in the NRO:

- `140991672` bytes, SHA-256 `3e995dd92e6269ee5c6880615eeaaf13a92eb448a53b773f0f3be8cad35db30b`.
- A valid existing file is reused without rewriting. Missing, truncated or same-size corrupted files are streamed to `modules.part` in 64 KiB chunks with visible/manual progress and free-space checks, hash-verified, then atomically promoted; interrupted copies and backups are recovered on the next start. A failed/cancelled install stops before JVM startup and never leaves an empty placeholder.
- The build input is `./modules` at the repository root (ignored, never committed) or `MODULES_FILE=/path/to/modules`. Obtain it from the matching patched OpenJDK 25 build image used to produce `j-server.o` (`<jdk-build>/images/jdk/lib/modules` or the equivalent `lib/modules` in the deployed runtime). The Makefile verifies its size and SHA-256, copies it to the RomFS staging directory and generates the runtime digest header; a missing or mismatched input fails the build with the expected values. Verify manually with `sha256sum modules` and `stat -c %s modules`.

### Version compatibility scope (verified vs pending)

Host regression tests exercise the production metadata resolver against the official manifest (936 entries at the time of testing): every entry's metadata resolves, and modern LWJGL 3 clients plus the validated/generalized legacy bridge modes produce filtered arguments, classpaths, Java checks and asset layouts. **Do not treat metadata or static host-linkage tests as proof of universal in-game compatibility.**

- Modern LWJGL 3 `net.minecraft.client.main.Main` clients (1.13+ including 26.1, 26.1.2, current release/snapshot): resolved with Java 25 checks, parent/Fabric inheritance, rule/feature filtering, placeholder substitution, SHA-1 checked client/library metadata, and virtual/map_to_resources asset handling.
- Legacy 1.5.2: `/legacy/1.5.2` preserved; bridge class rewrites are restricted to the validated 1.5.2 jar digest.
- Generalized legacy modes: 267 LWJGL 2 `main.Main` versions (`main` mode), 69 default pre-1.6 LaunchWrapper versions (`headless` mode), and 5 RubyDung versions (`rubydung` mode) are classified by the resolver and wired through the bridge/LWJGL 3 adapter layer. Host tests cover transformed client linkage, descriptor-adapter dispatch, game arguments/resources, async RubyDung loading and headless subclass layout validation; actual Switch menu/world/rendering/input/sound checks for these families remain pending hardware verification.
- Alpha/Indev LaunchWrapper versions requesting `net.minecraft.launchwrapper.AlphaVanillaTweaker` (7 versions) remain explicitly blocked (`unsupported` with a concrete blocker string) because they require an AWT applet/Alphatweak injection entry rather than the default headless `Minecraft` layout.
- Fabric profiles keep their per-version mods folder, parent metadata/jar inheritance and child library override behavior.

`sdmc:/mc/lx.log` (with the previous boot rotated to `lx.prev.log`, Mesa stderr to `h.prev.log`) reports FPS, frames over 33.3 ms, and average/maximum time inside EGL swap. The `cpu:` line shows the busiest tracked JVM/shim threads and the render thread's CPU usage. 100% is one CPU core. Compare several consecutive samples because the kernel can post CPU time when a thread is descheduled. Total CPU usage covers tracked threads only. Time inside EGL swap includes presentation or VSync waits and is separate from GPU execution time.

Compare resolutions on the same scene after chunks load, and compare the CPU preset at the same resolution during movement. To also log GC and safepoint pauses, create the empty file `sdmc:/mc/perf` before using the launcher. With `autolaunch`, add `-Xlog:gc,safepoint=info:stdout:uptimemillis,tags` to `args.txt` before the main class.

## Troubleshooting (including immediate exit reports)

If Minecraft exits immediately or never reaches a frame:

1. Confirm you launched through **Title Override**, not the Album applet. Album mode intentionally displays only the bold warning and does not touch `sdmc:/mc`.
2. Collect and compare `sdmc:/mc/lx.log` (current boot) and `sdmc:/mc/lx.prev.log` (previous boot), plus `sdmc:/mc/logs/latest.log` and any `sdmc:/mc/crash-reports/` file from Minecraft itself. If the console wrote an Atmosphère crash report, include it too.
3. Search `lx.log` for these diagnostic milestones (each is flushed immediately):
   - `jre modules: installed` / `installation complete` (success) or `jre modules: installation failed: ...` (clear error before JVM).
   - `diag startup:` (`applet_type`, `operation_mode`, `memory_used/memory_total`) and `diag jvm_start:`.
   - `launcher: selected version=... profile=... java_required=...`, `launcher: resolved version=...`, `launcher: version=... effective_heap=...`, `launcher: launch prepared ...`.
   - `milestone: transitioning to JVM initialization`, `milestone: GL context created`, `milestone: first frame presented`.
4. Distinguish a returned error from a native crash: a normal Java/launcher return logs `exit(<code>)` and the next launch logs `launcher: previous launch returned exit code ...`; a native crash/watchdog trap has no `exit(...)` line and may have an Atmosphère report/fatal wrapper line.
5. For memory failures (`main stack allocation failed` or low-memory warning), use Title Override, close background apps, lower JVM RAM and/or resolution, and keep at least ~160 MiB free on the SD card for the modules copy/recovery. If `jre modules:` reports a size/SHA mismatch or missing payload, rebuild the NRO with the matching `modules` image described above.

Issue #1 (immediate exit on Switch Lite) has not been reproduced on hardware here; diagnostics are in place, but the report remains unconfirmed until collected logs from the reporter are available.

## Experimental deko3d demo

The default build still uses Mesa NVC0/Zink via EGL and does not link deko3d. An opt-in standalone experiment renders a deterministic Minecraft-like chunk mesh (synthetic atlas, indexed geometry, camera MVP, depth testing, alpha-cutout leaves) with deko3d and compiles its GLSL via `uam`:

```bash
export DEVKITPRO=/home/kirill/HDD/mc-nx-aot/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
make -C horizon/app deko3d-demo
# artifact: horizon/deko3d/mc-nx-deko3d-demo.nro
```

Run `mc-nx-deko3d-demo.nro` on a Switch (Title Override or hbmenu) to see the static textured chunk; `+` exits cleanly. A matching host Mesa OpenGL visual reference using the exact same scene header is at `horizon/deko3d/host/mesa_reference.c`:

```bash
gcc -O2 -Ihorizon/deko3d/source horizon/deko3d/host/mesa_reference.c -lEGL -lGL -lm -o mesa_reference
__EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json \
LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe EGL_PLATFORM=surfaceless \
  ./mesa_reference mesa_reference.ppm
```

This demo is **not** Minecraft running on deko3d. The in-game backend request stays open: translating the game's OpenGL 4.3 command stream requires a GL-to-deko3d state/shader/resource translation layer (first missing piece), and only a bounded draw path would be a candidate after that exists.

## Building

Requires **devkitPro (`devkitA64`)**, Switch portlibs (`SDL2`, `SDL2_ttf`, `libcurl`, `jansson`, `mesa`, `libdrm_nouveau`, `openal-soft`), a pre-linked OpenJDK 25 HotSpot + musl + LWJGL static object (`j-server.o`, built with `patches/jdk25u-hotspot-nx.patch` applied to `jdk25u`), and the matching ignored `modules` input (see above) at the repo root or `MODULES_FILE=...`:

The embedded legacy bridge also requires a host JDK 25 or newer. The build downloads LWJGL 3.4.1 Java jars into the build directory when `LWJGL_JAVA_DIR` is not set. Set `LWJGL_JAVA_DIR` to an existing `libraries/org/lwjgl` directory to build offline. The default NRO embeds the verified modules image via RomFS; the opt-in `deko3d-demo` target is independent.

```bash
export DEVKITPRO=/opt/devkitpro
export PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
cd horizon/app
make -j$(nproc) NAME=mc-nx-jvm J_OBJ=/path/to/j-server.o GL=1
```
