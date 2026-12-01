#!/usr/bin/env bash
# Host build for the UI simulator (Windows / Git Bash, MSYS2 UCRT64 gcc).
#
# Compiles the REAL lib/ui + lib/gfx + fonts + demo assets + apps/pipod, the
# media pack/library code, and the Pico SDK / ILI9341 stubs from sim/stub/,
# then runs the scripted scenario unless --no-run is passed.
#
#   ./sim/build.sh              build + run the UI scenario at 320x240 (screenshots 01..10)
#   ./sim/build.sh --st7796     build + run the UI scenario at 480x320 (docs/screenshots/480x320)
#   ./sim/build.sh --media      build + run the media-pack scenario (11..15)
#   ./sim/build.sh --no-run     build only
#
# --st7796 compiles the whole stack (lib/ui, lib/gfx, display.h) with
# -DPIPOD_DISPLAY_ST7796=1, exactly like the firmware target, and swaps the
# host driver stub (st7796_sim.c) and the captured framebuffer size.
#
# --media packs test_media/ with scripts/pack_media.py (generating the test
# media first when it is missing), loads the pack into the host flash image at
# MEDIA_PACK_OFFSET and drives the UI with media_library_ui().
#
# Warnings in sim/ sources fail the build; warnings in real lib/ sources are
# printed (and counted) but never stop it, because they are not ours to fix.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CC="${CC:-C:/msys64/ucrt64/bin/gcc}"
# Resolve a working Python 3: the Windows Store "python" alias is a stub that
# exits non-zero, so probe the usual launchers before using it.
PYTHON="${PYTHON:-python}"
if ! "$PYTHON" -c "import sys" >/dev/null 2>&1; then
    for candidate in py python3; do
        if "$candidate" -c "import sys" >/dev/null 2>&1; then
            PYTHON="$candidate"
            break
        fi
    done
fi
OUT="$ROOT/sim/out"
OBJ="$OUT/obj"

MODE="ui"
NO_RUN=0
SIZE="320"
for arg in "$@"; do
    case "$arg" in
        --media) MODE="media" ;;
        --st7796) SIZE="480" ;;
        --no-run) NO_RUN=1 ;;
        *) echo "unknown argument: $arg" >&2; exit 2 ;;
    esac
done

CFLAGS=(-std=c11 -O2 -Wall -Wextra)
if [ "$SIZE" = "480" ]; then
    CFLAGS+=(-DPIPOD_DISPLAY_ST7796=1)
    SHOT_DIR="$ROOT/docs/screenshots/480x320"
    OBJ="$OUT/obj480"
    DRIVER_STUB="$ROOT/sim/stub/st7796_sim.c"
    SIZE_TAG="480x320 (ST7796)"
else
    CFLAGS+=(-DPIPOD_DISPLAY_ST7796=0)
    SHOT_DIR="$ROOT/docs/screenshots"
    OBJ="$OUT/obj320"
    DRIVER_STUB="$ROOT/sim/stub/ili9341_sim.c"
    SIZE_TAG="320x240 (ILI9341)"
fi
INCLUDES=(
    -I"$ROOT/lib/ui"
    -I"$ROOT/lib/ui/assets"
    -I"$ROOT/lib/gfx"
    -I"$ROOT/lib/gfx/fonts"
    -I"$ROOT/lib/display"
    -I"$ROOT/lib/ui_demo_assets"
    -I"$ROOT/lib/media"
    -I"$ROOT/lib/media/host"
    -I"$ROOT/lib/flashstream"
    -I"$ROOT/third_party/tjpgd"
    -I"$ROOT/apps/pipod"
    -I"$ROOT/sim/stub"
    -I"$ROOT/sim"
)

SIM_SOURCES=(
    "$ROOT/sim/ui_sim.c"
    "$ROOT/sim/stub/sdk_stub.c"
    "$DRIVER_STUB"
    "$ROOT/sim/stub/linker_symbols.c"
)

