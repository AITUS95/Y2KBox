#!/usr/bin/env bash
set -euo pipefail

# Build Y2KBox Windows XP Guest Tools (y2kbox_gpu.dll + Y2KBoxTools.exe)
# and package them into y2kbox-tools.iso.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_DIR="${1:-build/guest-tools}"
CC="${MINGW_I686_CC:-i686-w64-mingw32-gcc}"
OBJDUMP="${MINGW_I686_OBJDUMP:-i686-w64-mingw32-objdump}"

mkdir -p "$OUT_DIR"

COMMON_CFLAGS=(
    -O2
    -Wall
    -Wextra
    -Werror
    -D_WIN32_WINNT=0x0501
    -DWINVER=0x0501
    -static-libgcc
)

echo "[guest-tools] Compiling y2kbox_gpu.dll with $CC..."
"$CC" "${COMMON_CFLAGS[@]}" \
    -shared \
    -Wl,--subsystem,windows:5.01 \
    -o "$OUT_DIR/y2kbox_gpu.dll" \
    "$SCRIPT_DIR/y2kbox_gpu.c" \
    "$SCRIPT_DIR/y2kbox_gpu_patch.c" \
    "$SCRIPT_DIR/y2kbox_d3d9_trace.c" \
    "$SCRIPT_DIR/y2kbox_d3d9_dev_trace.c" \
    "$SCRIPT_DIR/y2kbox_vmport_client.c" \
    -lkernel32 -luser32

echo "[guest-tools] Compiling Y2KBoxTools.exe with $CC..."
"$CC" "${COMMON_CFLAGS[@]}" \
    -mwindows \
    -Wl,--subsystem,windows:5.01 \
    -o "$OUT_DIR/Y2KBoxTools.exe" \
    "$SCRIPT_DIR/y2kbox_tools_installer.c" \
    "$SCRIPT_DIR/y2kbox_d3d9_probe.c" \
    "$SCRIPT_DIR/y2kbox_dll_deploy.c" \
    "$SCRIPT_DIR/y2kbox_vmport_client.c" \
    -lkernel32 -luser32 -lgdi32 -ladvapi32

if command -v "$OBJDUMP" >/dev/null 2>&1; then
    echo "[guest-tools] Verifying Windows XP PE32 imports..."
    for bin in "$OUT_DIR/y2kbox_gpu.dll" "$OUT_DIR/Y2KBoxTools.exe"; do
        imports="$("$OBJDUMP" -p "$bin" | awk '/DLL Name:/ {print tolower($3)}' | sort -u)"
        echo "  $(basename "$bin") imports: $(echo "$imports" | tr '\n' ' ')"
        for dll in $imports; do
            case "$dll" in
                kernel32.dll|user32.dll|gdi32.dll|advapi32.dll|msvcrt.dll)
                    ;;
                *)
                    echo "ERROR: $bin depends on non-inbox Windows XP DLL: $dll" >&2
                    exit 1
                    ;;
            esac
        done
    done
fi

cat > "$OUT_DIR/AUTORUN.INF" <<'EOF'
[AutoRun]
open=Y2KBoxTools.exe
label=Y2KBox Guest Tools
EOF

cat > "$OUT_DIR/README.txt" <<'EOF'
Y2KBox Windows XP Guest Tools - GPU Compatibility Helper
========================================================

Run Y2KBoxTools.exe inside Windows XP and click "Install / Update" once.

What this does:
- Keeps your stock VMware SVGA II driver (PCI 15AD:0405, VMware Tools 10.0.12)
  completely untouched.
- Installs y2kbox_gpu.dll in System32 and registers it via Windows XP
  AppInit_DLLs (never modifies system d3d9.dll or triggers Windows File
  Protection).
- Reports the GPU identity selected in Y2KBox (Settings > Display) to
  Direct3D 9, Direct3D 8, DirectDraw 7, and EnumDisplayDevices callers so
  XP-era games with strict GPU whitelists automatically enable full hardware
  3D acceleration.

To switch GPU profiles (NVIDIA GeForce 6800 GT / ATI Radeon X1300 / Native):
- Open Settings > Display in Y2KBox and pick a profile.
- Launch your game again (no Windows XP reboot required).

To uninstall:
- Run Y2KBoxTools.exe and click "Uninstall".
EOF

echo "[guest-tools] Building $OUT_DIR/y2kbox-tools.iso..."
python3 "$SCRIPT_DIR/build_guest_tools_iso.py" \
    --out "$OUT_DIR/y2kbox-tools.iso" \
    --volume-id "Y2KBOX_TOOLS" \
    "Y2KBoxTools.exe=$OUT_DIR/Y2KBoxTools.exe" \
    "y2kbox_gpu.dll=$OUT_DIR/y2kbox_gpu.dll" \
    "AUTORUN.INF=$OUT_DIR/AUTORUN.INF" \
    "README.txt=$OUT_DIR/README.txt"

ls -lh "$OUT_DIR/y2kbox_gpu.dll" "$OUT_DIR/Y2KBoxTools.exe" "$OUT_DIR/y2kbox-tools.iso"
