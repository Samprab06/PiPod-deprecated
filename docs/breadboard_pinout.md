# PiPod breadboard: final-PCB pin map

Purdue Proton, RP2350B, Pico SDK 2.3.1. **All GPIO logic is 3.3 V. DAC VIN and the regulated microSD module use 5 V/VBUS; DFRobot VIN must use 3V3.**
Share a common ground and keep SPI leads short. The authoritative map is
[`boards/pipod_breadboard_pins.h`](../boards/pipod_breadboard_pins.h); its
compile-time range and collision checks include the active DAC signals.
GP22–25 on-board LEDs are unused.

## ST7796S 3.5-inch display (primary: `pipod_st7796`)

| Module pin | Proton pin | Notes |
|---|---|---|
| GND | GND | Common ground |
| VCC | 3V3 | 3.3 V only |
| SCL | GP2 | SPI0 SCK, not I2C |
| SDA | GP3 | SPI0 MOSI, not I2C |
| RST | GP5 | Active-low reset |
| DC | GP4 | Command/data |
| CS | GP14 | Active-low GPIO chip select |
| BL | 3V3 | Always on; no PWM GPIO |
| SDA-0 | NC | Leave unconnected; no MISO/readback |

The ST7796 build retains its 480×320 landscape output, **75 MHz SPI0 default**
and no-op backlight control. Readback/self-test is unsupported, not a failure.
The alternative ILI9341 `pipod` build uses the same five SPI0/control pins,
320×240 landscape, with SDO/MISO unconnected and LED/BL tied to 3V3;
readback/self-test and backlight PWM must be disabled on this map. Check the
ILI9341 module's regulator/jumper and backlight current requirements before
powering it; do not connect its old GP32/GP38 leads.

SPI0 (display) and SPI1 (SD) are independent PL022 blocks with independent
dividers: display 75 MHz and SD 25 MHz can run simultaneously at the stock
150 MHz peripheral clock. Both apps print `spi_get_baudrate()` for both buses
after mounting (an absent card can leave SD at the slow initialisation rate).
**75 MHz is an overclock, far above the ST7796 rated serial clock**, not a
guaranteed operating point. Verify long-run stability on the breadboard with
short wires and fast pad drive (12 mA, fast slew, enabled by default). Use
**Settings → Display Clock → 37.5 MHz** if pixels corrupt or the panel stalls.
ST7796 PiPod targets 60 FPS; ILI9341 stays at 30 FPS. `[perf]` reports achieved
UI cadence, rendered/idle frames and SPI/DMA busy time; 60 FPS is a pacing
target, not a promise of full-screen 60 Hz transfers over serial SPI.

The ILI9341 driver accepts `ILI9341_GPIO_UNUSED` (0xFF) for MISO and BL.
This map selects those defaults: no GPIO is configured for either signal,
readback reports "no readback", and brightness control is a no-op. Supplying
real MISO/BL pins retains readback self-test and PWM behaviour.

## DFRobot DFR0129 MPR121 + 8-pad wheel

| Module pin | Proton pin | Notes |
|---|---|---|
| VIN | **3V3** | SDA/SCL pullups go to VIN: never supply this board from 5 V |
| GND | GND | Common ground |
| SDA | GP6 | I2C1 SDA |
| SCL | GP7 | I2C1 SCL |
| IRQ | GP12 | Active low, open drain; pull up to 3V3 |
| ADDR | Leave unconnected | Board pull-up gives address **0x5B**, not 0x5A |
| Wheel cable | Reversed | wheel pad n -> MPR121 channel 11-n |

| ADD connection | 7-bit I2C address |
|---|---|
| GND | 0x5A |
| 3V3 | 0x5B |
| SDA | 0x5C |
| SCL | 0x5D |

The DFRobot ADDR is pulled high on the board; leave it unconnected and do not
ground it. PiPod uses I2C1 independently of the DAC's I2C0. If the MPR121 is
missing, on-board buttons still work.
**Wheel cable reversed: wheel pad n -> MPR121 channel 11-n.**

## Bring-up order

1. With power off, check wiring, common ground, ADDR and both supply rails.
2. Flash `build_audio/apps/hw_test/hw_test.uf2`. **Do not touch the wheel
   during power-up: the MPR121 calibrates then.**
3. Check the ST7796 480×320 screen. The left side shows the SD mount result,
   card type/capacity, recursive MP3 count, scan time and first five songs
   (`title - artist`, filename fallback). A missing card or scan error is
   shown without stopping the touch test. The walk is read-only and bounded
   by the storage layer's 12-folder depth limit.
4. Check the MPR121 status and all 12 numbered touch boxes (the diagnostic
   app retains its generic 11-sector drawing, not the DFRobot geometry). Each touched electrode should highlight and appear in
   `Pressed:`. UART0 prints press/release edges; `d` requests filtered/baseline
   debug data, also printed every two seconds while touching.
   The bottom line shows the live angle (tenths of a degree; `off` means no ring
   contact), accumulated ticks and last decoded click/hold/scroll event.