LIB_SOURCES=(
    "$ROOT/lib/ui/ui_anim.c"
    "$ROOT/lib/ui/ui_core.c"
    "$ROOT/lib/ui/ui_menu.c"
    "$ROOT/lib/ui/ui_nowplaying.c"
    "$ROOT/lib/ui/ui_settings.c"
    "$ROOT/lib/ui/ui_shared.c"
    "$ROOT/lib/ui/ui_widgets.c"
    "$ROOT/lib/ui/assets/ui_assets_build.c"
    "$ROOT/lib/gfx/gfx.c"
    "$ROOT/lib/gfx/gfx_render.c"
    "$ROOT/lib/gfx/fonts/font_inter_12.c"
    "$ROOT/lib/gfx/fonts/font_inter_14.c"
    "$ROOT/lib/gfx/fonts/font_inter_16sb.c"
    "$ROOT/lib/gfx/fonts/font_inter_20b.c"
    "$ROOT/lib/gfx/fonts/font_inter_28b.c"
    "$ROOT/lib/gfx/fonts/font_inter_16.c"
    "$ROOT/lib/gfx/fonts/font_inter_18.c"
    "$ROOT/lib/gfx/fonts/font_inter_22sb.c"
    "$ROOT/lib/ui_demo_assets/art_0.c"
    "$ROOT/lib/ui_demo_assets/art_1.c"
    "$ROOT/lib/ui_demo_assets/art_2.c"
    "$ROOT/lib/ui_demo_assets/art_3.c"
    "$ROOT/lib/ui_demo_assets/art_4.c"
    "$ROOT/lib/ui_demo_assets/art_5.c"
    "$ROOT/lib/ui_demo_assets/demo_art.c"
    "$ROOT/apps/pipod/sim_library.c"
    "$ROOT/apps/pipod/sim_player.c"
    "$ROOT/lib/media/media_library.c"
    "$ROOT/lib/media/media_pack.c"
    "$ROOT/lib/media/media_cache.c"
    "$ROOT/lib/media/media_meta.c"
    "$ROOT/lib/media/media_meta_flac.c"
    "$ROOT/lib/media/media_meta_mp3.c"
    "$ROOT/lib/media/media_meta_ogg.c"
    "$ROOT/lib/media/media_meta_util.c"
    "$ROOT/lib/media/media_meta_wav.c"
    "$ROOT/lib/media/media_art.c"
    "$ROOT/lib/media/host/media_flash_host.c"
    "$ROOT/third_party/tjpgd/tjpgd.c"
)

mkdir -p "$OBJ" "$ROOT/docs/screenshots" "$SHOT_DIR" "$OUT"

if [ "$MODE" = "media" ]; then
    if [ ! -f "$ROOT/test_media/expected.tsv" ]; then
        echo "== generating test_media/ (scripts/gen_test_media.py)"
        (cd "$ROOT" && "$PYTHON" -I scripts/gen_test_media.py)
    fi
    echo "== packing test_media/ with scripts/pack_media.py"
    (cd "$ROOT" && "$PYTHON" -I scripts/pack_media.py --in test_media \
        --out sim/out/test_media.pack)
fi

sim_warnings=0
lib_warnings=0
OBJECTS=()

compile_group() {
    local group="$1"        # "sim" or "lib"
    shift
    local src obj log
    for src in "$@"; do
        obj="$OBJ/$(basename "${src%.c}").o"
        log="$OBJ/$(basename "${src%.c}").log"
        if ! "$CC" "${CFLAGS[@]}" "${INCLUDES[@]}" -c "$src" -o "$obj" 2>"$log"; then
            echo "error: failed to compile $src" >&2
            cat "$log" >&2
            exit 1
        fi
        if grep -q "warning:" "$log"; then
            echo "--- warnings in $group source: ${src#"$ROOT/"}"
            cat "$log"
            if [ "$group" = "sim" ]; then
                sim_warnings=$((sim_warnings + 1))
            else
                lib_warnings=$((lib_warnings + 1))
            fi
        fi
        rm -f "$log"
        OBJECTS+=("$obj")
    done
}

echo "== panel: $SIZE_TAG"
echo "== compiling sim sources (must be warning-free)"
compile_group sim "${SIM_SOURCES[@]}"
echo "== compiling real lib/app sources (warnings reported only)"
compile_group lib "${LIB_SOURCES[@]}"

echo "== linking $OUT/ui_sim.exe"
"$CC" -o "$OUT/ui_sim.exe" "${OBJECTS[@]}" -lm

echo "== warnings: sim=$sim_warnings lib=$lib_warnings"
if [ "$sim_warnings" -ne 0 ]; then
    echo "error: sim/ sources produced warnings" >&2
    exit 1
fi

if [ "$NO_RUN" -eq 1 ]; then
    echo "== build only (--no-run)"
    exit 0
fi

cd "$ROOT"
if [ "$MODE" = "media" ]; then
    echo "== running media-pack scenario"
    "$OUT/ui_sim.exe" --media
else
    echo "== running UI scenario"
    "$OUT/ui_sim.exe"
fi
