#!/usr/bin/env bash
set -euo pipefail

BUILD_ROOT="${BUILD_ROOT:-$HOME/godot-ps5-build}"
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
FORK_ROOT="${FORK_ROOT:-$(cd -- "$SCRIPT_DIR/../.." && pwd)}"
TITLE_ID="${TITLE_ID:-PPSA99848}"
CONTENT_ID="${CONTENT_ID:-UP9000-PPSA99848_00-GODOTGLES33DFULL}"
TITLE_NAME="${TITLE_NAME:-Godot PS5 3D GLES3 Engine}"
CONTENT_VERSION="${CONTENT_VERSION:-01.000.001}"
APP="$BUILD_ROOT/ps5-godot-3d-app"
LOG="$BUILD_ROOT/link_3d.log"

python3 "$FORK_ROOT/godot-ps5/scripts/package_static_engine.py" \
  "$BUILD_ROOT/godot" "$BUILD_ROOT/godot-ps5-3d-archives.zip" --min-archives 20

rm -rf "$APP"
cp -a "$BUILD_ROOT/PS5-DevBridge/templates/simple-calc" "$APP"
cd "$APP"

export PS5_OPENGL_PREFIX="$BUILD_ROOT/ps5-gpu-opengl/ps5-opengl-sdk-1.0.2/sdk"
bash tools/prepare-opengl.sh

python3 "$FORK_ROOT/godot-ps5/scripts/stage_native_link.py" \
  --godot "$BUILD_ROOT/godot" \
  --app "$APP" \
  --entry "$FORK_ROOT/godot-ps5/native/gles3_canvas_main.cpp"

# PS5 homebrew apps (eboot.bin) are killed with SYSTEM_ILLEGAL_FUNCTION_CALL (SIGSYS)
# if they execute raw `0f 05` syscall instructions outside libkernel.so.
# ps5-payload-sdk's static libc.a contains raw-syscall wrappers in mman.o (mmap/mprotect),
# mount.o, and syscalls.o. Replace the symlink with a stripped copy so mmap/mprotect
# dynamically import from libkernel.so instead.
LIBC_SRC="$(readlink -f godot-libs/runtime/libc.a)"
rm -f godot-libs/runtime/libc.a
cp "$LIBC_SRC" godot-libs/runtime/libc.a
llvm-ar-18 d godot-libs/runtime/libc.a mman.o mount.o syscalls.o

cp "$FORK_ROOT/godot-ps5/engine/platform/ps5/graphics_hooks_ps5.h" src/godot-smoke/
cp src/platform/ps5/display_egl.cpp src/platform/ps5/system.cpp src/godot-smoke/

python3 - "$APP" "$TITLE_ID" "$CONTENT_ID" "$TITLE_NAME" "$CONTENT_VERSION" << 'PYEOF'
import json, sys
from pathlib import Path

app = Path(sys.argv[1])
title_id, content_id, title_name, version = sys.argv[2:6]

s = app / "src/godot-smoke/system.cpp"
t = s.read_text()
if "void hui_release_splash(void) {}" not in t:
    t += (
        '\n#include <errno.h>\n'
        'extern "C" void hui_release_splash(void) {}\n'
        'extern "C" long syscall(long, ...) { errno = ENOSYS; return -1; }\n'
        'extern "C" int mkfifo(const char *, unsigned int) { errno = ENOSYS; return -1; }\n'
    )
    s.write_text(t)

gm = app / "GNUmakefile"
txt = gm.read_text()
txt = txt.replace(
    "APP_ASSETS := assets\n",
    "APP_ASSETS := assets\n"
    "APP_DEFINITIONS := GL_GLEXT_PROTOTYPES\n"
    "APP_INCLUDE_PATHS := src .deps/ps5-opengl/current/include\n"
    "APP_IMPORT_STUBS := .deps/ps5-opengl/current/lib/libSceAgc.so .deps/ps5-opengl/current/lib/libSceAgcDriver.so\n"
)
txt = txt.replace(
    "APP_STATIC_ARCHIVES := ",
    "APP_STATIC_ARCHIVES := .deps/ps5-opengl/libps5opengl-group.a "
)
gm.write_text(txt)

p_path = app / "sce_sys/param.json"
p = json.loads(p_path.read_text())
p.update(
    titleId=title_id,
    contentId=content_id,
    conceptId=title_id[-5:],
    contentVersion=version,
)
p["localizedParameters"]["en-US"]["titleName"] = title_name
p_path.write_text(json.dumps(p, indent=2) + "\n")
PYEOF

mkdir -p assets/godot
if [ -f "$FORK_ROOT/godot-ps5/samples/pong-smoke/pong.pck" ]; then
  cp "$FORK_ROOT/godot-ps5/samples/pong-smoke/pong.pck" assets/godot/visual-smoke.pck
fi

# First pass produces build/llvm-pie.elf so weak TLS hooks can be resolved cleanly.
USE_CCACHE=0 make > "$LOG" 2>&1 || true
python3 "$FORK_ROOT/godot-ps5/scripts/resolve_weak_tls.py" \
  --elf build/llvm-pie.elf \
  --build-sh tools/build.sh
USE_CCACHE=0 make > "$LOG" 2>&1

mkdir -p "$FORK_ROOT/build"
rm -rf "$FORK_ROOT/build/$TITLE_ID" "$FORK_ROOT/build/$TITLE_ID.zip"
cp -a "dist/$TITLE_ID" "$FORK_ROOT/build/$TITLE_ID"
cp -a "dist/$TITLE_ID.zip" "$FORK_ROOT/build/$TITLE_ID.zip"

tail -n 12 "$LOG"
ls -lh "$FORK_ROOT/build/$TITLE_ID.zip"
