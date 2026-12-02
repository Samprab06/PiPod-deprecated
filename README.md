# PiPod

PiPod is a click-wheel music player for the Purdue Proton (RP2350B). It plays
WAV and MP3 from a microSD card or a flash song pack through a TLV320DAC3100,
with an ST7796 480×320 display. The older ILI9341 320×240 target also builds.

The canonical wiring, gestures and build notes are in
[docs/breadboard_pinout.md](docs/breadboard_pinout.md). The pin map itself is
[boards/pipod_breadboard_pins.h](boards/pipod_breadboard_pins.h).

## Latest firmware

- **Boot screen.** PiPod shows startup status before the microSD or flash
  library scan and while audio initializes.
- **Touch wheel.** The firmware discovers the MPR121 at 0x5A–0x5D, retries
  at 100 kHz if needed, and uses touch/release thresholds of 20/12. The wheel
  stays at 10 ticks per turn. Capture timestamps, adjacent-pad interpolation
  during scrolling, and improved frame pacing reduce jumps and delays.
- **Playback errors.** Now Playing retains the selected song title and
  distinguishes an unavailable SD card, unreadable track, unsupported file
  or sample rate, DAC communication failure, and speaker power fault.
- **Lyrics.** Put a UTF-8 `.lrc` file beside an SD track with the same base
  name, such as `Song.mp3` and `Song.lrc`. Each cue goes on its own line,
  for example `[00:12.50]First line`. The line on Now Playing follows
  playback and seeking. Files must be under 12 KiB with up to 384 cues.
  The display uses an ASCII font.
- **Album art.** The scanner keeps looking through an album until it finds a
  decodable embedded cover. Use a baseline JPEG for best compatibility.
  PNG and progressive JPEG can fall back to the placeholder. The first
  boot of this firmware rebuilds the old library cache.
- **Headphones and speaker.** The DAC polls jack status over I²C and switches
  outputs with mute and settle sequencing. The headphone-to-speaker handoff
  was confirmed on the breadboard. Headphone routing remains a regression
  check for the PlatformIO port.
- **Menus.** Settings, About, and the wheel volume action were removed.
  Now Playing keeps scrubbing, and the center and bottom taps are
  context-sensitive.
- **Bench tools and migration.** CMake builds an on-screen touch tester and
  a DAC I²C tester. [PLAN.md](PLAN.md) covers the phased PlatformIO port,
  the files to stage in each phase, and tactile switch mounting options.

## Wiring

### ST7796S 3.5 inch display (primary, `pipod_st7796`)

| display pin | proton |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCL | GP2 (SPI0 SCK) |
| SDA | GP3 (SPI0 MOSI) |
| RESET | GP5 |
| DC | GP4 |
| CS | GP14 |
| BL | 3V3 (always on, no PWM) |
| SDO / SDA-0 | NC (no MISO/readback) |

The ILI9341 `pipod` image uses the same five SPI0/control pins at 320x240, with
MISO and LED/BL unconnected (BL to 3V3).

### DFRobot DFR0129 MPR121 8-pad wheel

| module pin | proton |
|---|---|
| VIN | **3V3** (its SDA/SCL pull-ups go to VIN; never 5 V) |
| GND | GND |
| SDA | GP6 (I2C1) |
| SCL | GP7 (I2C1) |
| IRQ | GP12 |
| ADDR | unconnected (board pull-up: address 0x5B) |

The wheel cable is plugged in **reversed**: wheel pad n goes to MPR121 channel
11-n. Pad 0 is at the top and Pad 4 is at the bottom on the breadboard.
Cable Pad 8 maps to ELE3, the logical center input.

### Adafruit TLV320DAC3100 (product 6309), address 0x18

| module pin | proton |
|---|---|
| VIN | **VBUS / 5 V** |
| GND | GND |
| SDA | GP16 (I2C0) |
| SCL | GP17 (I2C0) |
| RST | GP15 |
| DIN | GP18 (I2S data) |
| WSEL / LRCLK | GP19 |
| BCK | GP20 |
| IO (INT1 / GPIO1) | Optional GP13 connection. The firmware polls over I²C. |
| MCK, MIC, BIAS, AIN | NC |

