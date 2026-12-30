<div align="center">

# Godot PS5 Runtime (Vulkan 1.4)

<p align="center">
  <img src="godot-ps5/assets/icon0.png" alt="Godot PS5 Runtime Icon" width="180">
</p>

### Godot 4.7.2 running natively on PlayStation 5 homebrew — with **Vulkan 1.4 (`Forward+`)**, 3D rendering, and Jolt Physics.

<p>
  <img alt="Godot Version" src="https://img.shields.io/badge/Godot-4.7.2-478CBF?style=for-the-badge&logo=godotengine&logoColor=white">
  <img alt="Vulkan 1.4" src="https://img.shields.io/badge/Vulkan-1.4_RADV-AC162C?style=for-the-badge&logo=vulkan&logoColor=white">
  <img alt="Renderer" src="https://img.shields.io/badge/Renderer-Forward%2B_%2F_GLES3-00C9AA?style=for-the-badge">
  <img alt="PS5 Homebrew" src="https://img.shields.io/badge/PS5-HOMEBREW-7C4DFF?style=for-the-badge">
</p>

**Vulkan 1.4 (Mesa RADV) · Forward+ RenderingDevice · glslang SPIR-V · Jolt & GodotPhysics 2D/3D · DualSense · Native AudioOut · External & Embedded PCKs**

</div>

---

