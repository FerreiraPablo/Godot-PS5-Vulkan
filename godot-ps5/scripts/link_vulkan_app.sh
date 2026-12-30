#!/usr/bin/env bash
# Link Godot 4.7.2 PS5 static archives with PS5_Vulkan's RADV 1.4 + libps5platform.a
# into a signed PS5 homebrew title folder + ZIP (default PPSA99849).
set -euo pipefail

VK_ROOT="${VK_ROOT:-$HOME/ps5-vulkan-build/PS5_Vulkan}"
GODOT_VK="${GODOT_VK:-$HOME/godot-ps5-vulkan-build/godot}"
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
FORK_ROOT="${FORK_ROOT:-$(cd -- "$SCRIPT_DIR/../.." && pwd)}"
RADV_ARCHIVE="${RADV_ARCHIVE:-$VK_ROOT/.deps/native/radv-release/lib/libvulkan_radeon.ps5.a}"
TITLE_ID="${TITLE_ID:-PPSA99849}"
CONTENT_ID="${CONTENT_ID:-UP9000-PPSA99849_00-GODOTPS5RUNTIME0}"
TITLE_NAME="${TITLE_NAME:-Godot PS5 Runtime}"
CONTENT_VERSION="${CONTENT_VERSION:-01.000.000}"
DATA_DIR="${DATA_DIR:-/data/GodotPS5}"
EMBED_PCK="${EMBED_PCK:-}"
EMBED_PCK_NAME="${EMBED_PCK_NAME:-game.pck}"
OUT_DIR="${OUT_DIR:-$FORK_ROOT/build}"

sdk_root="$VK_ROOT/.deps/native/ps5-payload-sdk"
native="$VK_ROOT/tooling/native"
work="$HOME/godot-ps5-vulkan-build/link"
tool="$VK_ROOT/build/host/ps5-native-tool"
module_sdk=0x02000009
companion_sdk=0x08050001
fself_magic=0x1D3D154F

# Ensure host ps5-native-tool and runtime/libc.prx are built in PS5_Vulkan
if [[ ! -x "$tool" ]]; then
  echo "==> Building ps5-native-tool in $VK_ROOT"
  mkdir -p "$VK_ROOT/build/host"
  zlib_root="$VK_ROOT/.deps/native/zlib/root"
  zlib_archive="$(find "$zlib_root" -type f -name libz.a -print -quit)"
  clang++-18 -std=c++20 -O2 -Wall -Wextra \
    -I "$zlib_root/usr/include" \
    "$native/native_app_builder.cpp" "$native/self_container.cpp" \
    "$native/elf_object.cpp" "$native/sce_module_writer.cpp" \
    "$zlib_archive" -o "$tool"
fi
if [[ ! -f "$VK_ROOT/runtime/libc.prx" ]]; then
  echo "==> Building runtime/libc.prx in $VK_ROOT"
  (cd "$VK_ROOT" && USE_CCACHE=0 PS5_CLANG=/usr/bin/clang-18 bash tools/rebuild-libc.sh)
fi

python3 "$FORK_ROOT/godot-ps5/scripts/package_static_engine.py" \
  "$GODOT_VK" "$HOME/godot-ps5-vulkan-build/godot-ps5-vk-archives.zip" --min-archives 20

rm -rf "$work"
mkdir -p "$work/obj" "$work/stubs" "$work/src"

cc() { PS5_PAYLOAD_SDK="$sdk_root" PS5_CLANG=/usr/bin/clang-18 sh "$VK_ROOT/tooling/prospero-clang18" "$@"; }

cp "$FORK_ROOT/godot-ps5/native/vulkan_main.cpp" "$work/src/main.cpp"
cp "$FORK_ROOT/godot-ps5/engine/platform/ps5/pck_locator.hpp" "$work/src/"
cp "$FORK_ROOT/godot-ps5/engine/platform/ps5/pck_launch_config.hpp" "$work/src/"

