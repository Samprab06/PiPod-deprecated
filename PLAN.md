# PiPod plan

This repo (`Samprab06/PiPod-deprecated`) holds the working Pico SDK / CMake
firmware. The final project lives in `Samprab06/362-final-project`
(`D:\362FinalProject`, PlatformIO, blank `.c`/`.h` placeholders). The code is
brought across by hand, phase by phase, following the porting plan below.
Build steps are in [BUILD.md](BUILD.md).

## Where things stand (2026-12-01)

| Area | State |
|---|---|
| Display (ST7796 480x320, 75 MHz SPI), UI, fonts, assets | Working on the breadboard |
| Media: flash song pack at 0x100000, SD card, metadata, album art | Working on the breadboard |
| Audio: TLV320DAC3100 driver, PIO I2S (64 BCLK/frame), WAV + MP3 (minimp3), speaker/headphone switching | Written, builds, host tests pass. **Not yet heard on hardware.** |
| DFRobot DFR0129 wheel (MPR121), reversed cable, iPod-style taps | Written, builds, host test passes. **No response on the first hardware test** (see below) |
| Simulator (`sim/`) | Builds and runs at both sizes, 0 mismatches |
| `dist/pipod_st7796.uf2` | Full firmware, 17:46 build, 1,986,048-byte UF2 (about 993 KB image, under the 1,048,576-byte limit) |

### Audio review fixes already in this commit

- `tlv320dac3100.c`: P3 R16 = 0 after soft reset, so the headset-detect
  debounce and interrupt timers run from the internal oscillator (they
  default to MCLK, which is not wired).
- PLL lock wait is timed from the PLL power-up write. Digital mute stays on
  for 20 ms after DAC power-up (removes a pop on track or rate changes).
- P1 R31 headphone driver values corrected (bit D2 must be 1; common mode
  1.65 V for 3.3 V AVDD).
- Pause now flushes the PCM ring, and the player drops the partial decode
  block, so resume does not play stale audio.

## Open issues (do these first)

1. **Wheel does not respond.** The firmware only talks to the MPR121 at
   `PIPOD_MPR121_ADDRESS` (0x5B in `boards/pipod_breadboard_pins.h`). The
   final project's pin header uses 0x5A. If the board answers at 0x5A the
   chip is never found. Check the boot log on UART0 (GP0 TX, 115200):
   `[mpr121] ACK at 0x..` and `reset CDT=0x24` mean it was found;
   `[input] WARNING: MPR121 not found` means address or wiring.
   Quick fix: in `apps/pipod/main.c` `init_mpr121()`, set `cfg.address = 0`
   (the driver then scans 0x5A..0x5D), or set the right address in the pin
   header. Build with `-DPIPOD_TOUCH_DEBUG=1` to print every pad touch
   (channel mask and wheel pad number).
   Wiring to re-check: VIN -> **3V3** (not 5 V), SDA GP6, SCL GP7, IRQ GP12, GND.
2. **Audio on hardware.** Check in order: DAC ACKs at 0x18 on GP16/GP17,
   PLL lock, a tone on the headphones, then the speaker (needs DAC VIN at
   5 V), then jack insert and remove switching.
3. Then continue the port into `362-final-project` (porting plan below).

## Wiring summary

Full table: `docs/breadboard_pinout.md`.

- **TLV320DAC3100 (Adafruit 6309):** VIN 5 V (VBUS), GND, SDA GP16, SCL
  GP17, RST GP15, DIN GP18, WSEL GP19, BCK GP20, IO (INT1) GP13. MCK, MIC,
  BIAS and AIN are not connected. 4-8 ohm speaker on SPK+/SPK-, headphones
  in the jack.
- **DFRobot DFR0129 (MPR121):** VIN 3V3, GND, SDA GP6, SCL GP7, IRQ GP12,
  ADDR not connected. Wheel cable reversed: wheel pad n goes to channel 11-n.
  Ring clockwise from the top: ELE5 (MENU), ELE4, ELE11 (NEXT), ELE10,
  ELE9 (PLAY/PAUSE), ELE8, ELE7 (PREV), ELE6. ELE3 is SELECT.
- **Proton on-board buttons:** GP21 SELECT, GP26 MENU.
- **ST7796:** SCK GP2, MOSI GP3, DC GP4, RST GP5, CS GP14. Backlight on 3V3.
- **microSD (SPI1):** MISO GP8, CS GP9, SCK GP10, MOSI GP11.
- **Debug UART0:** GP0 TX, GP1 RX.

## Porting plan for 362-final-project

Each phase adds one feature, function by function, and ends with a short
test `main.c`. Phases 1, 3 and 4 were build-checked with `pio run`:
Display 34,500 bytes, Touch 37,084 bytes, Storage 86,112 bytes of flash.
Phases 2, 5, 6 and 7 are complete drafts that have **not** been
build-checked yet; check each with `pio run` as you go. Source line numbers
refer to this repo as of this commit.

Notes before you start:
- Step 1.1 says how to fix the two pin headers already started in the final
  project: the `PIPOD_PIN_LIST` entries, `PIPOD_PIN_COUNT 23u`, the DFRobot
  ring block and the DAC pins. Settle the MPR121 address (open issue 1) at
  the same time.
- `input_buttons.c` includes `ui.h` (phase 6). Step 3.3 says to copy that
  header early.

## Phase 1: Display

This phase establishes the board pin map, the XIP-stream arbiter, the ST7796S
driver, the drawing primitives and the generated Inter fonts. At the end the
panel initialises, solid rectangles and anti-aliased text can be blitted to it,
and `pio run` builds a small display test.

**Files touched:**
- `include/pipod_breadboard_pins.h`
- `src/pipod_pins.h`
- `lib/flashstream/flashstream.h`, `lib/flashstream/flashstream.c`
- `lib/display/display.h`, `lib/display/st7796_config.h`, `lib/display/st7796.h`, `lib/display/st7796.c`
- `lib/gfx/gfx_config.h`, `lib/gfx/gfx_font.h`, `lib/gfx/gfx_image.h`, `lib/gfx/gfx.h`, `lib/gfx/gfx.c`
- `lib/gfx/fonts/fonts.h`, `lib/gfx/fonts/font_inter_12.c`, `font_inter_14.c`, `font_inter_16.c`, `font_inter_16sb.c`, `font_inter_18.c`, `font_inter_20b.c`, `font_inter_22sb.c`, `font_inter_28b.c`

`gfx_render.c` / `gfx_render.h` are not part of this phase. No other panel
driver is copied; the ST7796 selection comes from `platformio.ini`
(`PIPOD_DISPLAY_ST7796=1`).

### 1.1 Board pin map — check your draft first

**Destination:** `include/pipod_breadboard_pins.h`, `src/pipod_pins.h`
**Source:** `D:\362Project\boards\pipod_breadboard_pins.h` (1–82),
`D:\362Project\apps\pipod\pipod_pins.h` (1–41)

You have already started both files. Easiest path: copy each source file over
the destination, then apply the two edits below. If you want to keep your own
draft instead, check these five points against it:

1. **Keep** the DFRobot ring block from source lines 21–29
   (`PIPOD_DFROBOT_RING(X)` and `PIPOD_DFROBOT_CENTRE`). Phase 3 needs it; your
   draft currently has no such block. The table maps MPR121 *channels*, not
   GPIOs: clockwise from the top the cable is reversed, `channel = 11 - pad`.
2. **Set** `PIPOD_MPR121_ADDRESS` to `0x5Bu` (source line 19). Your draft says
   `0x5Au`.
3. **Keep** the DAC definitions from source lines 49–57. Your draft has them
   inside a `/* ... */` comment, but the `PIPOD_PIN_LIST` macro still expands
   `PIPOD_PIN_DAC_*`, so the header does not compile as written. Phase 2 uses
   these pins too. `PIPOD_PIN_DAC_HEADPHONE_DETECT` is an alias for
   `PIPOD_PIN_DAC_INT` (13u) and appears only once in the list.
4. **Delete** the three `PIPOD_PIN_TTP223_*` definitions and the
   `PIPOD_TOUCH_ACTIVE_HIGH` block (source lines 41–47), **and** their
   `PIPOD_PIN_LIST` entry (source line 67). Your draft dropped the definitions
   but left the list entry, which leaves three undefined macros.
5. **Change** `PIPOD_PIN_COUNT` from `26u` to `23u` (source line 71). The source
   list has 26 entries; removing the three entries above leaves 23, and the
   popcount `_Static_assert` at source lines 79–80 checks exactly this number.

For `src/pipod_pins.h`, delete source lines 36–39 (the trailing
`PIPOD_TOUCH_ACTIVE_HIGH` default block). Your draft already did this; keep the
`PIPOD_PINS_HEADER` include and the three `#error` guards (source lines 19–34).

Notes: `boards/proton.h` is not copied; PlatformIO supplies its own board
header and `platformio.ini` sets the 16 MB flash size. `PIPOD_PIN_LIST` is
expanded three times (mask, range check, collision check), so every entry must
have a definition before the file ends.
Check: `pio run` compiles the headers; a link error about a missing `main` is
fine while `src/main.c` is still empty.

### 1.2 XIP stream arbiter

**Destination:** `lib/flashstream/flashstream.h`, `lib/flashstream/flashstream.c`
**Source:** `D:\362Project\lib\flashstream\flashstream.h` (1–106),
`D:\362Project\lib\flashstream\flashstream.c` (1–116)

Copy the header whole. For `flashstream.c`, bring over, in this order:

1. Includes, `s_lock`, `s_owner`, `s_audio_pending` (lines 11–23).
2. `flashstream_init` (25–33).
3. `static bool claim_locked(...)` (35–56); it must precede its caller.
4. `flashstream_try_claim` (58–66), `flashstream_release` (68–77),
   `flashstream_busy` (79–87), `flashstream_owner` (89–97),
   `flashstream_audio_request` (99–106), `flashstream_audio_pending` (108–116).

Notes: the header's documentation mentions an audio user; no audio file is
needed for this phase. `flashstream_init()` is idempotent and is also called
by `st7796_init()` in step 1.4.
Check: `pio run` compiles; no callers yet.

### 1.3 Display headers, panel state and low-level helpers

**Destination:** `lib/display/display.h`, `lib/display/st7796_config.h`,
`lib/display/st7796.h`, `lib/display/st7796.c`
**Source:** `D:\362Project\lib\display\display.h` (1–310),
`st7796_config.h` (1–78), `st7796.h` (1–271), `st7796.c` (1–731)

Bring over, in this order:

1. `st7796_config.h` whole (1–78) and `st7796.h` whole (1–271). The config
   header includes `PIPOD_PINS_HEADER`, which `platformio.ini` defines as
   `"pipod_breadboard_pins.h"`; `-I include` is already set.
2. `display.h`: copy whole, then delete lines 1–16 (the file comment, which
   describes the other panel and a CMake setup), lines 197–307 (the other
   panel's half of the file) and lines 34–38 (the other panel's typedef branch).
   Keep line 39 (`#endif`), line 308 (`#endif /* PIPOD_DISPLAY_ST7796 */`) and
   line 310 (`#endif /* DISPLAY_H */`). The remaining static inline wrappers are
   all ST7796 wrappers.
3. `st7796.c`: includes and command/MADCTL/DMA/XIP macros and the
   `st7796_state_t` struct, `s`, `s_flash_ring`, the static assert and
   `k_init_seq` (lines 19–151).
4. Static helpers `hw_wait_spi_idle` (157–161), `drain_rx_fifo` (166–171),
   `set_data_bits` (173–180), `write_cmd_byte` (184–192), `dma_start` (205–219),
   `begin_pixel_write` (222–226), `apply_pin_drive` (317–327), `high_byte`
   (329–331), `low_byte` (333–335).
5. `st7796_wait_idle` (651–671), `st7796_is_busy` (673–678),
   `st7796_reset_stats` (729–731), `st7796_get_stats` (722–727),
   `st7796_self_test` (680–683), `st7796_set_backlight` (685–688).

Notes: `st7796_wait_idle()` is needed by `panel_cmd()` in step 1.4, so bring it
over here even though it sits late in the source file. The panel has no MISO:
self-test always reports unsupported and backlight control is a no-op (BL is
tied to 3.3 V). Unused-static warnings at this point are fine.
Check: `pio run` compiles.

### 1.4 Panel initialisation and control

**Destination / Source:** `lib/display/st7796.c` / `D:\362Project\lib\display\st7796.c`

Bring over, in this order:

1. `static void panel_cmd(...)` (195–203).
2. `st7796_default_config` (341–353).
3. `st7796_set_rotation` (479–519), `st7796_width` (521–523),
   `st7796_height` (525–527).
4. `st7796_init` (355–457).
5. `st7796_set_spi_clock` (459–466), `st7796_set_pin_drive` (468–473),
   `st7796_get_spi_clock` (475–477).
6. `st7796_sleep` (690–713), `st7796_invert` (715–720).

Notes: `st7796_init()` calls `flashstream_init()` from step 1.2,
`st7796_reset_stats()` and `st7796_set_rotation()` from steps 1.3/1.4, and
`apply_pin_drive()` from step 1.3. `ST7796_SPI_HZ` is 75 MHz in the config
header; that is an overclock. If the panel is unstable, keep the code and call
`display_set_spi_clock(37500000u)` after init. Rotation is unverified on this
module: if the image is mirrored or upside down, try
`ST7796_LANDSCAPE_FLIPPED` by editing the `ST7796_MADCTL_LANDSCAPE` macro
(step 1.3, source lines 56–58).
Check: `pio run` compiles.

### 1.5 Window, blit and fill

**Destination / Source:** `lib/display/st7796.c` / `D:\362Project\lib\display\st7796.c`

Bring over, in this order:

1. `st7796_set_window` (529–549).
2. `st7796_blit_async` (551–564).
3. `st7796_fill_rect` (630–649).

Notes: these use `high_byte`/`low_byte` and `dma_start`/`begin_pixel_write`
from step 1.3. `st7796_fill_rect()` keeps `s.fill_color` static because DMA
reads it until completion; do not make it a local variable.
Check: `pio run` compiles.

### 1.6 Flash-to-panel streaming

**Destination / Source:** `lib/display/st7796.c` / `D:\362Project\lib\display\st7796.c`

Bring over, in this order:

1. `static void xip_stream_reset(...)` (234–239), `static void
   xip_stream_start(...)` (242–245).
2. `static void flash_ring_fill(...)` (249–269), `static void
   flash_ring_send(...)` (272–280), `static void flash_send_pixels(...)`
   (285–314).
3. `st7796_blit_flash_async` (566–628).

Notes: these use `s_flash_ring` from step 1.3 and the `flashstream_*` calls
from step 1.2. The call claims the stream unit, yields between 4096-pixel
chunks when a higher-priority user is waiting, and falls back to the plain DMA
path for RAM pointers or unaligned flash pointers. Nothing in this phase ever
sets the pending flag.
Check: `pio run` compiles; the whole `st7796.c` is now the source file with
its functions in steps 1.3–1.6 order.

### 1.7 gfx headers

**Destination:** `lib/gfx/gfx_config.h`, `lib/gfx/gfx_font.h`,
`lib/gfx/gfx_image.h`, `lib/gfx/gfx.h`
**Source:** the same names under `D:\362Project\lib\gfx\`

Copy `gfx_font.h` (1–47), `gfx_image.h` (1–28) and `gfx.h` (1–252) whole. In
`gfx_config.h` (1–32), delete lines 25–30 (the other panel's size branch) and
keep line 31 (`#endif`); with `PIPOD_DISPLAY_ST7796=1` the canvas is 480x320.

Notes: comments in `gfx.h` refer to a renderer that arrives in phase 6; no
renderer source is needed now.
Check: `pio run` compiles.

