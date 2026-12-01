# PiPod display/UI subsystem: design spec

This is the reference spec for the display driver and UI work. Every module must follow it.

## Hardware and platform facts
- Board: Purdue Proton (RP2350B, QFN-80, 48 GPIOs, 520 KB SRAM, **no PSRAM**, 16 MB QSPI flash, 12 MHz crystal, clk_sys 150 MHz).
- Reserved on the board: GP0/GP1 = UART0 TX/RX to the on-board debug probe; GP21/GP26 = on-board buttons (10 k pull-down, active high); GP22..25 = LEDs (R, Y, G, B).
- RP2350-E9 erratum: GPIO inputs need an external pull-down (or must be actively driven). Do not rely on internal pull-downs.
- Display: 2.2" ILI9341, 240x320 native, used in **landscape 320x240**, 4-wire SPI, RGB565.
- SDK: Pico SDK 2.3.1, C11, `PICO_PLATFORM=rp2350-arm-s`, custom board header `boards/proton.h`.

## Display pin map (single source of truth: `lib/display/ili9341_config.h`)
| Signal | GPIO | Function |
|---|---|---|
| SDO / MISO | GP32 | SPI0 RX (readback only) |
| CS | GP33 | SIO, software-driven |
| SCK | GP34 | SPI0 SCK |
| SDI / MOSI | GP35 | SPI0 TX |
| DC (RS) | GP36 | SIO |
| RESET | GP37 | SIO |
| LED (backlight) | GP38 | PWM11 A |

Suggested for teammates (not used by this subsystem): SD on SPI1 GP28..31, I2S on PIO GP10..12, MPR121 on I2C1 GP6 (SDA) / GP7 (SCL) / GP5 (IRQ).
Breadboard demo buttons (active high, external pull-down): GP2 wheel-CW, GP3 wheel-CCW, GP4 play/pause, GP8 prev, GP9 next, GP21 select (on-board), GP26 menu (on-board).

## SPI clock
- Default **75 MHz** (150 MHz / 2, `ILI9341_SPI_HZ`) with fast (12 mA, fast-slew) pad drive (`ILI9341_FAST_PINS`, `cfg->fast_pins`). It is adjustable at **runtime** (`ili9341_set_spi_clock()` + the Settings row) and at compile time. Reads (ID) run at 6 MHz or less.
- The PL022 rate is `clk_peri / (CPSDVSR * (1 + SCR))` with an **even prescaler (CPSDVSR 2..254) and integer SCR 0..255**; `ili9341_set_spi_clock()` returns the **achieved** rate, not the request. At `clk_peri` = 150 MHz the usable steps are **15, 18.75, 25, 37.5 and 75 MHz**. 31.25/50/62.5 MHz are **not** achievable: they round down to 25/37.5/37.5 MHz.
- The ILI9341 datasheet rates the write clock at **10 MHz**. 37.5 MHz is a common, usually reliable overclock; 75 MHz is the board default and needs the fast pads, but can still corrupt the image on long/breadboard wiring (see `docs/performance.md` §1.3).
- A full frame is 320*240*16 bits = 1.23 Mbit, which takes about 16.4 ms at 75 MHz. 30 FPS therefore comes from partial (dirty-rect) updates.

## Resource budget (the UI runs on core 1; audio and decode run on core 0)
- UI static RAM of 64 KB or less in total. **No full framebuffer.** Rendering uses two strip buffers of 320 x `GFX_STRIP_H` (16) RGB565 = 2 x 10 KB.
- DMA: three channels, all claimed with `dma_claim_unused_channel()` (strip blits, XIP stream -> RAM ring, RAM ring -> SPI). Never hard-code channel numbers. No DMA IRQ handler, because the UI polls for completion just before the next transfer; this keeps the IRQ load off the audio path.
- Flash -> panel path: precomputed UI assets and album art are `const` in flash and travel through the RP2350 XIP stream unit (XIP_AUX FIFO, `DREQ_XIP_STREAM`) into a 2 x 1 KB RAM ring that a second DMA channel clocks out through the SPI. The single stream unit is arbitrated by `lib/flashstream` (audio has priority; the display yields between 8 KB chunks). The CPU never touches those pixels.
- No dynamic allocation (`malloc`) after init. Fonts and images are `const` in flash.
- CPU: render while the previous strip's DMA runs (double buffering). Sleep (`sleep_until`) between frames, at 30 FPS frame pacing.

## Layering (lower layers never include upper ones)
1. `lib/display` (ili9341): SPI + DMA + panel commands. Knows nothing about UI.
2. `lib/gfx`: RGB565 canvas over a strip buffer, clipped primitives, 4bpp anti-aliased text, images, dirty-rect manager + strip renderer that pushes to ili9341.
3. `lib/ui`: screens (menu, now playing), animations, input event queue, public API for other teammates.
4. `lib/input`: adapters that turn hardware into abstract UI events (breadboard buttons, UART keys, MPR121 angle hook).
5. `apps/*`: `display_test` (driver validation + benchmark) and `pipod` (simulated music data).

## Font format (`lib/gfx/gfx_font.h`, used by the generated files in `lib/gfx/fonts/`)
```c
typedef struct {
    uint32_t bitmap_offset; // byte offset into font->bitmap
    uint8_t  width, height; // glyph bitmap size in px
    uint8_t  x_advance;     // pen advance in px
    int8_t   x_offset;      // from pen x to bitmap left
    int8_t   y_offset;      // from baseline to bitmap top (negative = above)
} gfx_glyph_t;
typedef struct {
    const uint8_t     *bitmap;  // 4bpp alpha, 2 px/byte, HIGH nibble first, each row padded to whole byte
    const gfx_glyph_t *glyphs;  // glyphs[c - first]
    uint16_t first, last;       // inclusive codepoint range (0x20..0x7E)
    uint8_t  line_height;       // recommended baseline-to-baseline
    uint8_t  ascent;            // baseline distance from top of line
} gfx_font_t;
```
Generated fonts (Inter, SIL OFL 1.1): `font_inter_12` (regular 400), `font_inter_14` (regular 400), `font_inter_16sb` (semibold 600), `font_inter_20b` (bold 700), `font_inter_28b` (bold 700). Each is declared in `lib/gfx/fonts/fonts.h` as `extern const gfx_font_t font_inter_XX;`.
Font flash: the generated set costs **38,343 B (~38 KB)** in total, but `pipod` links only the four faces it uses — **23,420 B (~23 KB)** — because the 28 px face (`font_inter_28b`) is unreferenced and dropped by `--gc-sections` (`docs/performance.md` §7.4).

## Image format (`lib/gfx/gfx_image.h`)
```c
typedef struct { uint16_t width, height; const uint16_t *pixels; } gfx_image_t; // RGB565, row-major, native uint16
```
Demo album art: 120x120 RGB565, generated procedurally (abstract art, no copyrighted images) into `lib/ui_demo_assets/art_*.c`.

## SPI byte order
Pixels are sent with the SPI data size set to 16 bits, so native `uint16_t` RGB565 goes out MSB first, which matches the ILI9341. Commands and parameters use an 8-bit data size. Before changing the data size or the DC/CS pins, wait until the SPI is no longer busy.