> [!IMPORTANT]
> **REAL PS5 HARDWARE — FULL 3D FORWARD+ AT 60 FPS.**
> Built on top of [**Yahballon/PS5_Godot**](https://github.com/Yahballon/PS5_Godot) and [**mihawk-99/PS5_Vulkan**](https://github.com/mihawk-99/PS5_Vulkan) (Mesa 26.2.0 RADV), this fork extends the PlayStation 5 Godot 4.7.2 port from 2D GLES3 into a **native Vulkan 1.4 `Forward+` 3D engine**. Tested on real PS5 hardware running a full 1.8 GB 3D game (*Nocturne '84* with Jolt Physics, PBR, volumetric fog, shadows, and audio) at **60 FPS on High settings** (with occasional first-run shader compilation hitches that cache to disk in `/data/GodotPS5/radv-shader-cache`).
>
> This is an unofficial open-source community homebrew project, not affiliated with or endorsed by Sony Interactive Entertainment or the Godot Foundation.

---

## ✨ What's New in This Fork

| Feature | Upstream `PS5_Godot` v0.2.10 | **`Godot-PS5-Vulkan`** |
|---|---|---|
| **Graphics API** | OpenGL 4.6 (`gl_compatibility` / GLES3) | **Vulkan 1.4 via Mesa RADV (`Forward+`)** + 3D GLES3 option |
| **3D Rendering** | Disabled (`disable_3d=yes`) | **Enabled (`GODOT_MODULE_SET=3d`, full `RenderingDevice`)** |
| **Shader Compiler** | GLSL (Mesa Gallium) | **Built-in `glslang` GLSL → SPIR-V + RADV ACO** |
| **WSI / Display** | `ps5-opengl` EGL | **Native `VK_KHR_display` on PS5 VideoOut (`1920×1080 @ 60 Hz`)** |
| **Memory & Threads** | Fixed 256 MB GL arena + static `libc.a` | **`libps5platform.a` direct-memory multi-arena heap + 2 MiB thread stacks** |
| **Syscall Safety** | Static `libc.a` included raw `syscall` stubs | **Verified 0 raw `0f 05` `syscall` instructions** (no `SYSTEM_ILLEGAL_FUNCTION_CALL`) |
| **Physics** | GodotPhysics2D | **Jolt Physics 3D + GodotPhysics3D + GodotPhysics2D** |
| **Audio & Media** | Native PS5 AudioOut | **AudioOut + Ogg/Vorbis + `AudioStreamSynchronized` (`interactive_music`)** |
| **Assets & UI** | TextServerFallback + FreeType (basic GUI) | **Full GUI (`disable_advanced_gui=no`), FreeType, glTF, WebP, JPG, BMP, SVG, Navigation 2D/3D, Noise, Regex, Zip** |
| **Shader Cache** | Godot cache only | **Persistent RADV pipeline cache (`/data/GodotPS5/radv-shader-cache`)** |

---

## 🏗️ Architecture

```text
  Godot 4.7.2 Game (.pck, GDScript, 3D scenes, Jolt Physics)
        │
  Godot Forward+ RenderingDevice + built-in glslang (GLSL → SPIR-V)
        │
  DisplayServerPS5 + RenderingContextDriverVulkanPS5 (VK_KHR_display)
        │  Volk initialized via volkInitializeCustom(vk_icdGetInstanceProcAddr)
  Mesa 26.2.0 RADV + ACO + NIR (libvulkan_radeon.ps5.a, statically linked)
        │
  PS5 VideoOut WSI (VK_KHR_display) + sceAgcDriverSubmitDcb
        │
  PS5 Payload SDK Fork (libps5platform.a: direct-memory heap, 2 MiB stacks, POSIX layer)
        │
  PlayStation 5 Hardware (AMD RDNA 2 / NAVI21)
```

### Key Implementation Files
- [`godot-ps5/engine/platform/ps5/rendering_context_driver_vulkan_ps5.h`](godot-ps5/engine/platform/ps5/rendering_context_driver_vulkan_ps5.h) / [`.cpp`](godot-ps5/engine/platform/ps5/rendering_context_driver_vulkan_ps5.cpp) — `VK_KHR_display` surface creation selecting `1920×1080 @ 60 Hz` (falling back to the first available VideoOut mode).
- [`godot-ps5/engine/platform/ps5/display_server_ps5.h`](godot-ps5/engine/platform/ps5/display_server_ps5.h) / [`.cpp`](godot-ps5/engine/platform/ps5/display_server_ps5.cpp) — Unified PS5 `DisplayServer` supporting both `vulkan` (`RendererCompositorRD`) and `opengl3` (`RasterizerGLES3`), plus `sceSystemServiceHideSplashScreen()`.
- [`godot-ps5/scripts/patch_ps5_volk.py`](godot-ps5/scripts/patch_ps5_volk.py) — Routes Godot's Volk loader directly to RADV's static `vk_icdGetInstanceProcAddr` without `dlopen`.
- [`godot-ps5/native/vulkan_main.cpp`](godot-ps5/native/vulkan_main.cpp) — Standalone Vulkan launcher with M26 128 KiB buffered stdout/stderr, persistent RADV shader cache (`MESA_DISK_CACHE_DIR`), and external/bundled `.pck` selection.
- [`godot-ps5/scripts/build-engine.sh`](godot-ps5/scripts/build-engine.sh) — Adds `GODOT_MODULE_SET=3d` and `GODOT_PS5_NATIVE_VULKAN=1` build modes.
- [`godot-ps5/scripts/link_vulkan_app.sh`](godot-ps5/scripts/link_vulkan_app.sh) — Links Godot 4.7.2 + unmodified `libvulkan_radeon.ps5.a` + `libps5platform.a`, resolves Mesa/C++ weak dispatch hooks to `NULL`, strips raw-syscall objects (`mman.o`, `mount.o`, `syscalls.o`), converts to PS5 ELF, and signs `eboot.bin`.
- [`godot-ps5/scripts/link_3d_app.sh`](godot-ps5/scripts/link_3d_app.sh) — Companion 3D GLES3 (`ps5-opengl`) link script with the same raw-syscall fix.

---

## 📦 Running External `.pck` Games on PS5

1. Install the built `PPSA99849.zip` (or FPKG built with [PSVIETHOA-FPKG-Builder](https://github.com/thanhsondev/PSVIETHOA-FPKG-Builder)) on a compatible jailbroken PS5.
2. Export your Godot project as a **Godot 4.7.x** `.pck` (`GDPC` format v2–4, `major == 4`, `minor <= 7` — Godot 4.8+ packs are rejected by the pack header check).
3. Copy your `.pck` to `/data/GodotPS5/games/` and write its exact filename into `/data/GodotPS5/launch.txt`:

```text
/data/GodotPS5/
├── games/
│   └── MyGame.pck
├── launch.txt                 # single line: MyGame.pck
├── radv-shader-cache/         # created automatically by RADV
├── userdata/                  # Godot user:// saves & settings
├── vulkan-runtime.log
├── vulkan-stdout.log
└── vulkan-stderr.log
```

> [!TIP]
> **Keep `/data/GodotPS5/m26_log_mode.txt` absent** so M26 128 KiB buffered stdout/stderr stays enabled. Only write `unbuffered` to `m26_log_mode.txt` temporarily when debugging a crash.

---

## 🔨 Building From Source (Linux / WSL Ubuntu)

### Prerequisites
- Linux or WSL Ubuntu (`x86_64`) with:
  ```bash
  sudo apt-get install -y clang-18 llvm-18 lld-18 libclang-rt-18-dev \
    libclang-18-dev libclc-18-dev libllvmspirvlib-18-dev spirv-tools \
    spirv-tools-dev glslang-dev glslang-tools meson ninja-build scons \
    python3 python3-mako python3-yaml bison flex git curl wget unzip rsync cmake make
  ```

### 1. Build RADV 1.4 (`libvulkan_radeon.ps5.a`) and `PS5_PayloadSDK`
```bash
mkdir -p ~/ps5-vulkan-build && cd ~/ps5-vulkan-build
git clone https://github.com/mihawk-99/PS5_Vulkan.git
git clone https://github.com/mihawk-99/PS5_PayloadSDK.git
git clone https://github.com/mihawk-99/PS5_Mesa.git

cd PS5_Vulkan
BUILD_JOBS=$(nproc) bash tools/setup-native-dependencies.sh
BUILD_JOBS=$(nproc) bash tools/build-radv.sh release
```

### 2. Cross-Compile Godot 4.7.2 with Vulkan 1.4 + 3D + Jolt
```bash
mkdir -p ~/godot-ps5-vulkan-build
git clone --depth=1 --branch 4.7.2-stable https://github.com/godotengine/godot.git \
  ~/godot-ps5-vulkan-build/godot

export GODOT_SOURCE=~/godot-ps5-vulkan-build/godot
export PS5_PAYLOAD_SDK=~/ps5-vulkan-build/PS5_Vulkan/.deps/native/ps5-payload-sdk
export GODOT_MODULE_SET=3d
export GODOT_PS5_DISPLAY_EXPERIMENT=1
export GODOT_PS5_NATIVE_VULKAN=1
export GODOT_PS5_AUDIOOUT=1
export BUILD_JOBS=$(nproc)

bash godot-ps5/scripts/build-engine.sh
```

### 3. Link, Sign, and Package `PPSA99849`
```bash
bash godot-ps5/scripts/link_vulkan_app.sh
```
This outputs `build/PPSA99849/` and `build/PPSA99849.zip` (with `eboot.bin` and `libc.prx` signed and verified).

### 4. Building a Standalone Game Package (Embedded `.pck` + Isolated Data Dir)
You can package your own Godot 4.7.x game as a self-contained PS5 title that skips `/data/GodotPS5/launch.txt`, boots its embedded `.pck` directly from `/app0/assets/godot/`, and stores its saves & shader cache in its own `/data/<Game>` folder:

```bash
# Prepare validated 512x512 icon0.png and 3840x2160 BC7 DDS pic0.dds / pic1.dds
bash ~/ps5-vulkan-build/PS5_Vulkan/tools/prepare-assets.sh \
  --icon /path/to/icon.png \
  --selection-background /path/to/home-4k.png \
  --launch-background /path/to/splash-4k.png \
  --output-directory /tmp/mygame_sce_sys

# Link, sign, and package standalone title
TITLE_ID=PPSA99884 \
CONTENT_ID=UP9000-PPSA99884_00-MYGAME0000000000 \
TITLE_NAME="My Game" \
DATA_DIR=/data/MyGame \
EMBED_PCK=/path/to/MyGame.pck \
EMBED_PCK_NAME=mygame.pck \
APP_ICON=/tmp/mygame_sce_sys/icon0.png \
APP_PIC0=/tmp/mygame_sce_sys/pic0.dds \
APP_PIC1=/tmp/mygame_sce_sys/pic1.dds \
OUT_DIR=/path/to/out \
bash godot-ps5/scripts/link_vulkan_app.sh
```

### 5. Optional: Build a PS5 Debug FPKG
Using [PSVIETHOA-FPKG-Builder](https://github.com/thanhsondev/PSVIETHOA-FPKG-Builder)'s `fpkg-cli`:
```bash
fpkg-cli build --source build/PPSA99849 --output build/fpkg --no-sony-sdk --overwrite
```

---

## ⚠️ Known Limitations & Notes

- **First-run shader compilation stutter**: Complex 3D Forward+ games compile GLSL → SPIR-V → RADV ACO pipelines on first encounter. Pipelines persist in `/data/GodotPS5/radv-shader-cache`, making subsequent runs much smoother.
- **Godot 4.7.x PCK format**: Export games with Godot `4.7.2` (packs from 4.8+ are rejected by `pack_header_compatible()`).
- **DualSense input**: Left/right sticks, L2/R2 analog triggers, face buttons, shoulders, D-pad, L3/R3, Options, and Touchpad click (`JOY_BUTTON_TOUCHPAD` = 20) are mapped. Haptics/vibration and Create/Share are not yet wired in `pad_ps5.cpp`.
- **Single-display mode**: Currently prefers `1920×1080 @ 59.94 Hz` via `VK_KHR_display` (4K and 1440p modes are also exposed by `PS5_Vulkan` and selectable in `rendering_context_driver_vulkan_ps5.cpp`).

---

## 🙏 Credits, Attributions & Thanks

This project stands squarely on the shoulders of the PS5 homebrew and open-source communities. Huge thanks to every author and contributor whose work made native Vulkan 1.4 Godot 3D on PS5 possible:

- **[YAHBALLON](https://github.com/Yahballon)** — Author of [**PS5_Godot**](https://github.com/Yahballon/PS5_Godot) and [**PS5-DevBridge**](https://github.com/Yahballon/PS5-DevBridge). Built the entire upstream Godot 4.7.2 PS5 platform overlay (`OS_PS5`, `DisplayServerPS5`, `FileAccessPS5`, `AudioDriverPS5`, `pad_ps5`, M26 buffered logging, weak-TLS resolution, and PS5 bring-up tooling) that this fork builds directly on.
- **[Mihawk-99](https://github.com/mihawk-99)** — Author of [**PS5_Vulkan**](https://github.com/mihawk-99/PS5_Vulkan), [**PS5_Mesa**](https://github.com/mihawk-99/PS5_Mesa), and [**PS5_PayloadSDK**](https://github.com/mihawk-99/PS5_PayloadSDK). Engineered the native Mesa 26.2.0 RADV Vulkan 1.4 driver, `VK_KHR_display` VideoOut WSI, and `libps5platform.a` direct-memory heap & POSIX layer that unlocked real 3D Forward+ rendering on PS5.
- **[BlackBearReloaded](https://github.com/blackbearreloaded)** — Author of [**ps5-opengl**](https://github.com/blackbearreloaded/ps5-opengl) and `ps5-native-app-boilerplate`, which provided the PS5 native CRT/build foundation and OpenGL 4.6 SDK used in the GLES3 path.
- **[John Törnblom & ps5-payload-dev](https://github.com/ps5-payload-dev/sdk)** — Authors of the open-source PS5 payload SDK and LLVM cross-compilation toolchain.
- **[Nguyễn Thanh Sơn](https://github.com/thanhsondev), Ngô Phi Phương & [Drakmor](https://github.com/drakmor)** — Authors of [**PSVIETHOA-FPKG-Builder**](https://github.com/thanhsondev/PSVIETHOA-FPKG-Builder) and **LibProsperoPkg**, used for PS5 debug FPKG packaging and verification.
- **[Godot Engine](https://godotengine.org/) contributors** — Upstream Godot `4.7.2-stable` engine (MIT license), plus **Jolt Physics** (MIT) and **Khronos glslang / Volk**.
- **[G2P Studios / AdilDevStuff](https://github.com/AdilDevStuff/2D-Platformer-Starter-Kit)** and **[Kenney.nl](https://kenney.nl/)** — Included MIT-licensed 2D Platformer Starter Kit sample assets.

---

## 📄 Licenses

- This repository is distributed under the **GPL-3.0-or-later** license ([LICENSE](LICENSE)), matching both `Yahballon/PS5_Godot` and `mihawk-99/PS5_Vulkan` / `PS5_Mesa`.
- The Godot PS5 platform overlay under [`godot-ps5/engine/platform/ps5/`](godot-ps5/engine/platform/ps5/) retains its **MIT** license ([`godot-ps5/LICENSE`](godot-ps5/LICENSE)).
- The included sample game under [`samples/2d-platformer-ps5-source/`](samples/2d-platformer-ps5-source/) retains its **MIT** license ([LICENSE](samples/2d-platformer-ps5-source/LICENSE)).
- No proprietary Sony SDK headers or retail firmware binaries are included in this repository.