### 1.8 gfx primitives: helpers, rectangles and fills

**Destination / Source:** `lib/gfx/gfx.c` / `D:\362Project\lib\gfx\gfx.c`

Bring over, in this order:

1. Includes and static helpers `expand_r` (19–22), `expand_g` (24–27),
   `expand_b` (29–32), `pack_rgb` (34–36), `imin` (38–40), `imax` (42–44),
   `clip_to_canvas` (48–76), `px_at` (80–82), `fill_span` (84–88),
   `blend_span` (90–112), `disc_coverage` (116–127), `ring_coverage` (131–143).
2. `gfx_rect_intersect` (149–166), `gfx_rect_empty` (168–170),
   `gfx_rect_union` (172–189), `gfx_set_clip` (191–196).
3. `gfx_fill` (202–216), `gfx_fill_rect` (218–232),
   `gfx_fill_rect_alpha` (234–248), `gfx_hline` (250–252), `gfx_vline`
   (254–256), `gfx_fill_gradient_v` (258–285).

Notes: `clip_to_canvas()` calls `gfx_rect_intersect()`, so keep that public
function in the same step. `gfx_fill_gradient_v()` uses 8-bit RGB expansion,
not `gfx_blend()` from the header.
Check: `pio run` compiles.

### 1.9 gfx primitives: rounded shapes and triangle

**Destination / Source:** `lib/gfx/gfx.c` / `D:\362Project\lib\gfx\gfx.c`

Bring over, in this order:

1. `static int clamp_radius(...)` (291–300), `static void draw_arc_box(...)`
   (305–317).
2. `gfx_fill_round_rect` (319–369), `gfx_draw_round_rect` (371–395).
3. `gfx_fill_circle` (401–465).
4. `static int64_t tri_edge(...)` (468–470), `gfx_fill_triangle` (472–511).

Notes: rounded corners and circle edges blend against pixels already in the
canvas, so draw a background first. No framebuffer is allocated by gfx; the
caller supplies a strip buffer.
Check: `pio run` compiles.

### 1.10 gfx primitives: images and text

**Destination / Source:** `lib/gfx/gfx.c` / `D:\362Project\lib\gfx\gfx.c`

Bring over, in this order:

1. `gfx_draw_image` (517–538), `gfx_draw_image_scaled` (540–560).
2. `static const gfx_glyph_t *find_glyph(...)` (566–574), `static void
   draw_glyph(...)` (576–608).
3. `gfx_text_width` (610–623), `gfx_draw_text` (625–640),
   `gfx_draw_text_clipped` (642–681).

Notes: glyph bitmaps are 4 bpp alpha, high nibble first, rows byte padded;
`draw_glyph()` calls `gfx_blend()` from `gfx.h` for partial coverage.
Characters outside the font's range are skipped and do not advance the pen.
Check: `pio run` compiles; `gfx.c` is now complete.

### 1.11 Generated fonts

**Destination:** `lib/gfx/fonts/fonts.h` and all eight `font_inter_*.c` files
**Source:** `D:\362Project\lib\gfx\fonts\` (same names)

Copy all nine files whole. They are generated data for the 4 bpp glyph format
in `gfx_font.h`: do not edit the bitmap tables. `font_inter_16` and
`font_inter_16sb` are the sizes used by the test below; the others are for
later phases. `platformio.ini` already adds `-I lib/gfx/fonts`.
Check: `pio run` compiles the eight font translation units.

### 1.12 Phase test

Replace `src/main.c` temporarily with this, build and flash:

```c
#include <stdio.h>
#include "pico/stdlib.h"
#include "pipod_pins.h"
#include "display.h"
#include "gfx.h"
#include "fonts.h"

static uint16_t strip[32 * 16];

int main(void) {
    stdio_init_all();
    display_config_t cfg;
    display_default_config(&cfg);
    printf("[display] init %d\n", display_init(&cfg));
    printf("[display] %s %ux%u\n", display_name(), display_width(), display_height());
    display_fill_rect(0, 0, display_width(), display_height(), GFX_RGB(0, 0, 0));
    gfx_canvas_t c = {strip, {0, 0, 32, 16}, {0, 0, 32, 16}};
    gfx_fill(&c, GFX_RGB(200, 0, 0));
    gfx_draw_text(&c, &font_inter_16, 1, 14, "Hi", GFX_RGB(255, 255, 255));
    display_blit_async(0, 0, 32, 16, strip);
    display_wait_idle();
    display_stats_t ds;
    display_get_stats(&ds);
    printf("[display] %llu bytes sent\n", (unsigned long long)ds.bytes_sent);
    for (;;) { tight_loop_contents(); }
}
```

Expect a black panel with a red 32x16 patch containing white "Hi", and a
`[display]` line over serial. This `main.c` is replaced in a later phase.


## Phase 2: Audio

This phase brings up the TLV320DAC3100 codec over I2C0, the PIO I2S transmitter
with DMA, and the jack-sense output router. At the end a 440 Hz sine beep plays
continuously, and inserting or removing a headphone jack moves the output
between the speaker and the headphones without a blocking delay. There is no
`audio_tone` source file in the project; the phase test generates the tone by
writing PCM samples straight to `i2s_out_write()`.

**Files touched:**
- `lib/audio/tlv320dac3100.h`, `lib/audio/tlv320dac3100.c`
- `lib/audio/i2s_out.pio`, `lib/audio/i2s_out.pio.h`, `lib/audio/i2s_out.h`, `lib/audio/i2s_out.c`
- `lib/audio/audio_output.h`, `lib/audio/audio_output.c`
- `lib/audio/wav.h`, `lib/audio/wav.c` (only `audio_rate_supported()` at this point; the rest arrives in phase 7)

`PIPOD_PIN_DAC_*` come from `include/pipod_breadboard_pins.h` (phase 1) through
`PIPOD_PINS_HEADER`; no new pin macros are needed.

### 2.1 Codec header and I2C register layer

**Destination:** `lib/audio/tlv320dac3100.h`, `lib/audio/tlv320dac3100.c`
**Source:** `D:\362Project\lib\audio\tlv320dac3100.h` (1–13),
`D:\362Project\lib\audio\tlv320dac3100.c` (1–59)

Bring over, in this order:

1. `tlv320dac3100.h`: copy whole (1–13): the `tlv_output_t` enum and the seven
   `tlv_*` prototypes.
2. `tlv320dac3100.c`: includes and `ADDRESS 0x18`, the `PLL_LOCK_US` /
   `OUTPUT_SETTLE_US` timings, the seven-entry `rates[]` PLL table, and the
   static state (`ready`, `desired_mute`, `fault`, `volume`, `page`,
   `mute_reg`, `output`, `settle_until`, `dac_ready_at`,
   `dac_power_pending`) — lines 1–37.
3. `static bool write_reg(...)` (38–49): page-aware I2C write via
   `i2c_write_timeout_us()` on `i2c0`, latches `fault` on the first error.
4. `static bool read_reg(...)` (50–55): page select then a repeated-start read.
5. `static void update_mute(void)` (56–59): applies the digital mute after the
   PLL/output settle window.
6. `void tlv_soft_mute(bool)` (60).

Notes: `read_reg()` calls `write_reg()`, so keep that order. `ADDRESS` is the
7-bit I2C address 0x18. All register delays are non-blocking: `update_mute()`
compares `time_us_64()` against `settle_until`, and `tlv_service()` finishes the
power-up sequence later.

Check: `pio run` compiles; unused-function warnings are expected until step 2.4.

### 2.2 Codec rate, volume, routing and reset

**Destination / Source:** `lib/audio/tlv320dac3100.c` /
`D:\362Project\lib\audio\tlv320dac3100.c`

Bring over, in this order:

1. `void tlv_service(void)` (61–70): raises the output drivers after PLL lock
   (`P1 R63`), starts the 20 ms depop window, then updates mute.
2. `void tlv_set_volume(uint8_t)` (71–80): quadratic attenuation into signed
   DAC volume registers (P0 R65/R66); zero also soft-mutes.
3. `bool tlv_set_rate(uint32_t)` (81–106): selects the BCLK->PLL row and
   programs NDAC/MDAC/DOSR; supported rates are 8/16/22.05/24/32/44.1/48 kHz.
4. `bool tlv_set_output(tlv_output_t)` (107–128): mutes both endpoints, powers
   the old one down, routes the mixers, powers the new one up (headphone
   drivers or mono class-D speaker), then lets mute release in `tlv_service()`.
5. `bool tlv_headphones_present(bool *)` (129–136): reads live headset type
   from P0 R67 bits 6:5 and clears INT1 via P0 R44.
6. `bool tlv_init(void)` (137–164): I2C0 at 400 kHz, DAC reset pulse, software
   reset, internal oscillator for headset timers, I2S slave / 32-bit slots,
   PRB_P1, depop ramp, headset interrupt routing, then sets volume, 48 kHz and
   speaker output.

Notes: BCLK must already be running when the PLL is configured, so in the
final firmware `i2s_out_init()` is called before `tlv_init()` (step 7.6).
`tlv_set_rate()` and `tlv_set_output()` assert the mute first; do not replace
the timed steps with `sleep_ms()` in the audio path. `tlv_headphones_present()`
returns false until `tlv_init()` has set `ready`.

Check: `pio run` compiles.

### 2.3 PIO I2S transmitter and DMA

**Destination:** `lib/audio/i2s_out.pio`, `lib/audio/i2s_out.pio.h`,
`lib/audio/i2s_out.h`, `lib/audio/i2s_out.c`, `lib/audio/wav.h`, `lib/audio/wav.c`
**Source:** `D:\362Project\lib\audio\i2s_out.pio` (1–16),
`D:\362Project\build_audio\lib\audio\i2s_out.pio.h` (1–56),
`D:\362Project\lib\audio\i2s_out.h` (1–15),
`D:\362Project\lib\audio\i2s_out.c` (1–121),
`D:\362Project\lib\audio\wav.c` (5–8)

**pioasm answer (measured, not assumed):** this PlatformIO picosdk platform
does **not** assemble `.pio` files from `lib/`. With only `i2s_out.pio` present
and `#include "i2s_out.pio.h"` in `i2s_out.c`, `pio run` fails with
`lib/audio/i2s_out.c:4:10: fatal error: i2s_out.pio.h: No such file or
directory`. The platform does install `tool-pioasm-norandomtechie @ 1.3.0`, but
the builder never invokes it on project sources (the only `.pio.h` in the build
tree is the pre-generated `rp2040_sdio.pio.h` inside the FatFS dependency).

Therefore: copy the generated header
`D:\362Project\build_audio\lib\audio\i2s_out.pio.h` to
`lib/audio/i2s_out.pio.h` verbatim. Keep `i2s_out.pio` in the folder only as the
human-readable reference for regenerating that header with pioasm 2.3.1; it is
not compiled and not included by any C file. With the generated header in
place, this phase builds.

Bring over, in this order:

1. `i2s_out.h`: copy whole (1–15): `i2s_out_stats_t` and the seven prototypes.
2. `i2s_out.c`: includes, `BLOCK 512`, `BUFFERS 4`, the four PCM buffers,
   `lengths[]`, `silence[]`, ring/underrun/pause/rate state and the PIO/DMA
   handles — lines 1–22. `i2s_out.pio.h` lines 39–47 define
   `i2s_out_program` and lines 49–54 define
   `i2s_out_program_get_default_config()`, both used below.
3. `static void start_dma(void)` (23–28): points DMA at PCM or silence and
   counts an underrun when the ring empties while playing.
4. `static void dma_irq(void)` (29–34): shared DMA_IRQ_1 handler; advances the
   tail and re-arms DMA.
5. `bool i2s_out_init(void)` (35–65): claims PIO0 SM, loads the 8-instruction
   program, maps DIN/WCLK/BCLK (side-set pins must be consecutive: WCLK 19,
   BCLK 20, DIN 18), joins the TX FIFO, sets clkdiv from
   `clk_sys / (128 * rate)`, claims a DMA channel and starts silence.
6. `void i2s_out_flush(void)` (66–81): aborts DMA, drains/restarts the SM and
   clears the ring with interrupts disabled.
7. `bool i2s_out_set_rate(uint32_t)` (82–88): checks the rate, flushes and
   reprograms clkdiv.
8. `void i2s_out_pause(bool)` (89–99): discards the queued PCM on the pause
   edge so resume never replays stale samples.
9. `uint32_t i2s_out_free_frames(void)` (100),
   `uint32_t i2s_out_write(const int16_t *, uint32_t)` (101–113),
   `i2s_out_stats_t i2s_out_stats(void)` (114–121).
10. Because `i2s_out_set_rate()` calls `audio_rate_supported()`, create a
    minimal `wav.h` (include guard, `<stdbool.h>`, `<stdint.h>`, the
    `audio_rate_supported()` prototype) and put only `audio_rate_supported()`
    (`wav.c` lines 5–8) in `wav.c` now. Phase 7 step 7.1 expands both files;
    that function is not brought over twice.

Notes: the PIO program emits one 32-bit slot per 4 BCLK cycles (64 BCLK per
stereo frame, 8 instructions), with WSEL/BCLK on side-set bits 0/1.
`i2s_out_write()` publishes independently sized blocks up to 512 frames, so MP3
frames need no padding. The `#include "wav.h"` on source line 2 is real: without
step 10 the link fails on `audio_rate_supported`.

Check: `pio run` compiles and links the phase test below.

### 2.4 Jack sense and speaker/headphone switching

**Destination:** `lib/audio/audio_output.h`, `lib/audio/audio_output.c`
**Source:** `D:\362Project\lib\audio\audio_output.h` (1–7),
`D:\362Project\lib\audio\audio_output.c` (1–37)

Bring over, in this order:

1. `audio_output.h`: copy whole (1–7).
2. `audio_output.c`: includes and the static `edge`, `candidate`,
   `initialized`, `changed_at`, `poll_at`, `current` state — lines 1–8.
3. `static void gpio_irq(uint, uint32_t)` (9–12): sets `edge` on either edge of
   `PIPOD_PIN_DAC_INT`.
4. `void audio_output_init(void)` (13–19): GPIO IRQ on the DAC INT pin, starts
   in speaker mode.
5. `void audio_output_update(void)` (20–36): calls `tlv_service()` every time,
   polls the headset state at most every 20 ms while a change is pending (250 ms
   otherwise), debounces for 150 ms, then calls `tlv_set_output()` and prints
   the new endpoint.
6. `tlv_output_t audio_output_current(void)` (37).

Notes: the DAC reports insertion through INT1 on GPIO1 (wired to
`PIPOD_PIN_DAC_INT`, GP13); the GPIO IRQ only wakes the poller, all I2C work
stays on core 0. Call `audio_output_update()` from the main loop, not from the
IRQ. Plugging in a jack with no tone playing still switches the endpoint.

Check: `pio run` succeeds — scratch build: **SUCCESS**, Flash 42,940 bytes of
16,773,120 (0.3%), RAM 29,220 bytes (5.6%). Earlier-phase files were present in
the scratch tree but unused by this test; the linked image contains the audio
library, the SDK and the FatFS dependency.

### 2.5 Phase test

Replace `src/main.c` temporarily with this, build and flash:

```c
#include <stdio.h>
#include <math.h>
#include "pico/stdlib.h"
#include "pipod_pins.h"
#include "i2s_out.h"
#include "tlv320dac3100.h"
#include "audio_output.h"

#define RATE 48000u
int main(void) {
    stdio_init_all();
    printf("[audio] i2s %d dac %d\n", i2s_out_init(), tlv_init());
    audio_output_init();
    tlv_set_volume(60);
    tlv_set_output(TLV_OUT_SPEAKER);
    tlv_soft_mute(false); i2s_out_pause(false);
    for (;;) {
        static int16_t pcm[512*2];
        static uint32_t phase;
        for (uint32_t i = 0; i < 512; ++i) {
            int16_t v = (int16_t)(sin(2.0*3.14159265*440.0*phase/RATE)*8000.0);
            pcm[2*i] = pcm[2*i+1] = v;
            phase = (phase + 1) % RATE;
        }
        i2s_out_write(pcm, 512);
        audio_output_update();
        i2s_out_stats_t st = i2s_out_stats();
        printf("[audio] queued %lu underruns %lu out %s\n",
               (unsigned long)st.queued_frames, (unsigned long)st.underruns,
               audio_output_current() == TLV_OUT_HEADPHONES ? "hp" : "spk");
        sleep_ms(80);
    }
}
```

Expect a steady 440 Hz tone, `[audio] i2s 1 dac 1` on serial, a non-zero
`queued` count with few or no underruns, and `out spk` changing to `out hp`
about 150 ms after a headphone plug is inserted (and back on removal). This
`main.c` is replaced by the final one in phase 7.


## Phase 3: Touch/Input

This phase brings up the MPR121 touch controller, the 8-pad DFRobot ring with
its centre select, and the two on-board GPIO buttons. At the end the touch
mask and pad taps/scrolls are printed over serial and mapped to abstract
button/wheel callbacks. This phase does not use anything from phase 2.

**Files touched:**
- `lib/input/input_mpr121.h`, `lib/input/input_mpr121.c`
- `lib/input/input_wheel_math.h`
- `lib/input/input_clickwheel.h`, `lib/input/input_clickwheel.c`
- `lib/input/input_buttons.h`, `lib/input/input_buttons.c`

### 3.1 MPR121 driver

**Destination:** `lib/input/input_mpr121.h`, `lib/input/input_mpr121.c`
**Source:** `D:\362Project\lib\input\input_mpr121.h` (1–63),
`D:\362Project\lib\input\input_mpr121.c` (1–237)

Copy the header whole, then delete lines 7–11 (the alternate I2C type branch;
keep `#include "hardware/i2c.h"`) and lines 56–62 (the alternate transport
declarations). Change the comment on line 14 from `ADD=GND (0x5A)` to `ADD set
as wired (0x5B)`; the board header uses `0x5B`.

Copy `input_mpr121.c`, then apply these exact deletions from the source line
numbers so only the Pico SDK path remains:

- lines 4 and 6 (keep the `#include "pico/stdlib.h"` on line 5);
- lines 31–33 and 35 in `now_us` (keep `return time_us_64();`);
- lines 45–47 and 52 in `read_regs` (keep the two `i2c_*_timeout_us` calls);
- lines 56–58 and 62 in `write_reg`;
- lines 68–70 in `input_mpr121_default_config` (keep `cfg->i2c = i2c1;`);
- lines 82–84 in `configure` (keep `sleep_ms(1);`);
- lines 140 and 154 in `input_mpr121_init` (keep the whole GPIO/I2C block);
- lines 182–184 and 186 in `input_mpr121_poll` (keep
  `bool irq_low = !gpio_get(s_cfg.irq_gpio);`).

The functions to bring over are `input_mpr121_decode_status` (18–28), `now_us`
(30–36), `transfer_ok` (38–42), `read_regs` (44–53), `write_reg` (55–63),
`input_mpr121_default_config` (65–76), `configure` (78–118),
`input_mpr121_init` (120–167), `publish` (169–177), `input_mpr121_poll`
(179–201), `input_mpr121_touched_mask` (203), `input_mpr121_last_i2c_error`
(204), `input_mpr121_found_address` (205), `input_mpr121_present` (206),
`input_mpr121_filtered_data` (208–214), `input_mpr121_baseline` (216–222) and
`input_mpr121_debug_print` (224–237).

Notes: `input_mpr121_default_config()` deliberately leaves all three GPIOs at
`INPUT_MPR121_GPIO_UNUSED`; the caller must fill them from
`PIPOD_MPR121_I2C` / `PIPOD_PIN_MPR121_SDA` / `_SCL` / `_IRQ`. With
`cfg.address = 0` the init scans 0x5A..0x5D; the board header sets `0x5B`, so
passing that value avoids the scan. IRQ is active low and uses a pull-up only
(RP2350-E9). `input_mpr121_filtered_data()` and `input_mpr121_baseline()` use
the same units, so `baseline - filtered` is a usable tap weight.
Check: `pio run` compiles; unused-function warnings are fine.

### 3.2 Click-wheel logic

**Destination:** `lib/input/input_wheel_math.h`, `lib/input/input_clickwheel.h`,
`lib/input/input_clickwheel.c`
**Source:** `D:\362Project\lib\input\input_wheel_math.h` (1–42),
`input_clickwheel.h` (1–51), `input_clickwheel.c` (1–130)

Copy the two headers whole. `input_wheel_math.h` supplies the static inline
quantizer `input_wheel_feed_angle_to_state` (14–41); this is the only wheel
module used here.

For `input_clickwheel.c`, change the include on line 5 from
`"../../boards/pipod_breadboard_pins.h"` to `"pipod_breadboard_pins.h"` (the
file now lives in `include/`, which `-I include` already covers). Then bring
over `difference` (7–12), `input_clickwheel_default_config` (13–29),
`input_clickwheel_dfrobot_config` (30–43), `input_clickwheel_init` (44–59),
`static void button(...)` (60–62) and `input_clickwheel_feed` (63–130).

Notes: call `input_clickwheel_dfrobot_config()`, not the default config. The
default is an 11-pad ring with centre channel 11; the actual hardware is read
from `PIPOD_DFROBOT_RING` in the board header: clockwise from the top the pad
functions are MENU, none, NEXT, none, PLAY/PAUSE, none, PREV, none, on channels
5, 4, 11, 10, 9, 8, 7, 6 respectively (cable reversed, `channel = 11 - pad`).
`PIPOD_DFROBOT_CENTRE` is channel 3 and maps to `CLICKWHEEL_SELECT`; the
physical centre of the ring is a mounting hole, not an electrode. Taps are
accepted within `tap_ms` (350 ms), a hold commits at `hold_ms` (500 ms), and
movement over `move_deg10` (25 degrees) turns the gesture into wheel ticks at
24 ticks/rev.
Check: `pio run` compiles.

### 3.3 On-board GPIO buttons

**Destination:** `lib/input/input_buttons.h`, `lib/input/input_buttons.c`
**Source:** `D:\362Project\lib\input\input_buttons.h` (1–78),
`D:\362Project\lib\input\input_buttons.c` (1–161)

Copy `input_buttons.h`, then edit its wiring comment (lines 8–12) to
`GP21 SELECT, GP26 MENU` and the `input_buttons_default_map()` doc comment
(line 53) to the same two pins.

Copy `input_buttons.c`, then replace the body of `k_default_map` (lines 35–44)
with a two-entry table: `{21, UI_BTN_SELECT, true}` and `{26, UI_BTN_MENU,
true}`, plus a comment that these are the Proton on-board buttons and need
external pull-downs.

The source table also lists GPIOs 2, 3, 4, 8 and 9, which belong to the display
and microSD on this board. The functions to bring over are
`input_buttons_default_map` (46–48), `input_buttons_default_map_count`
(50–52), `is_wheel` (54–56), `post_press` (58–60), `post_release` (62–64),
`post_wheel` (66–68), `input_buttons_init` (70–106) and `input_buttons_poll`
(108–161).

Notes: this file includes `lib/ui/ui.h` and calls `ui_post_button()` /
`ui_post_wheel()`. That header and those functions belong to phase 6, not to
this phase. If you are filling phases in order, copy source `lib/ui/ui.h` into
your project now so the file compiles; the phase 6 writer supplies the
definitions. The phase test below does not call any `input_buttons_*` function,
so linking succeeds without the phase 6 objects. If you wire a button without
an external pull-down, the input reads garbage: the driver calls
`gpio_disable_pulls()` because the internal pull-downs are unreliable on
RP2350.
Check: `pio run` compiles with `lib/ui/ui.h` present.

### 3.4 Phase test

Replace `src/main.c` temporarily with this, build and flash:

```c
#include <stdio.h>
#include "pico/stdlib.h"
#include "pipod_pins.h"
#include "input_mpr121.h"
#include "input_clickwheel.h"

static input_clickwheel_t wheel;
static void ticks(int16_t t, void *u) { (void)u; printf("[wheel] ticks %d\n", t); }
static void press(input_clickwheel_button_t b, bool down, void *u) {
    (void)u; printf("[wheel] button %d %s\n", (int)b, down ? "down" : "up");
}
int main(void) {
    stdio_init_all();
    input_mpr121_config_t cfg;
    input_mpr121_default_config(&cfg);
    cfg.i2c = PIPOD_MPR121_I2C;
    cfg.sda_gpio = PIPOD_PIN_MPR121_SDA;
    cfg.scl_gpio = PIPOD_PIN_MPR121_SCL;
    cfg.irq_gpio = PIPOD_PIN_MPR121_IRQ;
    cfg.address = PIPOD_MPR121_ADDRESS;
    cfg.poll_interval_us = 5000;
    input_clickwheel_config_t wc;
    input_clickwheel_dfrobot_config(&wc);
    input_clickwheel_init(&wheel, &wc, ticks, press, NULL);
    printf("[input] mpr121 init %d\n", input_mpr121_init(&cfg));
    for (;;) {
        input_mpr121_poll();
        uint16_t mask = input_mpr121_present() ? input_mpr121_touched_mask() : 0;
        input_clickwheel_feed(&wheel, NULL, mask, (uint32_t)(time_us_64() / 1000u));
        printf("[input] mask 0x%04X addr 0x%02X err %d present %d\n", mask,
               input_mpr121_found_address(), input_mpr121_last_i2c_error(),
               input_mpr121_present());
        sleep_ms(200);
    }
}
```

Expect an ACK line at 0x5B and a changing channel mask when pads are touched;
tapping the top/right/bottom/left pads prints MENU/NEXT/PLAY_PAUSE/PREV down
and up, the inner channel 3 pad prints SELECT, and sliding prints wheel ticks.
This `main.c` is replaced in a later phase.

## Phase 4: Storage

This phase adds the microSD interface: hardware config for the FatFs library
from `lib_deps`, mount/card-info/diagnostics, and a small read-only directory
walker used by later phases. At the end a FAT card can be mounted, listed and
read over the serial console.

**Files touched:**
- `lib/storage/storage_hw.h`, `lib/storage/storage_hw_config.c`
- `lib/storage/storage.h`, `lib/storage/storage.c`
- `lib/storage/storage_fs.h`, `lib/storage/storage_fs.c`

FatFS itself comes from `lib_deps`; there is no driver source to copy, and
`hw_config.h`, `sd_card.h`, `diskio.h`, `ff.h` and `util.h` come from that
dependency.

### 4.1 SD hardware config

**Destination:** `lib/storage/storage_hw.h`, `lib/storage/storage_hw_config.c`
**Source:** `D:\362Project\lib\storage\storage_hw.h` (1–25),
`D:\362Project\lib\storage\storage_hw_config.c` (1–101)

Copy the header whole. For `storage_hw_config.c`:

1. Bring over the includes (21–28), the `STORAGE_SD_PIN_*` defaults (30–47),
   and the static `s_spi`, `s_spi_if` and `s_sd_card` objects (49–75). SPI1 uses
   MISO GP8, CS GP9, SCK GP10, MOSI GP11; there is no card-detect pin.
2. Bring over `sd_get_num` (77–79), `sd_get_by_num` (81–83),
   `storage_hw_spi_hz` (85–90), `storage_hw_set_spi_hz` (92–101).

Notes: edit the file comment (lines 5–7 and 12–16) so it says the config
object is for the FatFS library from `lib_deps` and that `platformio.ini`
defines `PIPOD_PINS_HEADER`; also change the fallback include on line 33 to
`"pipod_breadboard_pins.h"`. The bus starts slow in the driver and switches to
`STORAGE_SD_SPI_HZ` (25 MHz default) after mount.
Check: `pio run` compiles.

### 4.2 Mount, card info and diagnostics

**Destination:** `lib/storage/storage.h`, `lib/storage/storage.c`
**Source:** `D:\362Project\lib\storage\storage.h` (1–144),
`D:\362Project\lib\storage\storage.c` (1–283)

Copy `storage.h`, then fix the wiring comment: lines 12–15 still say GP28/GP29/
GP30/GP31; change them to GP8/GP9/GP10/GP11. Change the comment on lines 19–20
so it says the card is initialized by the FatFS library from `lib_deps`.

For `storage.c`, bring over, in this order:

1. Includes and static state (5–23).
2. `storage_last_fr` (25–27), `info_reset` (29–31), `storage_init` (33–45).
3. `storage_mount` (47–107).
4. `storage_unmount` (109–115), `storage_mounted` (117–119), `storage_info`
   (121–123), `storage_set_spi_hz` (125–131).
5. `storage_card_type_str` (133–146), `storage_status_str` (148–169),
   `storage_fr_str` (171–216).
6. `diag_ctx_t` and `diag_visit` (222–246), `storage_print_diagnostic`
   (248–283).

Notes: edit the diagnostic line 249 to print
`"[sd] driver: SPI1  MISO GP8  CS GP9  SCK GP10  MOSI GP11 (no card detect)\n"`
and line 250 to say `init clock 100/400 kHz`. `storage_mount()` retries the
mount at 25, 12.5, 5 and 1 MHz before reporting no card; check
`storage_last_fr()` and `storage_fr_str()` for the FatFs result. Everything in
this library is read-only.
Check: `pio run` compiles.

### 4.3 Directory walk and positional reads

**Destination:** `lib/storage/storage_fs.h`, `lib/storage/storage_fs.c`
**Source:** `D:\362Project\lib\storage\storage_fs.h` (1–100),
`D:\362Project\lib\storage\storage_fs.c` (1–230)

Copy `storage_fs.h`, then replace the comment at lines 6–9 with a short note
that `lib/media` walks the card through these functions implemented by
`storage_fs.c`.

For `storage_fs.c`, bring over, in this order:

1. Includes, static path stack, `s_entry`, `s_filinfo`, the
   `storage_fs_file_t` struct and `s_files` (14–37).
2. `join_path` (40–63), `walk_dir` (65–121).
3. `storage_fs_walk` (123–139).
4. `storage_fs_open` (141–165), `storage_fs_size` (167–169),
   `storage_fs_read` (171–220), `storage_fs_close` (222–230).

Notes: the walker is depth-first, uses one static `FILINFO` and a path per
level (about 4 KB of `.bss`, little stack), and skips hidden/system entries.
Each of the two open-file slots has a 512-byte read-ahead window, so callers
can ask for a few bytes at a time without one seek per read.
`storage_fs_walk()` mounts the card if needed.
Check: `pio run` compiles.

### 4.4 Phase test

Replace `src/main.c` temporarily with this, build and flash with a FAT32 or
exFAT card inserted:

```c
#include <stdio.h>
#include "pico/stdlib.h"
#include "storage.h"
#include "storage_fs.h"

static bool visit(void *ctx, const storage_fs_entry_t *e, bool dir) {
    (void)ctx;
    if (dir) printf("[fs] dir  %s\n", e->path);
    else printf("[fs] file %s (%lu B)\n", e->name, (unsigned long)e->size);
    return true;
}
int main(void) {
    stdio_init_all();
    printf("[sd] init %d\n", storage_init());
    printf("[sd] mount %d (%s)\n", storage_mount(), storage_fr_str(storage_last_fr()));
    const storage_info_t *info = storage_info();
    printf("[sd] %s %llu B SPI %lu Hz\n", storage_card_type_str(info->card_type),
           (unsigned long long)info->capacity_bytes, (unsigned long)info->spi_hz);
    printf("[sd] set hz %lu\n", (unsigned long)storage_set_spi_hz(12500000));
    printf("[fs] walk %d\n", storage_fs_walk(STORAGE_ROOT, visit, NULL));
    storage_fs_file_t *f = storage_fs_open("0:/test.txt");
    if (f) {
        char buf[32];
        int32_t n = storage_fs_read(f, 0, buf, sizeof buf);
        printf("[fs] size %u read %d: %.*s\n", storage_fs_size(f), (int)n,
               (int)(n > 0 ? n : 0), buf);
        storage_fs_close(f);
    }
    printf("[sd] status: %s\n", storage_status_str(STORAGE_ERR_NO_CARD));
    storage_print_diagnostic();
    storage_unmount();
    printf("[sd] mounted after unmount %d\n", storage_mounted());
    for (;;) { tight_loop_contents(); }
}
```

