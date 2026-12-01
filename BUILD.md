# Building PiPod

Two builds exist:

- **This repo** (Pico SDK + CMake): the working firmware, the UF2s in `dist/`,
  host tests and the simulator.
- **362-final-project** (PlatformIO): the final project the code is being
  ported into. See [PLAN.md](PLAN.md).

All commands are for Git Bash on Windows unless marked PowerShell.

## 1. Firmware (this repo)

Toolchain, all already under `tools/` on the dev machine (git-ignored):

- Arm GNU toolchain 14.2: `tools/arm-gnu`
- Pico SDK 2.3.1: `tools/pico-sdk`
- picotool: `tools/picotool`
- MSYS2 UCRT64 for `mingw32-make` and host gcc: `C:/msys64/ucrt64/bin`

Configure once:

```sh
export PATH=/c/msys64/ucrt64/bin:$PATH
cmake -S . -B build_audio -G "MinGW Makefiles" \
  -DCMAKE_MAKE_PROGRAM=C:/msys64/ucrt64/bin/mingw32-make.exe \
  -DPICO_SDK_PATH=D:/362Project/tools/pico-sdk \
  -DPICO_TOOLCHAIN_PATH=D:/362Project/tools/arm-gnu \
  -DPICO_PLATFORM=rp2350-arm-s \
  -DPICO_BOARD=proton \
  -DPICO_BOARD_HEADER_DIRS=D:/362Project/boards \
  -DPIPOD_PINS=BREADBOARD
```

(Ninja works too; see README.md.)

Build:

```sh
cmake --build build_audio --target pipod_st7796 -j8
```

Output: `build_audio/apps/pipod/pipod_st7796.uf2` (also `.bin` and `.elf`).
Copy it to `dist/` when it is a release candidate.

Options:

| CMake option | Effect |
|---|---|
| `-DPIPOD_TOUCH_DEBUG=1` | Print every MPR121 channel-mask change and the matching wheel pad number on UART0 |
| `-DPIPOD_PINS=BREADBOARD` | Pin map `boards/pipod_breadboard_pins.h` (the only map right now) |

Other targets: `pipod` (older ILI9341 image), `display_test`, `spi_overclock`,
`motion_test`, `sd_test`, `hw_test`, `touchpad_test`.

**Size limit:** the song pack starts at flash offset `0x100000`, so the
firmware image (`.bin`) must stay under 1,048,576 bytes. The 17:46 build of
`pipod_st7796` is about 993 KB. Check the `.bin` size after every build.

**Windows note:** keep the build folder on a short path such as
`D:/362Project/build_*`. A build under the long `%TEMP%` path crashed the
linker on the boot2 step.

## 2. Flashing

1. Hold BOOTSEL, plug in USB, and drag `dist/pipod_st7796.uf2` onto the RP2350 drive.
2. Song pack, only once or when the songs change: drag `dist/test_songs.uf2`
   onto the drive. It is written at `0x100000`, and re-flashing the firmware
   does not erase it.

To make your own pack:

```sh
py scripts/pack_media.py --in <folder> --out my_songs.bin --uf2 my_songs.uf2
```

The pack holds up to 14 MB. Without a pack the firmware tries the SD card.
With neither, it shows an empty library.

## 3. Serial log

The firmware prints on **UART0: GP0 TX, GP1 RX, 115200 8N1**. There is no
USB CDC. Use a USB-UART adapter or the debug probe's UART: probe RX to GP0
and common GND.

Useful boot lines:

- `[mpr121] ACK at 0x5B` and `reset CDT=0x24`: touch controller found.
- `[input] WARNING: MPR121 not found`: wrong address or wiring.
- `[touch] ch mask ...`: only with `PIPOD_TOUCH_DEBUG=1`.
- Player and DAC status lines after a track starts.

## 4. Host tests (no board)

```sh
CC=C:/msys64/ucrt64/bin/gcc
# click wheel
$CC -std=c11 -O2 -Wall -Wextra -Ilib/input -Iboards lib/input/test/clickwheel_host_test.c lib/input/input_clickwheel.c -lm -o build_audio/clickwheel_host_test.exe && ./build_audio/clickwheel_host_test.exe
# audio
INC='-Ilib/audio -Ilib/media -Ithird_party/minimp3'
$CC -std=c11 -O2 -Wall -Wextra -Werror $INC lib/audio/test/wav_host_test.c lib/audio/wav.c lib/audio/decoder.c -o build_audio/wav_host_test.exe && ./build_audio/wav_host_test.exe
$CC -std=c11 -O2 -Wall -Wextra -Werror $INC lib/audio/test/mp3_host_test.c lib/audio/wav.c lib/audio/decoder.c lib/media/media_meta*.c -o build_audio/mp3_host_test.exe && ./build_audio/mp3_host_test.exe test_media/mp3_v23_id3v1_apic.mp3
```

More detail: `lib/audio/test/README.md`, and the other tests under
`lib/*/test/`. These tests do not cover PIO/DMA timing, DAC registers or
analog audio.

## 5. Simulator (no board)

```sh
bash sim/build.sh            # 320x240 UI scenario -> sim/out/*.png
bash sim/build.sh --st7796   # 480x320 layout (the real panel)
bash sim/build.sh --media    # media-pack scenario (needs py/python)
```

See `sim/README.md`.

## 6. PlatformIO (362-final-project)

In `D:\362FinalProject`, from the PlatformIO toolbar or PowerShell:

```powershell
pio run
```

```powershell
pio run -t upload
```

- `platformio.ini` pins Pico SDK 2.3.1 (`maxgerhardt/pico-sdk` at commit
  `287a954`) on the course's proton platform.
- `sdk_paths.py` and `sdk_link.py` adapt that platform's builder (written for
  SDK 2.2) to 2.3.1. They add the xip_cache include, wrap the renamed boot2
  pad script, and switch to the new split linker scripts. Don't remove them.
- FatFS comes from `lib_deps`.
- `lib/ui/library.json` stops the generated asset `.c` files compiling twice.
- PlatformIO does not check the 1 MB firmware limit. Watch the `Flash:` line.
- The song pack is flashed separately (step 2).

## 7. Commits

Build folders (`build_*/`), logs and `sim/out/` are git-ignored. Only the
UF2s in `dist/` are tracked.