Wire a 4-8 ohm speaker across SPK+/SPK- (bridge output, neither lead to ground).
The 3.5 mm jack selects headphones on insertion and switches back to the
speaker on removal.

### microSD (SPI1)

| module pin | proton |
|---|---|
| VCC | **5 V (VBUS)** on the regulated module (3V3 for a bare module) |
| GND | GND |
| MISO / DO | GP8 |
| CS / SS | GP9 |
| SCK / CLK | GP10 |
| MOSI / DI | GP11 |
| CD | NC |

### Proton on-board

| signal | proton |
|---|---|
| SELECT button | GP21 |
| MENU button | GP26 |
| UART0 (debug probe) | GP0 TX, GP1 RX, 115200 8N1 |

UART is diagnostic output only in the PiPod firmware; controls come from the
wheel and the two on-board buttons.

## Flashing

Hold BOOTSEL while connecting USB, then copy
[pipod_st7796.uf2](dist/pipod_st7796.uf2) to the RP2350 drive. Insert a
microSD card with music. To use the optional flash song pack, flash
[test_songs.uf2](dist/test_songs.uf2) at offset **0x100000**. See
[dist/README.txt](dist/README.txt) for the media pack and other images.
Diagnostics use the debug probe UART at 115200 8N1.

## Controls

| Gesture | Action |
|---|---|
| Pad 0 (top) | Tap to go back. Hold to go to the main menu. |
| Pad 2 (right) / Pad 6 (left) | Tap for next or previous/restart. Hold to seek forward or backward. |
| Pad 4 (bottom) | Pause or resume in menus. Enter or exit scrub on Now Playing. |
| Pad 8 (center input) | Select in menus. Pause or resume on Now Playing. |
| Slide around the ring | Scroll lists. On Now Playing, rotation seeks when scrub is active. |
| GP21 (on-board Select) | Select in menus. Enter or exit scrub on Now Playing. |
| GP26 (on-board Menu) | Tap to go back. Hold to go to the main menu. |

## Building and verification

needs arm gcc 14.2, pico sdk 2.3.1 and picotool. put them anywhere and point
cmake at them.

    cmake -S . -B build -G Ninja \
      -DPICO_SDK_PATH=D:/362Project/tools/pico-sdk \
      -DPICO_TOOLCHAIN_PATH=D:/362Project/tools/arm-gnu \
      -Dpicotool_DIR=D:/362Project/tools/picotool/picotool \
      -DPICO_PLATFORM=rp2350-arm-s \
      -DPICO_BOARD=proton

    cmake --build build --target pipod_st7796 pipod display_test mpr121_display_test dac_i2c_test

The UF2s are written to `build/apps/<app>/`. Flash the touch tester to see
individual pad activity and deltas on the display. Flash the DAC tester to
check its I²C address and register readback.

Both player targets build. The ST7796 binary is 835,972 bytes, below the
1 MiB boundary reserved for the flash song pack. The click-wheel and MPR121
host tests, simulator render comparison, and focused lyrics and cover-art
checks passed. The boot screen and scroll feel still need a check on the
physical display.

the host ui simulator is `bash sim/build.sh` (see sim/README.md); add `--st7796`
for the 480x320 layout and `--media` to run the media-pack scenario.

## folders

lib/display is the ili9341/st7796 driver, lib/gfx is drawing and fonts, lib/ui is
the screens, lib/input is the mpr121 wheel and buttons, lib/audio and
apps/pipod/player.c do the real WAV/MP3 playback.

apps/display_test is the bring up test, apps/pipod is the real ui. scripts has
the font and image generators, docs has the notes.

more detail in docs/breadboard_pinout.md, docs/wiring.md, docs/api.md,
docs/performance.md and docs/media_design.md.

font is inter, the ofl license is in assets/fonts.