# Compile launcher + CRT (strip optional weak jb_startup_mark if present in CRT)
cp "$native/app_crt.cpp" "$work/src/app_crt.cpp"
python3 - "$work/src/app_crt.cpp" << 'PYEOF'
import re, sys
from pathlib import Path
p = Path(sys.argv[1])
t = p.read_text()
t = t.replace('    void jb_startup_mark(const char*) __attribute__((weak));', '')
t = re.sub(r'if\s*\(\s*jb_startup_mark\s*\)\s*jb_startup_mark\("[^"\n]*"\);', '', t)
p.write_text(t)
PYEOF

main_defs=("-DGODOT_PS5_DATA_DIR_DEFAULT=\"$DATA_DIR\"")
if [[ -n "$EMBED_PCK" ]]; then
  main_defs+=("-DGODOT_PS5_STANDALONE_PCK=\"/app0/assets/godot/$EMBED_PCK_NAME\"")
fi
cc -std=c++20 -O2 -Wall -Wextra -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections \
  "${main_defs[@]}" -I "$work/src" -c "$work/src/main.cpp" -o "$work/obj/main.o"
cc -std=c++20 -O2 -Wall -Wextra -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections \
  -c "$work/src/app_crt.cpp" -o "$work/obj/app_crt.o"
cc -std=c++20 -O2 -Wall -Wextra -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections \
  -c "$native/app_cpp_runtime.cpp" -o "$work/obj/app_cpp_runtime.o"

stub() {
  local library=$1 source=$2
  cc -std=c11 -O2 -fPIC -c "$VK_ROOT/$source" -o "$work/obj/${library}_stub.o"
  "$sdk_root/bin/prospero-lld" --shared -soname "${library}.prx" \
    -o "$work/stubs/${library}.so" "$work/obj/${library}_stub.o"
}
stub libSceAgc vendor/ps5/sdk/stubs/agc_canary_link_stub.c
stub libSceAgcDriver vendor/ps5/sdk/stubs/agc_driver_canary_link_stub.c