Expect a mount result, card type and size, a root listing (first 12 entries in
`storage_print_diagnostic()`), and the first bytes of `test.txt` if that file
exists. With no card, mount fails cleanly with `FR_NOT_READY` or
`no card responded on SPI1`. This `main.c` is replaced in a later phase.

## Phase 5: Media

Adds the media layer: TJpgDec for album art, tag parsers for MP3/FLAC/WAV/Ogg, the flash media pack (PPAK) reader, the 1 MB scan cache in flash, the album-art decoder, and the library index that turns a pack (or an SD card) into the `ui_library_t` the UI consumes. At the end of the phase the firmware reads a pack from flash, parses every file once, caches the index and one 120x120 cover per album, and serves tracks and covers from RAM/flash without touching the SD card.

**Files touched:**
- `lib/tjpgd/tjpgd.c`, `lib/tjpgd/tjpgd.h`, `lib/tjpgd/tjpgdcnf.h`
- `lib/ui/ui.h` (header only; the implementations come in phase 6)
- `lib/media/flash_layout.h`, `lib/media/media_source.h`, `lib/media/media_stream.h`
- `lib/media/media_meta.h`, `lib/media/media_meta_internal.h`, `lib/media/media_meta_util.c`
- `lib/media/media_meta_mp3.c`, `lib/media/media_meta_wav.c`, `lib/media/media_meta_flac.c`, `lib/media/media_meta_ogg.c`
- `lib/media/media_meta.c`
- `lib/media/media_pack.h`, `lib/media/media_pack.c`
- `lib/media/media_flash_pico.c`
- `lib/media/media_cache.h`, `lib/media/media_cache.c`
- `lib/media/media_art.h`, `lib/media/media_art.c`
- `lib/media/media_library.h`, `lib/media/media_library_internal.h`, `lib/media/media_library.c`
- `lib/media/media_library_sd.c`

### 5.1 Third-party JPEG decoder (tjpgd)

**Destination:** `lib/tjpgd/tjpgd.c`, `lib/tjpgd/tjpgd.h`, `lib/tjpgd/tjpgdcnf.h`
**Source:** `D:\362Project\third_party\tjpgd\tjpgd.c` (lines 1-1153), `...tjpgd.h` (1-102), `...tjpgdcnf.h` (1-32)
Bring over, in this order:
1. `tjpgdcnf.h` whole (32 lines): the build configuration.
2. `tjpgd.h` whole (102 lines): `JDEC`, `JRECT`, `JRESULT`, `jpeg_infunc_t`, `jpeg_outfunc_t`, `jd_prepare()`, `jd_decomp()`.
3. `tjpgd.c` whole (1153 lines): `jd_prepare`, `jd_decomp` and the static decoder internals.

Notes:
- These are third-party files: copy them whole, do not reformat, do not split them.
- The configuration in `tjpgdcnf.h` is what `lib/media/media_art.h` assumes: `JD_SZBUF 512`, `JD_FORMAT 1` (RGB565, the 5-6-5 layout `lib/gfx` and the ST7796 take as-is), `JD_USE_SCALE 1` (needed for the 1/2, 1/4, 1/8 prescale), `JD_TBLCLIP 1`, `JD_FASTDECODE 1`. Keep `JD_FORMAT 1`; `0` would produce RGB888 and break the scaler.
- `tjpgd.h` lines 14-21 select hand-written integer typedefs only when `_WIN32` is defined; the ARM toolchain takes the `<stdint.h>` branch (lines 22-24), so leave that block untouched.
- The three destination files exist as empty placeholders; overwrite them.
- Nothing includes `tjpgd.h` yet, so PlatformIO may not build `lib/tjpgd` until step 5.12.

Check: `pio run` still compiles the existing sources (tjpgd is not pulled in yet).

### 5.2 Shared headers and the public UI header

**Destination:** `lib/media/flash_layout.h`, `lib/media/media_source.h`, `lib/media/media_stream.h`, `lib/ui/ui.h`
**Source:** `D:\362Project\lib\media\flash_layout.h` (1-109), `...media_source.h` (1-44), `...media_stream.h` (1-142), `D:\362Project\lib\ui\ui.h` (1-227)
Bring over, in this order:
1. `flash_layout.h` whole: the 16 MB flash map (`MEDIA_PACK_OFFSET`, `MEDIA_CACHE_OFFSET`, `MEDIA_CACHE_SIZE`), the four `MEDIA_FLASH_STATIC_ASSERT`s, the inline `media_flash_ptr()` and the prototypes `media_flash_erase()` / `media_flash_program()`.
2. `media_source.h` whole: `media_source_t` (`read`, `size`, `xip_base`, `ctx`) and the inline `media_read_exact()`.
3. `media_stream.h` whole: `MEDIA_STREAM_MP3_FRAME_MIN`, `MEDIA_STREAM_INPUT_BUFFERS`, `MEDIA_STREAM_MCLK_44K1`, `MEDIA_STREAM_MCLK_48K` and the audio-integration notes.
4. `ui.h` whole: `ui_button_t`, `ui_input_type_t`, `ui_input_event_t`, `ui_track_info_t`, `ui_play_state_t`, `ui_cmd_type_t`, `ui_command_t`, `ui_list_kind_t`, `ui_list_item_t`, `ui_library_t`, `ui_config_t`, `ui_perf_t` and every prototype.

Notes:
- `ui.h` is taken whole here because `media_library.h` includes it (the library hands the UI a `ui_library_t`). Only the header is written now; the `.c` files that define these functions are phase 6. `ui.h` includes `gfx_image.h`, which phase 1 provides.
- Exact edits (comments that describe a PC build that is not part of this project):
  - `flash_layout.h` lines 3-4: shorten the `@brief` to "The 16 MB onboard QSPI flash map."
  - `flash_layout.h` lines 6-7: replace the two-line note with "The only device-specific part is the two flash primitives below (XIP pointer + erase/program)."
  - `flash_layout.h` line 43: shorten the comment to `/** QSPI erase/program granularity. */`.
  - `media_source.h` lines 5-7: end the sentence after "...on the SD card later." and drop the trailing clause about a file on a PC.
  - `media_stream.h` lines 6-10: replace the whole paragraph with "This header is documentation plus a few constants; it contains no code. It is the agreement between lib/media and the audio code that calls media_library_track()."
- `media_stream.h` is documentation plus four macros; it has no translation unit.

Check: `pio run` compiles (new headers unused, no new objects).

### 5.3 Tag parser helpers

**Destination:** `lib/media/media_meta.h`, `lib/media/media_meta_internal.h`, `lib/media/media_meta_util.c`
**Source:** `D:\362Project\lib\media\media_meta.h` (1-104), `...media_meta_internal.h` (1-156), `...media_meta_util.c` (1-511)
Bring over, in this order:
1. `media_meta.h` whole: `media_format_t`, `media_art_type_t`, `media_art_enc_t`, `media_art_ref_t`, `MEDIA_TITLE_MAX`/`MEDIA_NAME_MAX`/`MEDIA_GENRE_MAX`, `media_meta_t`, `media_status_t`, `MEDIA_META_SCRATCH_MIN`, `media_meta_parse()`, `media_format_name()`.
2. `media_meta_internal.h` whole: `meta_ctx_t`, `meta_scratch_t`, `meta_scratch_split`, `meta_read`, the little/big endian readers, `meta_text`, `meta_text_cstr`, `meta_parse_index`, `meta_parse_year`, `meta_genre_name`, `meta_genre_apply`, `meta_art_type_magic`, `meta_copy_text`, `meta_comment_apply`, `meta_seq_t` with `meta_seq_init`/`meta_seq_u8`/`meta_seq_skip`/`meta_seq_skip_raw`/`meta_seq_raw`/`meta_seq_at_end`, `meta_art_info_t`, `meta_id3v2_parse()`, the four `meta_parse_*` prototypes and `meta_art_take()`.
3. `media_meta_util.c` includes (lines 1-9), then in order:
   - `meta_scratch_split` (14-33), `meta_read` (35-39).
   - `meta_u16le` (41), `meta_u32le` (43-46), `meta_u32be` (48-51), `meta_u24be` (53-55), `meta_u64be` (57-59), `meta_u64le` (61-63), `meta_syncsafe` (65-68).
   - `utf8_out_t` (73-78), `out_cp` (80-110), `out_byte` (112), `out_finish` (114-117), `utf8_next` (120-152), `meta_text` (154-235), `meta_text_cstr` (237-239).
   - `parse_uint` (244-259), `meta_parse_index` (261-273), `meta_parse_year` (275-285).
   - `genre_names[]` (288-309), `meta_genre_name` (311-314), `meta_genre_apply` (316-344).
   - `meta_art_type_magic` (346-351).
   - `meta_seq_init` (356-370), `seq_fill` (372-397), `meta_seq_u8` (399-413), `meta_seq_skip` (415-430), `meta_seq_skip_raw` (432-441), `meta_seq_raw` (443), `meta_seq_at_end` (445-447).
   - `meta_copy_text` (449-451), `key_is` (453-463), `meta_comment_apply` (465-498), `meta_art_take` (500-511).

Notes: `meta_scratch_split` splits the caller's scratch buffer into `seq`/`text`/`aux`; 2048 bytes is the minimum (`MEDIA_META_SCRATCH_MIN`). `meta_seq_t` keeps raw file offsets while hiding ID3 unsynchronisation, which is what the art references need. `meta_genre_name` indexes the 80-entry ID3v1 table.

Check: `pio run` compiles `media_meta_util.c`. Expect "defined but not used" warnings on the statics (`out_*`, `utf8_next`, `seq_fill`, `parse_uint`, `key_is`) until the parsers arrive; they are harmless.

### 5.4 MP3: ID3v1, ID3v2 and MPEG frames

**Destination:** `lib/media/media_meta_mp3.c`
**Source:** `D:\362Project\lib\media\media_meta_mp3.c` (1-641)
Bring over, in this order:
1. Includes (lines 1-8), `id3v1_fill` (13-37).
2. `id3_id_valid` (42-48), the `ID_IS` macro (50), `set_text_field` (52-55), `set_genre` (57-64), `set_index` (66-81), `set_year` (83-89), `apply_text_frame` (91-109).
3. `parse_picture` (115-212): builds a `meta_art_info_t` from an APIC frame, including ID3v2.2 PIC and unsynchronised payloads.
4. `meta_id3v2_parse` (214-366): walks the tag, applies text frames, collects the best picture, returns the tag end.
5. The MPEG section: `mp3_frame_t` (371-381), the five bitrate tables `br_mpeg1_l1` .. `br_mpeg2_l23` (382-391), `mp3_header` (393-436), `mp3_find_frame` (438-479), `mp3_vbr_info` (481-542), `meta_mp3_detect` (544-565), `meta_parse_mp3` (567-641).

Notes: `meta_id3v2_parse` is declared in `media_meta_internal.h` (step 5.3) because the WAV `id3 ` chunk reuses it. `meta_parse_mp3` sets `audio_offset`/`audio_size` after the tag and fills `title` from the file name when the tag has none.