5. Flash `dist/pipod_st7796.uf2` (drag onto the RP2350 drive in BOOTSEL) and
   check navigation using the mapping below (also printed at boot).
6. Optional: drag `dist/test_songs.uf2` onto the same drive to install the media
   pack at flash offset **0x100000**. It does not touch the firmware, and the
   scan cache rebuilds on the next boot.

### Real click-wheel wiring and gestures

DFRobot wheel: **8 equal ring sectors**, no centre pad (mounting hole).
Mapping is in one table, `PIPOD_DFROBOT_RING`, in the board header; the decoder
keeps an independent generic 11-pad default for tests/other applications.

| Wheel pad | Clock position | MPR121 channel (11-n) | Tap / hold |
|---|---|---|---|
| 0 | 12:00 | ELE11 | MENU |
| 1 | 1:30 | ELE10 | None / scroll |
| 2 | 3:00 | ELE9 | NEXT |
| 3 | 4:30 | ELE8 | None / scroll |
| 4 | 6:00 | ELE7 | Play/Pause in menus, toggle scrubbing on Now Playing |
| 5 | 7:30 | ELE6 | None / scroll |
| 6 | 9:00 | ELE5 | PREV |
| 7 | 10:30 | ELE4 | None / scroll |
| cable pin 8 | Centre input | ELE3 | Select in menus, Play/Pause on Now Playing |
| cable pins 9..11 | Unused | ELE2..ELE0 | None |

| Gesture | Decoder output |
|---|---|
| Compass touch, release within 350 ms, excursion ≤25° | Button DOWN then UP (click), no scroll |
| Compass stationary hold ≥500 ms | DOWN at 500 ms, UP on release; UI decides long press |
| Compass touch moves >25° before hold commits | Scroll only; flush ticks accumulated since first movement, no button |
| Starts on non-compass ring pad | Scroll immediately from first movement |
| Clockwise / counter-clockwise slide | Positive / negative ticks, wrap-safe across 359°→0° |
| Centre press / release | Centre button DOWN / UP; cancel ring candidate/hold and suppress ring while centre touched |

Release between 350 and 500 ms produces no event. A committed hold stays a
button until release (later movement does not scroll). UI long-press timing
starts at the emitted DOWN, so the default 600 ms UI threshold fires about
1100 ms after initial ring contact. NEXT/PREV seek and MENU goes home.
Long presses on the centre and bottom inputs have no action. On Now Playing,
turning the wheel seeks while scrubbing is active.

DFRobot config (`input_clickwheel_dfrobot_config`): 10 ticks/rev, 4° reversal
hysteresis, 25° movement threshold, 350 ms tap, 500 ms hold, delta threshold
6 sensor counts. Weighted circular centroid uses baseline−filtered (clamped
at zero) on touched ring electrodes. Both apps poll at approximately 200 Hz.
The config also maps clockwise ring electrode order, centre and per-electrode
functions; no decoder changes are needed for another board layout. Configure
with `-DPIPOD_TOUCH_DEBUG=1` to log changed channel masks and pad=11-channel.

## microSD (SPI1)

| Module pin | Proton pin | Notes |
|---|---|---|
| VCC | **5 V (VBUS)** | Our module has an AMS1117-3.3 regulator and a 74LVC125 buffer, so it needs 5 V in; at 3V3 the card gets ~2.2 V and mounts fail with FR_NOT_READY. The data pins stay 3.3 V. A bare module without a regulator goes on 3V3 instead |
| GND | GND | Common ground |
| MISO / DO | GP8 | SPI1 RX |
| CS / SS | GP9 | Active-low GPIO; 10 kΩ pull-up to 3V3 recommended |
| SCK / CLK | GP10 | SPI1 clock |
| MOSI / DI | GP11 | SPI1 TX |
| CD | NC | No card detect |

Initialisation uses a slow clock, then 25 MHz. Use `storage_set_spi_hz()` to
lower the running clock for marginal wiring. `sd_test` prints mount/card
diagnostics and walks the card without writing it.
Mount retries retain the existing 25 / 12.5 / 5 / 1 MHz sequence. The SD
hardware config explicitly supplies `spi1`; the vendor driver uses that
instance for transfers and divider changes, never the display's SPI0.

### Music format

Use **MP3, 44.1/48 kHz, CBR or VBR up to 320 kbps**. ID3v2.3 tags are
recommended; use embedded **baseline JPEG** covers (not progressive JPEG).
Format the card **FAT32 or exFAT**. Supported library limits: up to **12 folder
levels, 512 songs, 128 albums and 128 artists**. WAV PCM 8/16/24-bit mono/stereo
and MP3 play at 8/16/22.05/24/32/44.1/48 kHz without resampling. FLAC/Ogg/Opus
remain indexed but are logged/skipped during playback. SD takes precedence
over the flash pack; no tracks means an empty library, never demo songs.

## Optional TTP223 test slider (`touchpad_test` only)

