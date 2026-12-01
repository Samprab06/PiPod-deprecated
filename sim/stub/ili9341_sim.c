/*
 * Host stub of the ILI9341 driver (lib/display/ili9341.c).
 *
 * Implements the full API declared in lib/display/ili9341.h on top of a
 * 320 x 240 RGB565 framebuffer instead of SPI/DMA hardware:
 *
 *  - blit_async() copies the pixels synchronously into the framebuffer (the
 *    simulator has no DMA overlap) and counts pixels/bytes/transfers.
 *  - fill_rect() fills directly and counts the pixels it pushed.
 *  - set_window() records the address window; the panel state is otherwise
 *    inert.
 *  - set_backlight()/set_spi_clock() record the values so screenshots and the
 *    About/Settings screens can show them.
 *
 * gfx_render.c relies on blit_async() waiting for the previous transfer; a
 * synchronous copy satisfies that implicitly.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ili9341.h"
#include "sim_display.h"

static struct {
    bool initialised;
    ili9341_rotation_t rotation;
    uint32_t spi_hz;
    uint8_t backlight;
    bool fast_pins;
    bool sleep;
    bool invert;
    uint16_t win_x;
    uint16_t win_y;
    uint16_t win_w;
    uint16_t win_h;
    ili9341_stats_t stats;
} s_panel;

static uint16_t s_fb[SIM_FB_WIDTH * SIM_FB_HEIGHT];
static uint64_t s_pixels;

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static void copy_pixels(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px,
                        bool count_transfer) {
    if (count_transfer) {
        s_panel.stats.transfers++;
        s_panel.stats.bytes_sent += (uint64_t)w * (uint64_t)h * 2u;
    }

    for (uint16_t row = 0; row < h; row++) {
        const int dy = (int)y + (int)row;
        if (dy < 0 || dy >= SIM_FB_HEIGHT) {
            continue;
        }
        int sx = 0;
        int dx = (int)x;
        int n = (int)w;
        if (dx < 0) {
            sx = -dx;
            n += dx;
            dx = 0;
        }
        if (dx + n > SIM_FB_WIDTH) {
            n = SIM_FB_WIDTH - dx;
        }
        if (n <= 0) {
            continue;
        }
        memcpy(&s_fb[(size_t)dy * SIM_FB_WIDTH + (size_t)dx],
               &px[(size_t)row * (size_t)w + (size_t)sx], (size_t)n * sizeof(uint16_t));
        s_pixels += (uint64_t)n;
    }
}

/* ------------------------------------------------------------------------- */
/* Driver API                                                                */
/* ------------------------------------------------------------------------- */

void ili9341_default_config(ili9341_config_t *cfg) {
    if (cfg == NULL) {
        return;
    }
    cfg->spi = ILI9341_SPI;
    cfg->pin_miso = ILI9341_PIN_MISO;
    cfg->pin_cs = ILI9341_PIN_CS;
    cfg->pin_sck = ILI9341_PIN_SCK;
    cfg->pin_mosi = ILI9341_PIN_MOSI;
    cfg->pin_dc = ILI9341_PIN_DC;
    cfg->pin_rst = ILI9341_PIN_RST;
    cfg->pin_bl = ILI9341_PIN_BL;
    cfg->spi_hz = ILI9341_SPI_HZ;
    cfg->fast_pins = (ILI9341_FAST_PINS != 0);
}

bool ili9341_init(const ili9341_config_t *cfg) {
    if (cfg == NULL) {
        return false;
    }
    s_panel.initialised = true;
    s_panel.rotation = ILI9341_LANDSCAPE;
    s_panel.spi_hz = (cfg->spi_hz != 0u) ? cfg->spi_hz : ILI9341_SPI_HZ;
    s_panel.backlight = 100u;
    s_panel.fast_pins = cfg->fast_pins;
    s_panel.sleep = false;
    s_panel.invert = false;
    s_panel.win_x = 0u;
    s_panel.win_y = 0u;
    s_panel.win_w = SIM_FB_WIDTH;
    s_panel.win_h = SIM_FB_HEIGHT;
    memset(&s_panel.stats, 0, sizeof s_panel.stats);
    return true;
}

uint32_t ili9341_set_spi_clock(uint32_t hz) {
    if (hz != 0u) {
        s_panel.spi_hz = hz;
    }
    return s_panel.spi_hz;
}

uint32_t ili9341_get_spi_clock(void) {
    return s_panel.spi_hz;
}

void ili9341_set_rotation(ili9341_rotation_t r) {
    s_panel.rotation = r;
}

void ili9341_set_pin_drive(bool fast) {
    /* The host has no pads to configure; keep the flag for symmetry. */
    s_panel.fast_pins = fast;
}

uint16_t ili9341_width(void) {
    return (s_panel.rotation == ILI9341_PORTRAIT || s_panel.rotation == ILI9341_PORTRAIT_FLIPPED)
               ? 240u
               : 320u;
}