Check: `pio run` compiles `media_meta_mp3.c` (its callees exist; unused statics warn until `meta_parse_mp3`'s caller exists in 5.8).

### 5.5 WAV

**Destination:** `lib/media/media_meta_wav.c`
**Source:** `D:\362Project\lib\media\media_meta_wav.c` (1-192)
Bring over, in this order:
1. Includes (1-6) and the `wav_fmt_t` typedef (9-17).
2. `wav_parse_fmt` (19-36), `wav_key_is` (38-40), `wav_list_info` (42-84), `merge_text` (86-88), `wav_id3_chunk` (91-123).
3. `meta_parse_wav` (125-192).

Notes: `wav_id3_chunk` calls `meta_id3v2_parse()` (step 5.4). `wav_list_info` reads `LIST/INFO` (`INAM`, `IART`, `IPRD`, `IGNR`, `ITRK`) and `merge_text` never overwrites text that a previous chunk already set.

Check: `pio run` compiles `media_meta_wav.c`.

### 5.6 FLAC

**Destination:** `lib/media/media_meta_flac.c`
**Source:** `D:\362Project\lib\media\media_meta_flac.c` (1-198)
Bring over, in this order:
1. Includes (1-6), `mime_type` (9-13).
2. `flac_streaminfo` (15-30): rate/channels/bits/duration from the 18-byte STREAMINFO block.
3. `flac_comment` (32-81): Vorbis comments through `meta_comment_apply()`.
4. `flac_picture` (83-141): fills `media_art_ref_t` with `MEDIA_ART_ENC_RAW` for an embedded JPEG/PNG.
5. `meta_parse_flac` (143-198).

Notes: `mime_type` is a file-local helper; the Ogg parser has its own copy in step 5.7 (both are `static`, so the identical name does not collide).

Check: `pio run` compiles `media_meta_flac.c`.

### 5.7 Ogg Vorbis / Ogg Opus

**Destination:** `lib/media/media_meta_ogg.c`
**Source:** `D:\362Project\lib\media\media_meta_ogg.c` (1-535)
Bring over, in this order:
1. Includes (1-7), `ogg_stream_t` (11-30), `ogg_art_t` (32-41).
2. `ogg_open_page` (43-75), `ogg_read` (77-118), `ogg_skip_bytes` (120-127), `ogg_skip_packet` (130-151), `ogg_audio_pos` (154-171).
3. `b64_t` (176-182), `b64_feed` (184-198), `mime_type` (200-204), `picture_header` (207-238), `key_is_picture` (243-252).
4. `ogg_comment` (254-377): identification header (rate/channels/duration or pre-skip), Vorbis comments, `METADATA_BLOCK_PICTURE`.
5. `find_last_page` (382-406), `last_granule` (408-428), `meta_parse_ogg` (433-535).

Notes: the picture is stored base64 inside a FLAC PICTURE structure; `media_art_ref_t.encoding` becomes `MEDIA_ART_ENC_BASE64` and `inner_offset`/`inner_size` point at the JPEG inside the decoded block, which is what step 5.12's reader decodes. Duration comes from the last page granule (for Opus, minus pre-skip).

Check: `pio run` compiles `media_meta_ogg.c`.

### 5.8 Format dispatch

**Destination:** `lib/media/media_meta.c`
**Source:** `D:\362Project\lib\media\media_meta.c` (1-84)
Bring over, in this order:
1. Includes (1-6), `title_from_filename` (9-26).
2. `media_meta_parse` (28-66): sniffs `fLaC`, `RIFF...WAVE`, `OggS`, `ID3` or an MPEG frame and dispatches.
3. `media_format_name` (68-84).

Notes: `media_meta_parse` zeroes `media_meta_t` before parsing and is the only public entry point of the tag layer; it needs at least `MEDIA_META_SCRATCH_MIN` (2048) bytes of scratch.

Check: `pio run` compiles `media_meta.c` and the whole tag layer now links (nothing calls it yet).

### 5.9 PPAK media pack reader

**Destination:** `lib/media/media_pack.h`, `lib/media/media_pack.c`
**Source:** `D:\362Project\lib\media\media_pack.h` (1-132), `...media_pack.c` (1-258)
Bring over, in this order:
1. `media_pack.h` whole: the format constants, `media_pack_file_t`, `media_pack_t`, `MEDIA_PACK_MAX_SOURCES`, `media_crc32`, `media_crc32_update` and the accessors.
2. `media_pack.c` includes (1-10), `rd16` (14-16), `rd32` (18-21), the `s_crc_nibble` table (27-32), `media_crc32_update` (34-42), `media_crc32` (44-48).
3. `name_valid` (51-81), `entry_at` (83-118), `media_pack_open` (120-168).
4. `media_pack_count` (170), `media_pack_total_size` (174), `media_pack_toc_crc` (178), `media_pack_cache_key` (182-192), `media_pack_name` (194-200), `media_pack_file_at` (202-205).
5. `pack_read` (207-223), `media_pack_source_ex` (225-238), `media_pack_source` (240-250), `media_pack_verify` (252-258).

Notes:
- Exact comment edits: `media_pack.c` lines 2-4, shorten the `@brief` to "@brief PPAK reader. All flash access goes through media_flash_ptr() from flash_layout.h."; `media_pack.h` lines 21-22 drop the parenthetical after "through the XIP window"; `media_pack.h` line 25 delete the one-line note that ends the file comment.
- `media_pack_open` needs a pack written at `MEDIA_PACK_OFFSET` (1 MB). With blank flash it returns false, which the library treats as "no pack".
- The pack is memory-mapped, so `media_source_t.xip_base` points into XIP and a decoder can DMA from it.

Check: `pio run` compiles `media_pack.c`.

### 5.10 Flash erase/program primitives

**Destination:** `lib/media/media_flash_pico.c`
**Source:** `D:\362Project\lib\media\media_flash_pico.c` (1-103)
Bring over, in this order:
1. Includes (13-22), `MEDIA_FLASH_SAFE_TIMEOUT_MS` (26-28), `media_flash_job_t` (30-34), `s_job` (36).
2. `media_flash_erase_cb` (37-40), `media_flash_program_cb` (42-44), `media_flash_execute` (57-62), `media_flash_erase` (67-79), `media_flash_program` (81-94).

Notes:
- `media_flash_execute` is the reason `platformio.ini` pins SDK 2.3.1: it calls `multicore_lockout_ready()`, which exists in the SDK 2.3 multicore API (an older SDK has no such function). It also calls `flash_safe_execute()` from `pico_flash`, listed under `custom_sdk_components`.
- If core 1 is running it must have called `flash_safe_execute_core_init()`; the boot scan runs before `multicore_launch_core1()`, and in that window the function disables interrupts locally instead.
- Exact edit: line 15 is `#if defined(PICO_ON_DEVICE)` and lines 96-102 are the `#else` stub for other targets. Delete line 15 and lines 96-102, leaving the body from `#include <string.h>` to `media_flash_program()` unconditional. Also delete the three-line note at lines 9-11 (the last sentence of the file comment).

Check: `pio run` compiles and links `media_flash_pico.c` (it is pulled into the link once the cache uses it in 5.11).

### 5.11 Scan cache

**Destination:** `lib/media/media_cache.h`, `lib/media/media_cache.c`
**Source:** `D:\362Project\lib\media\media_cache.h` (1-149), `...media_cache.c` (1-336)
Bring over, in this order:
1. `media_cache.h` whole: header layout constants, `MEDIA_CACHE_USER_SIZE`, and `media_cache_begin/reset/write/commit/commit_ex/user/valid/used/ptr`.
2. `media_cache.c` includes (1-13), `rd16` (17-19), `rd32` (21-24), `wr16` (26-29), `wr32` (31-34), `media_cache_state_t` + `s_cache` (40-51).
3. `header_ok` (55-77), `write_header` (79-112), `sector_begin` (114-138), `cache_flush` (140-173).
4. `media_cache_begin` (175-196), `media_cache_reset` (198-211), `media_cache_write` (213-266), `media_cache_commit` (268-270), `media_cache_commit_ex` (272-294), `media_cache_user` (296-310), `media_cache_valid` (312-325), `media_cache_used` (327-329), `media_cache_ptr` (331-336).

Notes:
- Exact comment edits: `media_cache.c` lines 2-4 shorten the `@brief` to "Append-only cache writer/reader. Low-level flash access goes through the two primitives in flash_layout.h."; `media_cache.h` line 32 delete the one-line note that ends the file comment.
- 4 KB RAM staging buffer (`s_cache.buf`), 256-byte flash pages, one 4 KB header sector. Records only become durable after `media_cache_commit()`; a crash mid-scan is resumed from the recorded `used` value rounded up to the next page.
- Not thread safe, and never call the write path during playback: erase/program stalls all XIP on both cores.

Check: `pio run` compiles `media_cache.c` and links `media_flash_pico.c`.

### 5.12 Album art: filtering reader

**Destination:** `lib/media/media_art.h`, `lib/media/media_art.c`
**Source:** `D:\362Project\lib\media\media_art.h` (1-144), `...media_art.c` (1-300)
Bring over, in this order:
1. `media_art.h` whole: `MEDIA_ART_SIZE`, `MEDIA_ART_PIXELS`, `MEDIA_ART_WORK_SIZE`, `media_art_status_t`, `media_art_decode_120()`, `media_art_placeholder_120()`.
2. `media_art.c` includes (11-15), the guarded `tjpgd.h` include (17-29, the `_MINGW32` block: leave it, it compiles out on the ARM toolchain), then the tunables `ART_IO_BUF` (35) and `ART_MAX_SIDE` (37-43).
3. `art_reader_t` (59-78), `art_b64_val` (81-89), `art_rd_fill` (92-111), `art_rd_raw_byte` (114-118), `art_rd_byte` (121-193), `art_rd_read` (196-243), `art_rd_init` (249-273), `art_rd_skip` (276-286), `art_rd_sniff_soi` (289-300).

Notes:
- Exact edit: `media_art.h` lines 86-87 point at an external test program that measures the TJpgDec pool; delete those two lines (the derivation above them stays).
- The reader turns three encodings into one plain JPEG byte stream: `MEDIA_ART_ENC_RAW` (memcpy straight from the source), `MEDIA_ART_ENC_ID3_UNSYNC` (0xFF 0x00 -> 0xFF) and `MEDIA_ART_ENC_BASE64` (base64 text decoded, then restricted to `inner_offset`/`inner_size`).

Check: `pio run` compiles; the reader statics are unused until 5.14 (warnings only).

### 5.13 Album art: scaler state and TJpgDec glue

**Destination:** `lib/media/media_art.c` (same file, append below the reader)
**Source:** `D:\362Project\lib\media\media_art.c` (302-685)
Bring over, in this order:
1. `ART_BAND_PIXELS` (316), `art_band[]` (319), `art_rowacc_t` (322-325), `art_ctx_t` (328-346), `ART_CTX_MAX` and its `_Static_assert` (348-349).
2. `art_expand` (351-360), `art_rgb565` (363-366), `art_flush_row` (369-386), `art_acc_row` (389-399), `art_box_row` (410-486), `art_overlap` (492-501), `art_band_row` (504-508), `art_up_rows` (517-570), `art_band_flush` (573-601).
3. `art_outfunc` (604-644), `art_infunc` (647-652), `art_choose_scale` (655-663), `art_status` (666-685).

Notes: `art_band[]` is the 7.7 KB static that turns TJpgDec's column-at-a-time MCU delivery back into rows; it makes the decoder non-reentrant (scan task only). `art_choose_scale` picks the 1/2, 1/4 or 1/8 prescale so the scaled shorter side stays >= 120 px.

Check: `pio run` compiles (statics still unused).

### 5.14 Album art: public decode

**Destination:** `lib/media/media_art.c` (same file)
**Source:** `D:\362Project\lib\media\media_art.c` (687-759)
Bring over, in this order:
1. `media_art_decode_120` (691-759).

Notes: caller supplies `out_rgb565` (28800 bytes) and a `MEDIA_ART_WORK_SIZE` (4096) TJpgDec pool; nothing is allocated. Only baseline JPEG decodes; progressive JPEG, PNG and everything else return `MEDIA_ART_ERR_FORMAT` so the caller falls back to the placeholder.

Check: `pio run` compiles `media_art.c` and pulls in `lib/tjpgd`.

### 5.15 Album art: placeholder painter

**Destination:** `lib/media/media_art.c` (same file)
**Source:** `D:\362Project\lib\media\media_art.c` (761-865)
Bring over, in this order:
1. `art_palette` (766-773), `art_note_pixel` (780-794), `art_note_cov` (797-813).
2. `media_art_placeholder_120` (815-865).

Notes: a seeded two-tone gradient with a vignette and a centred note; the same seed always draws the same image, so an album without a usable cover looks stable.

Check: `pio run` compiles `media_art.c` with no unused warnings left.

### 5.16 Library interface

**Destination:** `lib/media/media_library.h`, `lib/media/media_library_internal.h`
**Source:** `D:\362Project\lib\media\media_library.h` (1-286), `...media_library_internal.h` (1-64)
Bring over, in this order:
1. `media_library.h` whole: capacities, id bases, `media_album_art_state_t`, `media_scan_report_t`, `media_scan_progress_fn`, `media_scan_stats_t`, `media_track_info_t`, the `media_library_sd_open_fn`/`_close_fn` hooks, `struct media_library`, and the entry points (`media_library_scan`, `media_library_scan_sd`, `media_library_ui`, `media_library_stats`, `media_library_ready`, `media_library_track`, `media_library_release`).
2. `media_library_internal.h` whole: `MEDIA_LIB_SOURCE_PACK`/`_SD`, `MEDIA_SD_PATH_MAX`, `media_scan_begin`, `media_scan_one`, `media_scan_write_path`, `media_scan_finish`, `media_scan_load_cached`.

Notes:
- `media_library.h` includes `media_meta.h`, `media_pack.h`, `media_source.h` and `ui.h` — `ui.h` was written in 5.2, which is why that step exists in this phase.
- Exact edit: line 171 has a parenthetical after "the flash-pack-only build"; delete that parenthetical.

Check: `pio run` compiles both headers (no objects yet).

### 5.17 Library: helpers and record layout

**Destination:** `lib/media/media_library.c`
**Source:** `D:\362Project\lib\media\media_library.c` (1-211)
Bring over, in this order:
1. File comment and includes (1-17).
2. The on-cache layout block (19-105): `LIB_USER_MAGIC0..3`, `LIB_ROOT_MAGIC`, `LIB_LAYOUT_VERSION`, `LIB_ROOT_SIZE`, `LIB_TRACK_BLOCK`, `LIB_ARTIST_REC`, `LIB_ALBUM_REC`, `LIB_TRACK_TITLE_OFF`, `LIB_TRACK_ARTIST_OFF`, `LIB_INDEX_RESERVE`, the `TB_*`, `AR_*`, `SR_*`, `ROOT_OFF_*` offsets and `ART_STATE_UNTRIED`.
3. `rd16` (109-111), `rd32` (113-116), `wr16` (118-121), `wr32` (123-128).
4. `lower_ascii` (134-136), `ci_cmp` (138-155), `sort_key` (158-166), `name_cmp` (168-170), `name_eq_ci` (172-174), `name_hash` (176-191), `copy_name` (194-201), `copy_cache_str` (204-211).

Notes: `sort_key` skips a leading "The " so "The Beatles" sorts under B. `name_hash` seeds the placeholder art. All string fields are fixed-size records in the cache, which is why `copy_cache_str` truncates to the field length rather than to a buffer size.

Check: `pio run` compiles `media_library.c` (helpers unused yet).

### 5.18 Library: scan work area and sorting

**Destination:** `lib/media/media_library.c` (append)
**Source:** `D:\362Project\lib\media\media_library.c` (213-406)
Bring over, in this order:
1. `media_scan_work_t` (217-235), `s_work` (238), `s_zero_stats` (239).
2. `cmp_artist_ids` (245-251), `cmp_album_ids` (253-264), `cmp_album_artist_ids` (266-275), `track_disc_key` (277-279), `track_no_key` (281-283), `cmp_track_title` (285-291), `cmp_track_album` (293-308), `sort_ids` (311-321).
3. `find_artist` (327-334), `find_album` (336-344).
4. `cache_has_room_for_art` (350-354), `cache_art_image` (357-372), `decode_album_art` (378-406).

Notes: `s_work` is the whole scan working set (about 87 KB: 4 KB tag scratch, the 28.8 KB cover, the 4 KB TJpgDec pool, one 64-byte title per track, album/artist tables) and stays allocated in `.bss` — there is no malloc anywhere in the media layer. `decode_album_art` calls `media_art_decode_120()` and falls back to `media_art_placeholder_120()`.

Check: `pio run` compiles (larger `.bss`; unused-static warnings).

### 5.19 Library: cache load and resume

**Destination:** `lib/media/media_library.c` (append)
**Source:** `D:\362Project\lib\media\media_library.c` (408-616)
Bring over, in this order:
1. `range_ok` (412-420).
2. `load_index` (422-592): validates the root record, validates every offset, restores the order vectors, the per-track cache offsets and the `gfx_image_t` descriptors.
3. `media_scan_load_cached` (594-596).
4. `media_scan_begin` (602-616).

Notes: `load_index` is the cache-hit path: it performs no `media_meta_parse()` and no JPEG decode. `media_scan_begin` resets the cache and the work area for a full scan.

Check: `pio run` compiles.

### 5.20 Library: per-file scan and finish

**Destination:** `lib/media/media_library.c` (append)
**Source:** `D:\362Project\lib\media\media_library.c` (618-994)
Bring over, in this order:
1. `media_scan_one` (618-750): parse one file, upsert artist/album, write the track block, decode and cache the cover on the first track of an album, report progress.
2. `media_scan_write_path` (752-774): SD scans only, stores the file path in the cache.
3. `media_scan_finish` (776-994): placeholders for albums without art, sorted order vectors, record tables, root record, `media_cache_commit_ex()`.

Notes: `media_scan_one` returns -1 for a skipped file and -2 when a cache write failed (the caller must abort). The artist/album search uses `name_eq_ci` over `s_work`, which is why the work area must persist for the whole scan.

Check: `pio run` compiles.

### 5.21 Library: public scan API

**Destination:** `lib/media/media_library.c` (append)
**Source:** `D:\362Project\lib\media\media_library.c` (997-1085)
Bring over, in this order:
1. `full_scan` (997-1034).
2. `media_library_scan` (1040-1071), `media_library_stats` (1073-1075), `media_library_ready` (1077-1079), `media_library_release` (1081-1085).

Notes: `media_library_scan` opens the pack, then either loads the cached index (key match) or runs `full_scan`; a pack with zero usable tracks still returns true (check `stats.tracks`), so "no pack" and "empty pack" stay distinguishable.

Check: `pio run` compiles and links the flash-pack path end to end.

### 5.22 Library: UI provider and track view

**Destination:** `lib/media/media_library.c` (append)
**Source:** `D:\362Project\lib\media\media_library.c` (1087-1421)
Bring over, in this order:
1. `artist_index_of` (1091-1097), `album_index_of` (1099-1105), `track_index_of` (1107-1113), `artist_rec` (1115-1120), `album_rec` (1122-1127), `track_rec` (1129-1134).
2. `lib_count` (1136-1172), `lib_item_artist` (1174-1191), `lib_item_album` (1193-1228), `lib_item_song` (1230-1261), `lib_get_item` (1263-1301), `lib_get_album_art` (1303-1314).
3. `media_library_ui` (1316-1325), `audio_view_read` (1331-1350), `media_library_track` (1352-1421).

Notes: the provider callbacks run on the UI core for visible rows only; every string is read out of the cache with `media_cache_ptr()`, so no SD access and no allocation. `media_library_track` returns the `media_source_t` over the audio payload (`audio_offset`/`audio_size`), reusing one audio view per library; `source.xip_base` is valid for a pack library.

Check: `pio run` compiles; phase 5 is complete for the flash pack.

### 5.23 Library: SD backend

**Destination:** `lib/media/media_library_sd.c`
**Source:** `D:\362Project\lib\media\media_library_sd.c` (1-327)
Bring over, in this order:
1. Includes (17-25), `sd_key_ctx_t` (27-33), `sd_scan_view_t` (35-39), `sd_parse_ctx_t` (41-46).
2. `lower_ascii` (48-50), `has_ext` (52-64), `is_media_file` (67-71), `hash_bytes` (73-79), `key_visit` (85-105), `sd_scan_read` (111-127), `parse_visit` (129-181).
3. `sd_audio_read` (187-204), `rd32` (206-209), `sd_track_open` (211-250), `sd_track_close` (256-261).
4. `media_library_scan_sd` (263-327).

Notes: needs phase 4 (`storage.h`, `storage_fs.h`) and FatFS from `lib_deps`. The cache key is a hash of the file list (path, size, FAT stamp), so a second boot with the same card loads the index without opening a file. The scanners share `media_library.c`'s work area and the one flash cache; each ignores a cache written by the other (`source_kind` in the root record). `media_library_scan_sd` also fills `lib->sd_open`/`sd_close`, which is how `media_library_track` opens the audio file later.

Check: `pio run` compiles and links `media_library_sd.c` (needs the storage library present).

### 5.24 Phase test

Replace `src/main.c` with this (it is replaced again in phase 6):

```c
/* Phase 5 test: media pack, tag parser, cache-backed index, album art. */
#include <stdio.h>
#include "pico/stdlib.h"
#include "media_art.h"
#include "media_library.h"
#include "media_pack.h"

static media_library_t s_lib;

static void report(const media_scan_report_t *r) {
    printf("  [%2u/%2u] %-40s %s\n", (unsigned)(r->index + 1u), (unsigned)r->count,
           r->name, r->meta ? media_format_name((media_format_t)r->meta->format) : "skipped");
}

int main(void) {
    stdio_init_all();
    sleep_ms(2000); /* host attaches before the first line */
    media_pack_t probe;
    if (media_pack_open(&probe)) {
        printf("pack: %u files, %lu bytes\n", (unsigned)media_pack_count(&probe),
               (unsigned long)media_pack_total_size(&probe));
    } else {
        printf("pack: absent (no PPAK at MEDIA_PACK_OFFSET)\n");
    }
    const bool ok = media_library_scan(&s_lib, report);
    const media_scan_stats_t *st = media_library_stats(&s_lib);
    printf("scan %s: valid=%u cache_hit=%u files=%u tracks=%u albums=%u art=%u ph=%u\n",
           ok ? "ok" : "failed", (unsigned)st->valid, (unsigned)st->cache_hit,
           (unsigned)st->files, (unsigned)st->tracks, (unsigned)st->albums,
           (unsigned)st->art_albums, (unsigned)st->art_placeholders);
    media_track_info_t ti;
    if (media_library_track(&s_lib, MEDIA_LIB_TRACK_ID_BASE, &ti)) {
        printf("track 0: %s / %s  %lu ms  %s  %lu Hz %u ch  audio %lu B\n", ti.title,
               ti.artist, (unsigned long)ti.duration_ms,
               media_format_name((media_format_t)ti.format), (unsigned long)ti.sample_rate,
               (unsigned)ti.channels, (unsigned long)ti.source.size);
    } else {
        static uint16_t art[MEDIA_ART_PIXELS];
        media_art_placeholder_120(art, 7);
        printf("no track: placeholder pixel 0 = 0x%04X\n", (unsigned)art[0]);
    }
    for (;;) tight_loop_contents();
}
```

With a pack at 0xF00000 you should see one `[n/N]` line per file, the stats line with `cache_hit=0` on the first boot and `cache_hit=1` (and no per-file lines) after a reset, and the first track's title/artist/duration/format. Without a pack: "pack: absent", `scan failed: valid=0`, and the placeholder pixel. With no pack and no `MEDIA_LIB_TRACK_ID_BASE` entry the loop is still valid: it exercises `media_pack_open`, `media_library_scan`, `media_library_stats`, `media_library_track` and the art code.

## Phase 6: UI

Adds the strip renderer (`gfx_render`), the widget set, the animated menu/list screens, Now Playing, Settings/About and the core frame loop, plus the generated flash assets. At the end of the phase the panel shows the PiPod main menu, the on-board buttons move the selection and open screens, and every screen redraws only its dirty rectangles, with static rows and album art streamed straight from flash.

**Files touched:**
- `lib/gfx/gfx_render.h`, `lib/gfx/gfx_render.c`
- `lib/ui/ui_layout.h`, `lib/ui/ui_assets_sel.h`, `lib/ui/ui_internal.h`
- `lib/ui/ui_anim.h`, `lib/ui/ui_anim.c`
- `lib/ui/ui_widgets.h`, `lib/ui/ui_widgets.c`
- `lib/ui/ui_shared.c`
- `lib/ui/ui_menu.c`, `lib/ui/ui_nowplaying.c`, `lib/ui/ui_settings.c`
- `lib/ui/ui_core.c`
- `lib/ui/assets/ui_assets.h`, `ui_assets_480.h`, `ui_assets.c`, `ui_assets_480.c`, `ui_assets_build.c`

`lib/ui/ui.h` was already written in 5.2 and is not touched again.

### 6.1 Renderer: state, dirty rectangles, direct layers

**Destination:** `lib/gfx/gfx_render.h`, `lib/gfx/gfx_render.c`
**Source:** `D:\362Project\lib\gfx\gfx_render.h` (1-225), `...gfx_render.c` (1-247)
Bring over, in this order:
1. `gfx_render.h` whole: `GFX_STRIP_H`, `GFX_MAX_DIRTY`, `GFX_MAX_DIRECT`, `gfx_draw_fn`, the direct-layer API, the dirty-rect API and `gfx_render_stats_t`.
2. `gfx_render.c` includes (28-40), `gfx_direct_t` (45-49), the state block `s_buf[2][...]` through `s_stats` (51-56).
3. `now_us` (62-69), `screen_rect` (75-93), `rect_area` (95-97), `gfx_render_init` (99-107).
4. `gfx_direct_begin_frame` (109-111), `gfx_direct_add` (113-128), `gfx_direct_set_enabled` (130-132), `gfx_direct_enabled` (134-136), `direct_for_rect` (140-155).
5. `gfx_invalidate` (157-218), `gfx_invalidate_all` (220-227), `gfx_invalidate_exact` (229-243), `gfx_has_dirty` (245-247).

Notes:
- `GFX_SCREEN_W`/`GFX_STRIP_H` come from `gfx_config.h` (phase 1); the two strip buffers are `2 x 480 x 16` RGB565 = 30 KB.
- Exact edits for this project: delete the `#else #include <time.h> #endif` host branch in `gfx_render.c` lines 36-40 and replace the `now_us` body (62-69) with `return time_us_32();`; in `gfx_render.h` delete lines 105-106 (the clause after "the pixels are identical") and the second sentence of the `gfx_render_set_stats` comment at lines 214-216, keeping the rest of each comment.
- A dirty rect is served by a direct layer only when it has the layer's exact x and width and lies inside its rows; everything else goes through the strip path.

Check: `pio run` compiles `gfx_render.c` (the draw function `gfx_render` is declared but not defined yet; nothing calls it).

### 6.2 Renderer: draw and statistics

**Destination:** `lib/gfx/gfx_render.c` (append)
**Source:** `D:\362Project\lib\gfx\gfx_render.c` (249-349)
Bring over, in this order:
1. `gfx_render` (253-331).
2. `gfx_render_get_stats` (333-338), `gfx_render_reset_stats` (340-342), `gfx_render_set_stats` (344-349).

Notes: `gfx_render` splits every non-direct rect into bands of at most 16 rows, calls the scene callback per band and hands each band to `display_blit_async()`; the last transfer is deliberately left running (the next blit waits for it). Direct rects go out as one `display_blit_flash_async()` call and skip the callback.

Check: `pio run` compiles and links `lib/gfx`.

### 6.3 Layout and asset selection headers

**Destination:** `lib/ui/ui_layout.h`, `lib/ui/ui_assets_sel.h`
**Source:** `D:\362Project\lib\ui\ui_layout.h` (1-326), `...ui_assets_sel.h` (1-22)
Bring over, in this order:
1. `ui_layout.h` whole: the panel-size fallback (`GFX_SCREEN_W/H`), `UI_LAYOUT_LARGE`, and both geometry blocks (320x240 at lines 64-190, 480x320 at 196-322): status bar, rows, chevrons, Now Playing, About, and the `UI_FONT_*` roles.
2. `ui_assets_sel.h` whole: includes `ui_assets_480.h` when `UI_LAYOUT_LARGE`, else `ui_assets.h`.

Notes: `platformio.ini` defines `PIPOD_DISPLAY_ST7796=1`, so `gfx_config.h` gives 480x320, `UI_LAYOUT_LARGE` is 1 and the large block with the `font_inter_16/18/22sb/28b` roles is used. If that define is missing the 320x240 block and the small fonts are selected instead.

Check: `pio run` compiles (headers only).

### 6.4 Generated assets

**Destination:** `lib/ui/assets/ui_assets.h`, `ui_assets_480.h`, `ui_assets.c`, `ui_assets_480.c`, `ui_assets_build.c`
**Source:** `D:\362Project\lib\ui\assets\` (all five files: `ui_assets.h` 1-40+, `ui_assets_480.h` 1-40+, `ui_assets.c` 1-1522339 bytes, `ui_assets_480.c` 1-3099476 bytes, `ui_assets_build.c` 1-22)
Bring over, in this order:
1. `ui_assets.h` and `ui_assets.c` whole (320x240 set).
2. `ui_assets_480.h` and `ui_assets_480.c` whole (480x320 set).
3. `ui_assets_build.c` whole.

Notes:
- These are generated arrays (`scripts/gen_ui_assets.py`); copy them unchanged. Each set is `const` and 4-byte aligned, so it lives in XIP flash and the renderer can stream it with `display_blit_flash_async()`.
- `lib/ui/library.json` already contains `"srcFilter": ["+<*.c>", "+<assets/ui_assets_build.c>"]`. The first pattern matches only the `.c` files directly in `lib/ui/`, so `assets/ui_assets.c` and `assets/ui_assets_480.c` are not compiled on their own; the second adds `assets/ui_assets_build.c`, which includes exactly one of them based on `UI_LAYOUT_LARGE`. That is why both generated sets can sit in the folder: only the selected one is ever compiled (480x320: ~717 KB of pixel data), and there is no duplicate-symbol link error.
- Do not move the assets out of `lib/ui/assets/` and do not add them to `srcFilter`.

Check: `pio run` compiles `ui_assets_build.c` and the firmware grows by the 480x320 set (~734 KB); `ui_assets.c` must not appear in the build log.

### 6.5 Internal UI header

**Destination:** `lib/ui/ui_internal.h`
**Source:** `D:\362Project\lib\ui\ui_internal.h` (1-330)
Bring over, in this order:
1. Includes (13-22), `UI_MAX_DEPTH`, `UI_CACHE_ROWS`.
2. The private `UI_EV_*` enum (47-51), `ui_np_t` (58-70), `ui_screen_kind_t` (77-84), `ui_screen_t` (87-100), `ui_row_t` (103-107), `UI_ROW_CHEVRON` (110-112), `ui_status_t` (119-130).
3. The section of prototypes: `ui_library`, `ui_long_press_ms`, `ui_invalidate`, `ui_invalidate_exact`, `ui_invalidate_status`, `ui_invalidate_view_all`, `ui_build_direct_layers`, `ui_render_now`, `ui_nav_*`, then the `ui_shared_*` block, the `ui_menu_*` block, the `ui_settings_*` block and the `ui_nowplaying_*` block (136-324).

Notes: exact edit — `ui_render_now`'s comment has a second sentence at lines 173-174; delete it and keep "Registers the direct layers, runs gfx_render() and waits for the panel."

Check: `pio run` compiles (headers only).

### 6.6 Animation helpers

**Destination:** `lib/ui/ui_anim.h`, `lib/ui/ui_anim.c`
**Source:** `D:\362Project\lib\ui\ui_anim.h` (1-43), `...ui_anim.c` (1-46)
Bring over, in this order:
1. `ui_anim.h` whole: `ui_clamp01`, `ui_ease_out_cubic`, `ui_anim_factor`, `ui_anim_approach`, `ui_anim_close`.
2. `ui_anim.c` includes (6-8), `clampf` (10-18), `ui_clamp01` (20-22), `ui_ease_out_cubic` (24-27), `ui_anim_factor` (29-36), `ui_anim_approach` (38-41), `ui_anim_close` (43-46).

Notes: every animation is driven by a microsecond delta, so behaviour does not change with frame rate; `ui_anim_factor` clamps the delta to 100 ms and uses `expf` (needs `-lm`, which the SDK provides).

Check: `pio run` compiles `ui_anim.c`.

### 6.7 Widgets: text and status rectangles

**Destination:** `lib/ui/ui_widgets.h`, `lib/ui/ui_widgets.c`
**Source:** `D:\362Project\lib\ui\ui_widgets.h` (1-132), `...ui_widgets.c` (1-201)
Bring over, in this order:
1. `ui_widgets.h` whole: the `UI_COL_*` palette and all prototypes.
2. `ui_widgets.c` includes (11-18), `ui_band` (24-30), `ui_visible` (32-47), `ui_ascii` (49-64), `ui_text` (66-81), `ui_text_center` (83-99), `ui_text_right` (101-117), `ui_format_time` (119-134).
3. `ui_rect_status` (140-143), `ui_rect_status_left` (145-149), `ui_rect_status_right` (151-156), `ui_rect_title` (158-164), `ui_invalidate_status` (166-178), `ui_rect_play_glyph` (180-184), `ui_rect_mode_icons` (186-190), `ui_rect_battery` (192-196), `ui_rect_perf` (198-201).

Notes: `ui_ascii` replaces non-ASCII bytes with '?' because the fonts only cover 0x20-0x7E. `ui_invalidate_status` invalidates the title box exactly (it is a precomputed asset) and the two icon areas normally.

Check: `pio run` compiles (`ui_draw_status_bar` and the glyphs are declared in the header but not defined until 6.8/6.9; nothing calls them yet).

### 6.8 Widgets: glyphs

**Destination:** `lib/ui/ui_widgets.c` (append)
**Source:** `D:\362Project\lib\ui\ui_widgets.c` (203-340)
Bring over, in this order:
1. `ui_draw_glyph_play` (207-220), `ui_draw_glyph_battery` (222-249), `ui_draw_glyph_shuffle` (251-267), `ui_draw_glyph_repeat` (269-278).
2. `glyph_fill` (280-289), `spk_px` (292-294), `ui_draw_glyph_speaker_alpha` (296-326), `ui_draw_glyph_speaker` (328-330), `ui_draw_glyph_chevron` (332-340).

Notes: the speaker glyph with alpha is used by the volume overlay fade; `ui_draw_glyph_speaker` is the opaque wrapper around it.

Check: `pio run` compiles.

### 6.9 Widgets: selection, progress, scrollbar, status bar

**Destination:** `lib/ui/ui_widgets.c` (append)
**Source:** `D:\362Project\lib\ui\ui_widgets.c` (342-464)
Bring over, in this order:
1. `ui_draw_selection` (346-351), `ui_draw_progress` (353-387), `ui_draw_scrollbar` (389-413).
2. `status_title_baseline` (416-428), `ui_draw_status_bar` (430-464).

Notes: `ui_draw_status_bar` uses the `UI_ASSET_TITLE_*` constants and `ui_asset_status_title()` from the selected asset set (step 6.4); keep the include of `ui_assets_sel.h`.

Check: `pio run` compiles `ui_widgets.c` completely.

### 6.10 Cross-core state and the setters

**Destination:** `lib/ui/ui_shared.c`
**Source:** `D:\362Project\lib\ui\ui_shared.c` (1-304)
Bring over, in this order:
1. Includes (17-22), `UI_INPUT_QUEUE_LEN`/`UI_CMD_QUEUE_LEN`, the queues, the two critical sections and the state (`s_in_q` .. `s_cmd_dropped`) (24-35).
2. `shared_ready` (41-43), `copy_text` (45-58), `ui_shared_init` (64-85).
3. `ui_shared_post_event` (91-100), `ui_shared_pop_input` (102-107), `ui_shared_dropped_inputs` (109-111), `ui_shared_reset_dropped_inputs` (113-115), `ui_shared_post_cmd` (121-161), `ui_shared_post_simple` (163-169), `ui_poll_command` (171-179).
4. `ui_shared_snapshot` (185-197).
5. The setters the audio side calls: `ui_set_now_playing` (203-217), `ui_clear_now_playing` (220-231), `ui_set_play_state` (234-244), `ui_set_position` (247-257), `ui_set_volume` (260-273), `ui_set_battery` (276-290), `ui_set_modes` (293-304).

Notes: this file, not `ui_core.c`, holds `ui_set_*` and `ui_poll_command`: they are the two cross-core ends of the contract in `ui.h` (input/state in, commands out). The input queue is 32 entries, the command queue 16, and a full command queue coalesces the oldest `SEEK`/`SET_VOLUME` instead of dropping a user action. `ui_shared_post_event` is also the way `ui_core.c` posts its private `UI_EV_*` navigation events.

Check: `pio run` compiles `ui_shared.c`; `ui_post_input`/`ui_post_wheel`/`ui_post_button` are declared in `ui.h` and defined in 6.21.

### 6.11 Menus: row cache and screen setup

**Destination:** `lib/ui/ui_menu.c`
**Source:** `D:\362Project\lib\ui\ui_menu.c` (1-193)
Bring over, in this order:
1. Includes (16-23) and the static music-row table `s_music_rows` (30).
2. `cache_entry_t` (37-43), `s_cache` (44), `s_cache_next` (45), `cache_lookup` (47-55), `cache_fetch` (57-87).
3. `content_rect` (93-96), `menu_row_count` (98-111), `ui_menu_count` (113-118), `menu_row_view` (120-165).
4. `ui_menu_screen_reset` (171-178), `ui_menu_screen_init` (180-193).

Notes: one implementation drives the root menu, the Music menu, Settings and every library list; the ring cache (`UI_CACHE_ROWS` = 10) holds the `ui_list_item_t` for the visible rows, keyed by (list, parent, index). `menu_row_count` dispatches to `ui_settings_count()`, the library provider, or a static table.

Check: `pio run` compiles `ui_menu.c` (rest of the file later; unused-static warnings).

### 6.12 Menus: scrolling and activation

**Destination:** `lib/ui/ui_menu.c` (append)
**Source:** `D:\362Project\lib\ui\ui_menu.c` (195-406)
Bring over, in this order:
1. `ui_menu_prefetch` (195-218).
2. `ui_menu_step` (224-283).
3. `ui_menu_wheel` (289-311).
4. `ui_menu_activate` (313-406).

Notes: this is the list-scrolling logic the phase brief expects in the UI work: `ui_menu_wheel` clamps the new selection (and hands a Settings wheel to `ui_settings_wheel()`), while `ui_menu_step` keeps the selection in the visible window, animates `scroll_px`/`hl_y` with `ui_anim_factor`/`ui_anim_close` from 6.6, and invalidates only the content area while the list moves and the union of the old and new highlight when it settles. `ui_menu_activate` handles the static rows (push Music/Now Playing/Settings, post `UI_CMD_SHUFFLE_ALL`) and library rows (`UI_CMD_PLAY_LIST` then push Now Playing).

Check: `pio run` compiles (calls into `ui_nav_*`, `ui_shared_post_*` and `ui_nowplaying_*` resolve at link time from 6.10/6.15/6.18).

### 6.13 Menus: invalidation, direct rows, drawing

**Destination:** `lib/ui/ui_menu.c` (append)
**Source:** `D:\362Project\lib\ui\ui_menu.c` (408-602)
Bring over, in this order:
1. `ui_menu_invalidate_row` (408-415), `menu_rows_settled` (424-433), `menu_row_asset` (437-445), `ui_menu_direct_layers` (447-462), `ui_menu_invalidate_view` (464-501).
2. `ui_screen_title` (507-541), `ui_menu_draw` (543-602).

Notes: `menu_row_asset` returns a precomputed row image only for the static Main/Music/Settings rows (one per title), and `ui_menu_direct_layers` registers it only while the screen is settled (no scroll, highlight exactly on a row). `ui_menu_draw` paints the rows for the visible window and the selection gradient over the selected row.

Check: `pio run` compiles `ui_menu.c` completely.

### 6.14 Now Playing: rectangles and artwork

**Destination:** `lib/ui/ui_nowplaying.c`
**Source:** `D:\362Project\lib\ui\ui_nowplaying.c` (1-274)
Bring over, in this order:
1. Includes (14-20) and the tunables `VOL_TIMEOUT_US`, `VOL_FADE_S`, `SCRUB_IDLE_US`, `SCRUB_DEBOUNCE_US`, `SCRUB_FAST_MS`, `SCRUB_SLOW_MS` (22-28).
2. The `s_np` state struct (30-76).
3. `title_rect` (82-86), `track_text_rect` (90-93), `progress_rect` (95-98), `art_image_rect` (103-106), `reflection_rect` (108-111), `progress_px` (113-121), `scrub_exit` (123-133).
4. `album_art` (139-154), `art_px` (157-159), `draw_reflection` (161-189), `draw_art` (191-224).
5. `glyph_fill` (230-239), `draw_volume` (241-274).

Notes: artwork comes from the library provider as a `gfx_image_t` (120x120 from the media library, or NULL for the built-in placeholder) and is scaled to `UI_ART_SIZE` with the `UI_ART_SCALE_NUM/DEN` ratio; the reflection is a mirrored, faded copy below the image. The volume overlay replaces the progress block and fades out over `VOL_FADE_S`.

Check: `pio run` compiles (public screen functions still missing; unused-static warnings).

### 6.15 Now Playing: the screen

**Destination:** `lib/ui/ui_nowplaying.c` (append)
**Source:** `D:\362Project\lib\ui\ui_nowplaying.c` (276-609)
Bring over, in this order:
1. `ui_nowplaying_reset` (280-300), `ui_nowplaying_wheel` (302-345), `ui_nowplaying_direct_layers` (347-357), `ui_nowplaying_invalidate_view` (359-371), `ui_nowplaying_click` (373-392).
2. `ui_nowplaying_step` (394-528).
3. `ui_nowplaying_draw` (534-609).

Notes: the wheel changes volume, or scrubs when scrub mode is on (SELECT toggles it, 2 s idle exits); seeks are posted with a 10 Hz debounce. `ui_nowplaying_step` advances the marquee, the overlay fade and the progress bookkeeping and invalidates only what changed (title box, art rectangle, progress block). `ui_nowplaying_direct_layers` registers the art image and its reflection as direct layers.

Check: `pio run` compiles `ui_nowplaying.c` completely.

### 6.16 Settings and About

**Destination:** `lib/ui/ui_settings.c`
**Source:** `D:\362Project\lib\ui\ui_settings.c` (1-221)
Bring over, in this order:
1. Includes (11-17), `UI_SETTING_ROWS` (24), `s_set` (26-32), the clock table `s_clock_hz` (37-38), `UI_CLOCK_DEFAULT_IDX` (39), `s_sub` (41-42).
2. `format_mhz` (47-67), `free_ram_kb` (69-79).
3. `ui_settings_init` (85-92), `ui_settings_sync` (94-100), `ui_settings_count` (102-104), `ui_settings_row` (106-144).
4. `ui_settings_activate` (146-173), `ui_settings_wheel` (175-189), `ui_settings_perf_overlay` (191-193), `ui_settings_about_draw` (195-221).

Notes: six rows, in this order: Backlight, Shuffle, Repeat, Display Clock, Performance overlay, About. Backlight is applied immediately with `display_set_backlight()`, the clock cycles through the four `clk_peri` dividers with `display_set_spi_clock()`, shuffle/repeat are posted as commands and follow `ui_settings_sync()` afterwards. `free_ram_kb` uses the linker symbols `__end__` and `__HeapLimit`; both exist in the SDK 2.3 memory map.

Check: `pio run` compiles `ui_settings.c`.

### 6.17 Core: state and helpers

**Destination:** `lib/ui/ui_core.c`
**Source:** `D:\362Project\lib\ui\ui_core.c` (1-114)
Bring over, in this order:
1. Includes (15-23) and the tunables `UI_FPS_DEFAULT`, `UI_LONG_PRESS_DEFAULT_MS`, `UI_TRANSITION_S` (27-29).
2. `ui_btn_state_t` (35-41), `s_cfg` (43-48), `s_stack`/`s_depth` (50-51), the transition state `s_tr` (53-58), `s_btn` (60), `s_np`/`s_prev` (62-63), the frame timing state (65-67), the tick state (69-70), `s_perf` (72-81), and the overlay state `s_perf_tick_us` .. `s_perf_was_on` (84-90).
3. `content_rect` (95-98), `ui_library` (100-102), `ui_long_press_ms` (104-106), `ui_invalidate` (108-110), `ui_invalidate_exact` (112-114).
4. The three forward declarations: `invalidate_content_view` (116) and `on_click`/`on_long` (166-167).

Notes: these are all `static` except the three accessors; most of the state is unused until 6.18-6.21, so expect "defined but not used" warnings at this step. The forward declarations are needed because `apply_snapshot` (6.19) and `transition_finish` (6.18) call functions defined later in the file.

Check: `pio run` compiles `ui_core.c` (many unused-static warnings; they disappear by 6.21).

### 6.18 Core: navigation stack

**Destination:** `lib/ui/ui_core.c` (append)
**Source:** `D:\362Project\lib\ui\ui_core.c` (118-125, 349-415)
Bring over, in this order:
1. `transition_finish` (118-125).
2. `ui_nav_push` (349-368), `ui_nav_push_list` (370-375), `ui_nav_push_now_playing` (377-385), `ui_nav_back` (387-400), `ui_nav_home` (402-415).

Notes: the stack is `UI_MAX_DEPTH` (8) levels of `ui_screen_t`; a push/pop starts a 220 ms slide by copying the outgoing screen into `s_tr.from`. `ui_nav_back`/`ui_nav_home` are the MENU click and MENU long-press. Each level keeps its own selection and scroll, so going back restores the previous view.

Check: `pio run` compiles (calls `ui_menu_screen_reset`, `ui_nowplaying_reset`, `gfx_invalidate_exact`).

### 6.19 Core: input derivation

**Destination:** `lib/ui/ui_core.c` (append)
**Source:** `D:\362Project\lib\ui\ui_core.c` (131-343)
Bring over, in this order:
1. `apply_snapshot` (131-160).
2. `seek_step` (169-181), `on_down` (183-191), `on_up` (193-211), `on_long` (213-229), `on_click` (231-259).
3. `process_holds` (261-280), `on_wheel` (282-315), `drain_input` (317-343).

Notes: adapters only post WHEEL/DOWN/UP; clicks, long presses and hold-repeat are derived here from `ui_long_press_ms()`. NEXT/PREV held seek by 3 s every 200 ms after the long-press delay, MENU long press goes home, PLAY/PAUSE toggles, SELECT activates the row (`ui_menu_activate`) or toggles scrub on Now Playing. `on_wheel` accelerates to 2 or 4 rows per tick on long lists and routes to `ui_menu_wheel` or `ui_nowplaying_wheel`. `drain_input` also handles the private `UI_EV_NAV_*` events.

Check: `pio run` compiles.

### 6.20 Core: drawing and invalidation

**Destination:** `lib/ui/ui_core.c` (append)
**Source:** `D:\362Project\lib\ui\ui_core.c` (421-650)
Bring over, in this order:
1. `step_animations` (421-452), `screen_draw` (454-466), `draw_content` (468-487), `current_title` (489-494), `build_status` (496-508), `scene_draw` (515-541), `update_perf_overlay` (543-573).
2. `invalidate_content_view` (582-595), `ui_invalidate_view_all` (597-605), `ui_build_direct_layers` (607-641), `ui_render_now` (643-650).

Notes: the scene callback paints the status bar plus the current screen; during a slide it paints the outgoing and incoming screens with a horizontal offset and lets the strip clip do the rest. `ui_build_direct_layers` declares the title box, the static menu rows and the album art as direct layers, but only for a settled screen; `ui_render_now` is the immediate-render hook declared in `ui_internal.h`.

Check: `pio run` compiles.

### 6.21 Core: public entry points and frame loop

**Destination:** `lib/ui/ui_core.c` (append)
**Source:** `D:\362Project\lib\ui\ui_core.c` (652-865)
Bring over, in this order:
1. `ui_post_input` (656-661), `ui_post_wheel` (663-669), `ui_post_button` (671-680), `post_nav` (682-688), `ui_go_home` (690-692), `ui_go_back` (694-696), `ui_show_now_playing` (698-700).
2. `ui_init` (702-757).
3. `ui_task` (759-819), `ui_run` (821-833), `ui_get_perf` (835-865).

Notes: `ui_init` requires the display to be up, initialises the renderer, the queues, Settings and Now Playing state, pushes the root screen, paints it once and returns; `ui_task` is one frame (snapshot, input, animations, direct layers, `gfx_render`) and `ui_run` paces it to `target_fps`. `ui_run` is `noreturn` and is the intended `multicore_launch_core1` entry.

Check: `pio run` compiles and links the whole UI; no unused-static warnings should remain.

### 6.22 Phase test

Replace `src/main.c` with this (phase 7 replaces it again):

```c
/* Phase 6 test: the UI on the panel, driven by the on-board buttons. */
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "display.h"
#include "input_buttons.h"
#include "media_library.h"
#include "ui.h"

static media_library_t s_media;

/* The old demo map uses GP2/3/4, which are the display SPI lines on this
 * board, so wire only the two on-board buttons here. */
static const input_button_map_t s_keys[] = {
    {21, UI_BTN_SELECT, true}, /* on-board SELECT */
    {26, UI_BTN_MENU, true},   /* on-board MENU */
};

/* Empty provider so the UI runs before a media pack exists. */
static uint32_t stub_count(ui_list_kind_t l, uint32_t p, void *c) { (void)l; (void)p; (void)c; return 0; }
static bool stub_item(ui_list_kind_t l, uint32_t p, uint32_t i, ui_list_item_t *o, void *c) {
    (void)l; (void)p; (void)i; (void)o; (void)c; return false;
}
static const gfx_image_t *stub_art(uint32_t id, void *c) { (void)id; (void)c; return NULL; }
static const ui_library_t s_stub = { stub_count, stub_item, stub_art, NULL };
static ui_config_t s_cfg;

static void ui_core(void) { ui_init(&s_cfg); ui_run(); }

int main(void) {
    stdio_init_all();
    display_config_t dc;
    display_default_config(&dc);
    dc.pin_cs = (uint)PIPOD_PIN_DISPLAY_CS;
    dc.pin_sck = (uint)PIPOD_PIN_DISPLAY_SCK;
    dc.pin_mosi = (uint)PIPOD_PIN_DISPLAY_MOSI;
    dc.pin_dc = (uint)PIPOD_PIN_DISPLAY_DC;
    dc.pin_rst = (uint)PIPOD_PIN_DISPLAY_RST;
    (void)display_init(&dc);

    (void)media_library_scan(&s_media, NULL);
    const ui_library_t *lib = media_library_ui(&s_media);
    s_cfg.library = lib != NULL ? lib : &s_stub;
    s_cfg.target_fps = 30;
    s_cfg.initial_volume = 60;
    s_cfg.long_press_ms = 600;

    input_buttons_init(s_keys, 2, 5);
    multicore_launch_core1(ui_core);

    for (;;) {
        input_buttons_poll();
        sleep_ms(2);
    }
}
```

You should see the white main menu with the "PiPod" status bar, the selected row highlighted in blue. On the board: GP21 (SELECT) opens a row, GP26 (MENU) goes back, a long press on MENU returns to the main menu, long press on SELECT on Now Playing toggles scrub. `input_buttons_default_map()` is the old demo map (GP2/3/4/8/9) and GP2/3/4 are the display SPI clock/data/DC pins on this board, so do not pass it here; add entries to `s_keys` only for pins that are actually free. Settings -> About shows the display clock and free RAM. With a media pack the Music sub-menu lists Playlists/Artists/Albums/Songs and Now Playing shows the cached cover; without one the lists are empty and the stub provider keeps the static menus usable.

## Phase 7: Player + final main.c

This phase adds WAV/MP3 decoding and the core-0 player state machine, then
assembles the final `src/main.c`. At the end the complete firmware scans the
SD card or the flash media pack, plays tracks with queue/shuffle/repeat,
switches outputs on jack events, and runs the UI on core 1. No legacy input or
debug-key module is copied.

**Files touched:**
- `lib/audio/wav.h`, `lib/audio/wav.c` (completed)
- `lib/audio/decoder.h`, `lib/audio/decoder.c`
- `lib/minimp3/minimp3.h` (new library folder)
- `src/player.h`, `src/player.c`
- `src/main.c` (final firmware, replacing the phase test)

### 7.1 Complete WAV parser and converter

**Destination / Source:** `lib/audio/wav.h`, `lib/audio/wav.c` /
`D:\362Project\lib\audio\wav.h` (1–16), `D:\362Project\lib\audio\wav.c` (1–58)

Expand the minimal files from step 2.3:

1. `wav.h`: copy the full header (1–16): `audio_wav_t`, `audio_wav_parse()`,
   `audio_wav_valid()`, `audio_wav_convert()`, `audio_rate_supported()`.
   Edit the comment on lines 8–9 to read:
   `/* Full RIFF parser for file sources. Firmware media sources are already`
   ` * sliced to the data chunk; use audio_wav_valid on their metadata. */`
2. `wav.c`: add `static uint16_t le16(...)` (3), `static uint32_t le32(...)`
   (4), `audio_wav_valid(...)` (9–12), `audio_wav_parse(...)` (13–44),
   `static int16_t sample(...)` (45–49) and `audio_wav_convert(...)` (50–58)
   around the `audio_rate_supported()` already brought over in step 2.3.

Notes: `audio_wav_parse()` checks RIFF/WAVE, `fmt ` and `data` chunks and
accepts 1–2 channels at 8/16/24 bits; `audio_wav_convert()` produces signed
16-bit interleaved stereo (mono is duplicated). `le32()` calls `le16()`, so
keep that order. Every function of `wav.c` now appears in exactly one step.

Check: `pio run` compiles.

### 7.2 MP3 decoder and minimp3

**Destination:** `lib/audio/decoder.h`, `lib/audio/decoder.c`,
`lib/minimp3/minimp3.h`
**Source:** `D:\362Project\lib\audio\decoder.h` (1–25),
`D:\362Project\lib\audio\decoder.c` (1–89),
`D:\362Project\third_party\minimp3\minimp3.h` (whole, 81,023 bytes)

Bring over, in this order:

1. `decoder.h`: copy whole (1–25): `audio_decoder_t` (source, WAV config,
   `mp3dec_t`, 2×4710-byte input, `MINIMP3_MAX_SAMPLES_PER_FRAME` PCM buffer,
   offset/use/rate/duration/seek/frames/format flags) and the four prototypes.
2. `minimp3.h`: copy the third-party header whole into a new `lib/minimp3/`
   folder, including its license notice and the local `MINIMP3_STATIC_SCRATCH`
   change described in `third_party/minimp3/VENDORED.md`. No `.c` file is
   needed and no edit to `minimp3.h` is made.
3. `decoder.c`: the four defines on lines 1–4 go **before** the include on line
   5. `MINIMP3_IMPLEMENTATION` is defined here, in `decoder.c` line 1, not in
   `minimp3.h` and not in a separate translation unit; `MINIMP3_ONLY_MP3`,
   `MINIMP3_NO_SIMD` and `MINIMP3_STATIC_SCRATCH` (lines 2–4) keep the decoder
   scalar, Layer III only, with scratch off the 4 KB stack.
4. `static int32_t read_bytes(...)` (13–20): bounded copy from XIP or `read()`
   callback; no XIP streaming ownership is taken.
5. `bool audio_decoder_open(...)` (21–31), `int audio_decoder_step(...)`
   (32–71), `void audio_decoder_seek(...)` (72–86),
   `uint32_t audio_decoder_position(...)` (87–89).

Notes: each step decodes at most one MP3 frame or 256 WAV frames and returns
frames, `-1` (EOF) or `-2` (I/O, corrupt data or unsupported rate). MP3
mono frames are duplicated into both channels in place. `audio_decoder_open()`
calls `audio_wav_valid()` and `audio_rate_supported()` from step 7.1/2.3.

Check: `pio run` compiles.

### 7.3 Player state machine

**Destination:** `src/player.h`, `src/player.c`
**Source:** `D:\362Project\apps\pipod\player.h` (1–9),
`D:\362Project\apps\pipod\player.c` (1–202)

1. `player.h`: copy whole (1–9): `PLAYER_INITIAL_VOLUME 60` and the four
   prototypes.
2. `player.c`: edit the two-line file comment (lines 1–2) to a single line
   `/* Core-0 player: queue/list/shuffle/repeat state machine. */` — it
   currently refers to another source module that is not part of this project.
3. Then bring over the includes/defines/state (lines 3–23), followed by:
   `player_set_library` (25–27), `lib_count` (28–30), `lib_id_at` (31–35),
   `rnd` (36–38), `shuffle_range` (39–44), `stop_playback` (45–51),
   `play_index` (52–57), `advance_relative` (58–64), `build_queue` (65–86),
   `seek_to` (87–95), `command` (96–128), `open_track` (131–156),
   `player_init` (157–163), `player_update` (164–193),
   `player_print_status` (194–202).

Notes: `command()` handles play-list, toggle-pause, next/prev, seek, volume,
shuffle, repeat and shuffle-all from `ui_poll_command()`. `open_track()` skips
one unsupported/corrupt track per slice so an all-bad queue terminates.
`player_update()` does one bounded decode quantum per call, then publishes
position through `ui_set_position()` every 100 ms. `lib_count()`/`lib_id_at()`
already tolerate a NULL library pointer.

Check: `pio run` compiles; there is no caller until step 7.6.

### 7.4 Final main.c: includes, globals and input adapters

**Destination:** `src/main.c`
**Source:** `D:\362Project\apps\pipod\main.c` (1–159)

Bring over, in this order:

1. The file comment (1–19), with lines 12–15 replaced by:
   ` * One firmware image: the ST7796S 480x320 panel. display.h resolves every`
   ` * display_* call to that driver at compile time; all board pins come from`
   ` * pipod_pins.h.` (the source describes a second panel that is not in this
   project).
2. Includes (21–46) and macros (48–55). Reduce lines 48–52 to the single
   `#define UI_TARGET_FPS   60u` — the `#else 30u` branch belongs to the panel
   that is not present. Keep `POLL_INTERVAL_US 5000`, `REPORT_INTERVAL_US
   5000000` and `FRAME_INTERVAL_US`.
3. `demo_perf_t`, `g_perf`, `g_perf_cs`, `s_ui_ready`, `g_media_lib`,
   `g_library`, `g_media_active`, the `PIPOD_TOUCH_DEBUG` default (57–88) and
   the empty-library callbacks `empty_count` (75–77), `empty_item` (78–81),
   `empty_art` (82–84) and `empty_library` (85).
4. `k_breadboard_buttons` (94–97), `s_clickwheel`, `clickwheel_ticks`
   (100–103), `clickwheel_button` (104–109), `init_mpr121` (111–133),
   `poll_mpr121` (135–159).

Notes: no `input_uart`, `input_wheel` (old module), `input_touchpads`, UART
key-help block or `perf_hook` exists in this version of `main.c`; nothing is
copied for them. `PIPOD_TOUCH_DEBUG` defaults to 0, so the debug printf block
(137–148) stays inert. The wheel is `input_clickwheel` + `input_wheel_math.h`
from phase 3 only.

Check: `pio run` compiles when the rest of `main.c` is still the phase test.

### 7.5 Final main.c: UI core, scan reports and library selection

**Destination / Source:** `src/main.c` /
`D:\362Project\apps\pipod\main.c` (161–420)

Bring over, in this order:

1. `collect_perf` (163–181), `ui_core_entry` (183–212),
   `print_perf_report` (216–238).
2. `art_type_name` (242–253), `art_result_name` (255–264), `scan_report`
   (267–289), `print_cached_tracks` (292–313), `report_library` (316–326).
3. The selection comment (328–336) and `init_media_library` (337–394).
4. `print_banner` (398–413) and `init_buttons` (417–420).

Notes: `init_media_library()` scans the microSD card first (metadata only),
then the flash pack at 0x100000, and falls back to `&empty_library` (lines
384–385). **`g_library` cannot be NULL in this version:** `media_library_ui()`
returns NULL only when the library is not ready, and both assignment sites
(355 and 378) are guarded by `media_library_ready()`. With no card and no
pack, `g_library = &empty_library`, its `count()` returns 0 and `get_item()`
returns false, so the UI shows empty lists and the player stops cleanly. If you
later add a selection branch that could leave it NULL, insert
`if (g_library == NULL) g_library = &empty_library;` before
`player_set_library()` in step 7.6; both `ui_core_entry()` (`.library` on line
185) and the player depend on a non-NULL pointer.

For accuracy, also replace the stale pin names in the `printf` on lines 364–365
with `PIPOD_PIN_SD_MISO`, `PIPOD_PIN_SD_CS`, `PIPOD_PIN_SD_SCK`,
`PIPOD_PIN_SD_MOSI` (the source still says GP28/29/30/31; the board uses
GP8/9/10/11).

Check: `pio run` compiles.

### 7.6 Final main.c: boot sequence and main loop

**Destination / Source:** `src/main.c` /
`D:\362Project\apps\pipod\main.c` (424–537)

Bring over `main()` in one step, in this internal order:

1. Boot and banner (424–428): `stdio_init_all()`, 100 ms settle,
   `print_banner()`.
2. Display config/init/self-test (430–461): copy the runtime pin overrides.
   Delete lines 439–444 entirely — both `#if !PIPOD_DISPLAY_ST7796` branches
   (MISO and backlight) refer to a panel that is not built.
3. `critical_section_init(&g_perf_cs)` (463), `init_buttons()` (465),
   `init_mpr121()` (466), `init_media_library()` (471), clock report (474–477),
   `player_set_library(g_library, g_media_active ? &g_media_lib : NULL)` (478).
   Library selection must happen before core 1 starts because cache writes
   stall XIP.
4. Audio bring-up (480–487): **`i2s_out_init()` first** to supply BCLK, then
   `tlv_init()`, then `audio_output_init()`.
5. `multicore_launch_core1(ui_core_entry)` (489), wait for `s_ui_ready`
   (491–500) — edit the comment on lines 491–492 to the single line
   `    /* Wait for ui_init() so the UI is listening when the first values
   arrive. */` (the source attributes the publish to a module that is not
   part of this project),
   then `player_init()` and the library summary (501–508).
6. Main loop (510–536): `player_update()` every pass, periodic perf/player
   reports on `REPORT_INTERVAL_US`, 200 Hz input poll
   (`input_buttons_poll()` + `poll_mpr121()`), and `sleep_us(200)`.

Notes: no `sim_library`, `sim_player`, `audio_load_sim`, `input_uart`,
`input_wheel` (old module), `input_touchpads`, `perf_hook` or UART key-help
code is present after steps 7.4–7.6; do not copy
`apps/pipod/{sim_library,sim_player,audio_load_sim}.*` or the legacy input
sources. The comments on lines 228–229, 321 and 481 mention only the UART
report, not a keyboard feature. The `uart0: GP0 TX / GP1 RX` line in
`print_banner()` is a board description, not an input module, and stays.

Check: this is the final firmware; see step 7.7.

### 7.7 Final build and phase test

With all of phases 1–7 filled, `pio run` produced:

- **SUCCESS** — Flash 968,328 bytes of 16,773,120 (5.8%), RAM 223,236 bytes
  (42.6%), UF2 available at `.pio/build/proton/firmware.uf2`.
- The firmware must stay below **1,048,576 bytes (0x100000)**, where the test
  song pack is placed. 968,328 leaves **80,248 bytes** of headroom, so it fits.
  `PICO_FLASH_SIZE_BYTES=16777216` in `platformio.ini` is the total flash,
  not the firmware limit; do not move the firmware past 0x100000.

Flash the firmware first, then `test_songs.uf2` (pack at 0x100000), or insert a
FAT card. Expect the boot banner, a `[sd]`/`[media]` line naming the chosen
source (SD card, flash media pack, or `EMPTY library`), `[display] ... init
PASS`, `[audio] I2S ready; TLV320DAC3100 ready`, `[input] MPR121 found at
0x5B`, a `[scan]` line per track, and `[ui] core 1 ready`. Pressing play on a
track prints `[player] playing ...`; the UI runs at 60 fps and the periodic
`[perf]` line reports it. With no card and no pack the boot still completes,
the library summary shows all-zero counts, and playback simply has nothing to
play.

### New files the user must create in D:\362FinalProject

These destination files do not exist there yet (all other phase files already
have placeholders):

- `lib/audio/tlv320dac3100.h`
- `lib/audio/tlv320dac3100.c`
- `lib/audio/i2s_out.pio`
- `lib/audio/i2s_out.pio.h`
- `lib/audio/i2s_out.h`
- `lib/audio/i2s_out.c`
- `lib/audio/audio_output.h`
- `lib/audio/audio_output.c`
- `lib/audio/wav.h`
- `lib/audio/wav.c`
- `lib/audio/decoder.h`
- `lib/audio/decoder.c`
- `lib/minimp3/minimp3.h`
- `src/player.h`
- `src/player.c`

### platformio.ini

**No change is required for phases 2 or 7.** Do not edit `platformio.ini` for
audio, pioasm, minimp3 or the flash split. The lines that make the build work
are already present; kept verbatim:

```ini
platform = https://github.com/norandomtechie/platform-raspberrypi#feature/proton-picosdk-support
board = proton
framework = picosdk
lib_ldf_mode = chain+
build_flags =
    -O2
    -I include
    -D PIPOD_DISPLAY_ST7796=1
    -D PIPOD_PINS_HEADER=\"pipod_breadboard_pins.h\"
    -D PIPOD_DEMO_ART=0
    -D PICO_FLASH_SIZE_BYTES=16777216
```

`lib_ldf_mode = chain+` discovers `lib/audio` and `lib/minimp3` from the
`#include`s, so no `-I lib/audio` or `-I lib/minimp3` line is needed. The
generated `i2s_out.pio.h` removes any need for a pioasm build step, and the
968,328-byte image needs no linker-script or flash-offset change.