| Module pin | Proton pin | Notes |
|---|---|---|
| VCC (all three) | 3V3 | Default momentary, active-high modules |
| GND (all three) | GND | Common ground |
| OUT, pad 1 | GP27 | LEFT |
| OUT, pad 2 | GP28 | MIDDLE |
| OUT, pad 3 | GP29 | RIGHT |
| SELECT / MENU / PLAY-PAUSE pads | NC | Unused, GPIO sentinel 0xFF |

Do not touch pads during power-up self-calibration. The modules drive both
levels, so internal pulls are disabled. PiPod itself does not initialise or
poll these optional test pads.

## On-board pins

| Module pin | Proton pin | Notes |
|---|---|---|
| Debug probe UART RX | GP0 | UART0 TX, 115200 8N1 |
| Debug probe UART TX | GP1 | UART0 RX |
| SELECT button | GP21 | Active high, on-board pull-down |
| MENU button | GP26 | Active high, on-board pull-down |
| LEDs | GP22–25 | Unused |

No external PREV/NEXT buttons remain. UART is diagnostic output only in
PiPod firmware; the simulator/test apps keep their own controls. Performance
and real player status are printed every five seconds.

## Adafruit TLV320DAC3100 (product 6309), address 0x18

| Module pin / signal | Proton pin | Notes |
|---|---|---|
| VIN | **5 V / VBUS** | Needed for class-D speaker power |
| GND | GND | Common ground |
| IO / GPIO1 / INT1 | Optional GP13 connection | The breadboard firmware polls jack status over I²C |
| RST | GP15 output | Active low, reset before register access |
| SDA | GP16 | I2C0, 100 kHz; breakout has 10k pullups |
| SCL | GP17 | I2C0, separate from touch bus |
| DIN | GP18 | I2S data input to DAC |
| WSEL / LRCLK | GP19 | I2S frame select |
| BCK | GP20 | 64 BCLK/frame |
| MCK | NC | PLL input is BCLK, not MCLK |
| MIC | NC | Unused; no microphone on the breadboard |
| BIAS | NC | Unused; do not load |
| AIN | NC | Unused analog inputs |
| 3.5 mm jack | Headphones | Plug headphones here; speaker/headphones switch automatically on insert |
| SPK+ / SPK- | 4–8 ohm mono speaker | Bridge output: neither lead goes to ground |

Philips I2S uses 32-bit slots containing signed 16-bit samples in the upper
16 bits (lower bits zero); DAC word length is 32 bits. The DAC automatically
switches between stereo headphones and mono (L+R)/2 speaker, muting before
routing and power changes. Core 0 polls jack status every 100 ms and debounces
changes for about 150 ms. It waits for the selected driver to settle before
powering the DAC channels and restoring audio.
Start at low volume; use adequate 5 V power and local decoupling. Analog
pop suppression and jack detection still need verification on the board.

## Rewiring checklist (power off first)

1. Remove all six old TTP223 connections on GP2–7 and external PREV/NEXT
   buttons on GP8/GP9. These pins now carry display, MPR121 and SD signals.
2. Move display SCK GP34 → GP2, MOSI GP35 → GP3, DC GP36 → GP4,
   RST GP37 → GP5, CS GP33 → GP14. Disconnect old MISO GP32 and PWM GP38;
   connect BL to 3V3. Leave SDA-0 NC.
3. Move SD MISO GP28 → GP8, CS GP29 → GP9, SCK GP30 → GP10,
   MOSI GP31 → GP11.
4. Wire DFRobot to GP6/GP7/GP12, VIN=3V3, ADDR pulled high (0x5B).
5. Optionally reconnect only three TTP223 pads to GP27–29 for `touchpad_test`.
6. Connect DAC GP15–20 as above.
7. Check continuity, 3V3/GND and shorts before powering up. Flash the correct
   display UF2 and inspect UART diagnostics; test SD separately with `sd_test`.

## Build

Select `PIPOD_PINS=BREADBOARD` (default); all owned hardware targets use the
same header. A future `PIPOD_PINS=PCB` requires `boards/pipod_pcb_pins.h`.

```sh
export PATH="/c/msys64/ucrt64/bin:$PATH"
cmake -S . -B build_audio -G "MinGW Makefiles" \
  -DCMAKE_MAKE_PROGRAM=C:/msys64/ucrt64/bin/mingw32-make.exe \
  -DPICO_SDK_PATH=D:/362Project/tools/pico-sdk \
  -DPICO_TOOLCHAIN_PATH=D:/362Project/tools/arm-gnu \
  -DPICO_PLATFORM=rp2350-arm-s -DPICO_BOARD=proton -DPIPOD_PINS=BREADBOARD
cmake --build build_audio -j 8
```

UF2s are under `build_audio/apps/<app>/`; the packaged firmware is
`dist/pipod_st7796.uf2` and the media pack is `dist/test_songs.uf2`
(flash offset 0x100000, below the firmware size-check boundary).
Flash only the intended display image.