# Collect Godot static archives from manifest, replacing libcore with a copy
# stripped of builtin zlib (RADV's --whole-archive already bundles zlib 1.3.1).
mapfile -t godot_archives < <(python3 -c '
import json, sys
from pathlib import Path
g = Path(sys.argv[1])
m = json.loads((g / "godot-ps5-full-manifest.json").read_text())
for rec in m["archives"]:
    print(str(g / rec["path"]))
' "$GODOT_VK")

for idx in "${!godot_archives[@]}"; do
  if [[ "$(basename "${godot_archives[$idx]}")" == libcore.*.a ]]; then
    cp "${godot_archives[$idx]}" "$work/libcore_nozlib.a"
    llvm-ar-18 d "$work/libcore_nozlib.a" \
      adler32.ps5.template_debug.x86_64.o compress.ps5.template_debug.x86_64.o \
      crc32.ps5.template_debug.x86_64.o deflate.ps5.template_debug.x86_64.o \
      gzclose.ps5.template_debug.x86_64.o gzlib.ps5.template_debug.x86_64.o \
      gzread.ps5.template_debug.x86_64.o gzwrite.ps5.template_debug.x86_64.o \
      infback.ps5.template_debug.x86_64.o inffast.ps5.template_debug.x86_64.o \
      inflate.ps5.template_debug.x86_64.o inftrees.ps5.template_debug.x86_64.o \
      trees.ps5.template_debug.x86_64.o uncompr.ps5.template_debug.x86_64.o \
      zutil.ps5.template_debug.x86_64.o 2>/dev/null || true
    godot_archives[$idx]="$work/libcore_nozlib.a"
  fi
done

# Source PS5_Vulkan's radv-link.sh recipe with the unmodified RADV archive
# shellcheck source=/dev/null
source "$VK_ROOT/tools/radv-link.sh"
PS5_CLANG=/usr/bin/clang-18 radv_link_recipe "$VK_ROOT" "$sdk_root" "$RADV_ARCHIVE"

# Provide a stripped static libc.a (no raw 0f 05 syscalls) as final fallback for any
# uncommon POSIX helpers Godot references that libps5platform.a doesn't define.
cp "$sdk_root/target/lib/libc.a" "$work/libc_nosys.a"
llvm-ar-18 d "$work/libc_nosys.a" mman.o mount.o syscalls.o

# Separate --whole-archive "$RADV_ARCHIVE" --no-whole-archive from the grouped libs
# so LLD matches radv-link.sh's exact archive semantics.
radv_group_libs=()
skip_next=0
for tok in "${radv_link_inputs[@]}"; do
  if [[ $skip_next -eq 1 ]]; then
    skip_next=0
    continue
  fi
  if [[ "$tok" == "--whole-archive" ]]; then
    skip_next=1
    continue
  fi
  if [[ "$tok" == "--no-whole-archive" || "$tok" == "--start-group" || "$tok" == "--end-group" ]]; then
    continue
  fi
  radv_group_libs+=("$tok")
done

extra_defsyms=(
  --defsym=ZSTD_trace_compress_begin=0
  --defsym=ZSTD_trace_compress_end=0
  --defsym=ZSTD_trace_decompress_begin=0
  --defsym=ZSTD_trace_decompress_end=0
  --defsym=_ZTHN14ResourceLoader12load_nestingE=0
  --defsym=__dlopen=0
  --defsym=__dlsym=0
  --defsym=__dladdr=0
  --defsym=__dlclose=0
  --defsym=__dlerror=0
)

: > "$work/weak_nulls.rsp"

run_link() {
  "$sdk_root/bin/prospero-lld" "${radv_linker_script[@]}" --eh-frame-hdr \
    "${radv_link_flags[@]}" "${extra_defsyms[@]}" @"$work/weak_nulls.rsp" \
    --version-script "$native/app-symbols.map" --exclude-libs=ALL \
    -e _start -o "$work/llvm-pie.elf" \
    "$work/obj/app_crt.o" "$work/obj/app_cpp_runtime.o" "$work/obj/main.o" \
    "$work/stubs/libSceAgc.so" "$work/stubs/libSceAgcDriver.so" \
    --whole-archive "$RADV_ARCHIVE" --no-whole-archive \
    --start-group "${godot_archives[@]}" "${radv_group_libs[@]}" "$work/libc_nosys.a" --end-group \
    --as-needed "$sdk_root"/target/lib/*.so
}

echo "==> Pass 1 link (collecting unresolved weak symbols)"
run_link

# Bind every WEAK UND symbol in llvm-pie.elf that is NOT exported by any SDK/AGC stub
# (Mesa's generated weak dispatch slots + optional C++ _ZTH* TLS init hooks) to 0,
# matching standard ELF weak-undefined = NULL semantics so ps5-native-tool doesn't try
# to import them from PS5 system libraries.
python3 - "$work/llvm-pie.elf" "$sdk_root/target/lib" "$work/stubs" "$work/weak_nulls.rsp" << 'PYEOF'
import glob, os, re, subprocess, sys

elf, sdk_lib, stub_dir, out_rsp = sys.argv[1:5]
sdk_exports = set()
for so in glob.glob(os.path.join(sdk_lib, "*.so")) + glob.glob(os.path.join(stub_dir, "*.so")):
    r = subprocess.run(["llvm-nm-18", "-D", "--defined-only", so], text=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    for line in r.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 3:
            sdk_exports.add(parts[-1])

out = subprocess.check_output(["llvm-readelf-18", "--dyn-syms", "--wide", elf], text=True)
row = re.compile(r"^\s*\d+:\s+[0-9a-fA-F]+\s+\d+\s+\S+\s+(?P<bind>\S+)\s+\S+\s+(?P<sec>\S+)\s+(?P<name>\S+)")
weak_nulls = set()
for line in out.splitlines():
    m = row.match(line)
    if not m or m.group("sec") != "UND" or m.group("bind") != "WEAK":
        continue
    name = m.group("name").split("@", 1)[0]
    if name not in sdk_exports:
        weak_nulls.add(name)

with open(out_rsp, "w") as f:
    for name in sorted(weak_nulls):
        f.write(f"--defsym={name}=0\n")
print(f"==> Bound {len(weak_nulls)} unresolved weak symbols to null in {out_rsp}")
PYEOF

if [[ -s "$work/weak_nulls.rsp" ]]; then
  echo "==> Pass 2 link (resolving weak symbols to null)"
  run_link
fi

echo "==> Converting ELF -> PS5 eboot.elf"
"$tool" link --in "$work/llvm-pie.elf" --out "$work/eboot.elf" \
  --stub-dir "$sdk_root/target/lib" \
  --stub "$work/stubs/libSceAgc.so" \
  --stub "$work/stubs/libSceAgcDriver.so" \
  --module-sdk "$module_sdk" --companion-sdk "$companion_sdk" \
  --heap-size 0xffffffffffffffff --file-name eboot.elf

app="$OUT_DIR/$TITLE_ID"
rm -rf "$app" "$OUT_DIR/$TITLE_ID.zip"
mkdir -p "$app/sce_sys" "$app/sce_module" "$app/assets/godot"

echo "==> Signing eboot.bin"
"$tool" self --sign --in "$work/eboot.elf" --out "$app/eboot.bin" --magic "$fself_magic"
cp "$VK_ROOT/runtime/libc.prx" "$app/sce_module/libc.prx"
"$tool" self --inspect --file "$app/sce_module/libc.prx"
"$tool" self --inspect --file "$app/eboot.bin"

# Icon, optional 4K BC7 splash screens (pic0.dds + pic1.dds), & param.json
if [[ -n "${APP_ICON:-}" && -f "$APP_ICON" ]]; then
  cp "$APP_ICON" "$app/sce_sys/icon0.png"
elif [[ -f "$FORK_ROOT/godot-ps5/assets/icon0.png" ]]; then
  cp "$FORK_ROOT/godot-ps5/assets/icon0.png" "$app/sce_sys/icon0.png"
elif [[ -f "$VK_ROOT/sce_sys/icon0.png" ]]; then
  cp "$VK_ROOT/sce_sys/icon0.png" "$app/sce_sys/icon0.png"
fi
if [[ -n "${APP_PIC0:-}" && -f "$APP_PIC0" && -n "${APP_PIC1:-}" && -f "$APP_PIC1" ]]; then
  cp "$APP_PIC0" "$app/sce_sys/pic0.dds"
  cp "$APP_PIC1" "$app/sce_sys/pic1.dds"
fi
bash "$VK_ROOT/tools/validate-assets.sh" "$app/sce_sys"

python3 - "$VK_ROOT/sce_sys/param-radv.json" "$app/sce_sys/param.json" "$TITLE_ID" "$CONTENT_ID" "$TITLE_NAME" "$CONTENT_VERSION" << 'PYEOF'
import json, sys
from pathlib import Path
src, dst, tid, cid, name, ver = sys.argv[1:7]
p = json.loads(Path(src).read_text())
p.update(titleId=tid, contentId=cid, conceptId=tid[-5:], contentVersion=ver, masterVersion="01.00")
p["localizedParameters"] = {"defaultLanguage": "en-US", "en-US": {"titleName": name}}
Path(dst).write_text(json.dumps(p, indent=2) + "\n")
PYEOF

if [[ -n "$EMBED_PCK" ]]; then
  cp "$EMBED_PCK" "$app/assets/godot/$EMBED_PCK_NAME"
elif [[ -f "$FORK_ROOT/godot-ps5/samples/pong-smoke/pong.pck" ]]; then
  cp "$FORK_ROOT/godot-ps5/samples/pong-smoke/pong.pck" "$app/assets/godot/visual-smoke.pck"
fi

# Zip folder
python3 - "$OUT_DIR" "$TITLE_ID" << 'PYEOF'
import os, sys, zipfile
from pathlib import Path
b, tid = Path(sys.argv[1]), sys.argv[2]
app_dir = b / tid
zp = b / f"{tid}.zip"
with zipfile.ZipFile(zp, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=1) as zf:
    for root, _, files in os.walk(app_dir):
        for fn in sorted(files):
            full = Path(root) / fn
            zf.write(full, f"{tid}/{full.relative_to(app_dir).as_posix()}")
print(f"Wrote {zp} ({zp.stat().st_size:,} bytes)")
PYEOF
