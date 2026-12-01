# pipod

ipod style ui for the purdue proton (rp2350b). menus, now playing, volume and real
WAV/MP3 audio through a TLV320DAC3100. the primary breadboard build is the ST7796
480x320 panel; there is also an older ILI9341 320x240 image.

The canonical wiring, gestures and build notes are in
[docs/breadboard_pinout.md](docs/breadboard_pinout.md). The pin map itself is
[boards/pipod_breadboard_pins.h](boards/pipod_breadboard_pins.h).

## wiring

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
11-n. Taps: top = MENU, right = NEXT, bottom = PLAY/PAUSE, left = PREV, centre
(ELE3) = SELECT. Sliding round the ring scrolls.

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
| IO (INT1 / GPIO1) | GP13 (headset insert IRQ) |
| MCK, MIC, BIAS, AIN | NC |

Wire a 4-8 ohm speaker across SPK+/SPK- (bridge output, neither lead to ground).
Headphones go in the 3.5 mm jack; the DAC switches between speaker and headphones
automatically when they are inserted.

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

## flashing

hold bootsel, plug in usb, then drag `dist/pipod_st7796.uf2` onto the `RP2350`
drive. then drag `dist/test_songs.uf2` onto the same drive: it lands at flash
offset **0x100000**, leaves the firmware alone and is rescanned on the next boot.
serial is on the debug probe com port at 115200; usb cdc is off.

`dist/README.txt` describes the other images and the media pack format.

## keys (hardware)

| gesture | action |
|---|---|
| wheel tap top / right / bottom / left | MENU / NEXT / PLAY-PAUSE / PREV |
| wheel centre (ELE3) | SELECT |
| slide round the ring | scroll |
| hold a wheel tap | long press (UI decides) |
| GP21 button | SELECT |
| GP26 button | MENU |

## building

needs arm gcc 14.2, pico sdk 2.3.1 and picotool. put them anywhere and point
cmake at them.

    cmake -S . -B build -G Ninja \
      -DPICO_SDK_PATH=D:/362Project/tools/pico-sdk \
      -DPICO_TOOLCHAIN_PATH=D:/362Project/tools/arm-gnu \
      -Dpicotool_DIR=D:/362Project/tools/picotool/picotool \
      -DPICO_PLATFORM=rp2350-arm-s \
      -DPICO_BOARD=proton

    cmake --build build --target pipod_st7796 pipod display_test

the uf2s land in build/apps/<app>/.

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