uint16_t ili9341_height(void) {
    return (s_panel.rotation == ILI9341_PORTRAIT || s_panel.rotation == ILI9341_PORTRAIT_FLIPPED)
               ? 320u
               : 240u;
}

void ili9341_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    s_panel.win_x = x;
    s_panel.win_y = y;
    s_panel.win_w = w;
    s_panel.win_h = h;
}

void ili9341_blit_async(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px) {
    if (px == NULL || w == 0u || h == 0u) {
        return;
    }
    s_panel.win_x = x;
    s_panel.win_y = y;
    s_panel.win_w = w;
    s_panel.win_h = h;
    copy_pixels(x, y, w, h, px, true);
}

bool ili9341_blit_flash_async(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                              const uint16_t *px) {
    /* No XIP stream unit on the host: copy synchronously and account the bytes
     * as flash traffic, exactly like the device path. */
    if (px == NULL || w == 0u || h == 0u) {
        return false;
    }
    s_panel.win_x = x;
    s_panel.win_y = y;
    s_panel.win_w = w;
    s_panel.win_h = h;
    s_panel.stats.flash_blits++;
    s_panel.stats.flash_bytes += (uint64_t)w * (uint64_t)h * 2u;
    copy_pixels(x, y, w, h, px, true);
    return true;
}

void ili9341_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
    if (w == 0u || h == 0u) {
        return;
    }
    s_panel.stats.transfers++;
    s_panel.stats.bytes_sent += (uint64_t)w * (uint64_t)h * 2u;

    for (uint16_t row = 0; row < h; row++) {
        const int dy = (int)y + (int)row;
        if (dy < 0 || dy >= SIM_FB_HEIGHT) {
            continue;
        }
        int dx = (int)x;
        int n = (int)w;
        if (dx < 0) {
            n += dx;
            dx = 0;
        }
        if (dx + n > SIM_FB_WIDTH) {
            n = SIM_FB_WIDTH - dx;
        }
        if (n <= 0) {
            continue;
        }
        uint16_t *dst = &s_fb[(size_t)dy * SIM_FB_WIDTH + (size_t)dx];
        for (int i = 0; i < n; i++) {
            dst[i] = color;
        }
        s_pixels += (uint64_t)n;
    }
}

void ili9341_wait_idle(void) {
}

bool ili9341_is_busy(void) {
    return false;
}

uint32_t ili9341_read_id(void) {
    return s_panel.initialised ? 0x009341u : 0u;
}

uint8_t ili9341_read_reg8(uint8_t cmd) {
    (void)cmd;
    if (!s_panel.initialised) {
        return 0u;
    }
    return 0u;
}

bool ili9341_self_test(ili9341_selftest_t *out) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof *out);
    out->rddid = 0x009341u;
    out->power_mode = 0x14u; /* sleep-out + display on */
    out->madctl = 0x28u;     /* landscape RGB/BGR MADCTL */
    out->pixfmt = 0x55u;     /* 16 bpp DBI */
    out->miso_alive = true;
    out->madctl_ok = true;
    out->pixfmt_ok = true;
    out->display_on = true;
    out->dummy_bit = false;
    return true;
}

void ili9341_set_backlight(uint8_t percent) {
    if (percent > 100u) {
        percent = 100u;
    }
    s_panel.backlight = percent;
}

void ili9341_sleep(bool sleep) {
    s_panel.sleep = sleep;
}

void ili9341_invert(bool on) {
    s_panel.invert = on;
}

void ili9341_set_vertical_scroll(uint16_t top_fixed, uint16_t scroll_area, uint16_t bottom_fixed) {
    (void)top_fixed;
    (void)scroll_area;
    (void)bottom_fixed;
}

void ili9341_scroll_to(uint16_t line) {
    (void)line;
}

void ili9341_get_stats(ili9341_stats_t *out) {
    if (out == NULL) {
        return;
    }
    *out = s_panel.stats;
}

void ili9341_reset_stats(void) {
    memset(&s_panel.stats, 0, sizeof s_panel.stats);
}

/* ------------------------------------------------------------------------- */
/* Simulator accessors                                                       */
/* ------------------------------------------------------------------------- */

const uint16_t *sim_display_framebuffer(void) {
    return s_fb;
}

void sim_display_clear(uint16_t color) {
    for (size_t i = 0; i < (size_t)SIM_FB_WIDTH * SIM_FB_HEIGHT; i++) {
        s_fb[i] = color;
    }
}

uint64_t sim_display_pixels_copied(void) {
    return s_pixels;
}

uint8_t sim_display_backlight(void) {
    return s_panel.backlight;
}

uint32_t sim_display_spi_clock(void) {
    return s_panel.spi_hz;
}

void sim_display_reset_stats(void) {
    s_pixels = 0u;
    memset(&s_panel.stats, 0, sizeof s_panel.stats);
}

bool sim_display_initialized(void) {
    return s_panel.initialised;
}
