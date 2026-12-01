/*
 * Host stub of the ST7796S driver (lib/display/st7796.c).
 *
 * Implements the API declared in lib/display/st7796.h on top of a
 * SIM_FB_WIDTH x SIM_FB_HEIGHT RGB565 framebuffer instead of SPI/DMA:
 *
 *  - blit_async() copies the pixels synchronously into the framebuffer (the
 *    simulator has no DMA overlap) and counts pixels/bytes/transfers.
 *  - fill_rect() fills directly and counts the pixels it pushed.
 *  - set_window() records the address window; the panel state is otherwise
 *    inert.
 *  - set_backlight()/set_spi_clock() record the values (the real ST7796 has BL
 *    tied high, but the simulator keeps the value for the summary).
 *
 * The ST7796 module has no MISO, so self_test() reports unsupported, matching
 * the real driver.
 *
 * Like ili9341_sim.c this file also owns the sim_display_* accessors; exactly
 * one of the two stubs is linked into a simulator build.
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "sim_display.h"
#include "st7796.h"

static struct {
    bool initialised;
    st7796_rotation_t rotation;
    uint32_t spi_hz;
    uint8_t backlight;
    bool fast_pins;
    bool sleep;
    bool invert;
    uint16_t win_x;
    uint16_t win_y;
    uint16_t win_w;
    uint16_t win_h;
    st7796_stats_t stats;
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

void st7796_default_config(st7796_config_t *cfg) {
    if (cfg == NULL) {
        return;
    }
    cfg->spi = ST7796_SPI;
    cfg->pin_cs = ST7796_PIN_CS;
    cfg->pin_sck = ST7796_PIN_SCK;
    cfg->pin_mosi = ST7796_PIN_MOSI;
    cfg->pin_dc = ST7796_PIN_DC;
    cfg->pin_rst = ST7796_PIN_RST;
    cfg->spi_hz = ST7796_SPI_HZ;
    cfg->fast_pins = (ST7796_FAST_PINS != 0);
}

bool st7796_init(const st7796_config_t *cfg) {
    if (cfg == NULL) {
        return false;
    }
    s_panel.initialised = true;
    s_panel.rotation = ST7796_LANDSCAPE;
    s_panel.spi_hz = (cfg->spi_hz != 0u) ? cfg->spi_hz : ST7796_SPI_HZ;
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

uint32_t st7796_set_spi_clock(uint32_t hz) {
    if (hz != 0u) {
        s_panel.spi_hz = hz;
    }
    return s_panel.spi_hz;
}

uint32_t st7796_get_spi_clock(void) {
    return s_panel.spi_hz;
}

void st7796_set_rotation(st7796_rotation_t r) {
    s_panel.rotation = r;
}

void st7796_set_pin_drive(bool fast) {
    /* The host has no pads to configure; keep the flag for symmetry. */
    s_panel.fast_pins = fast;
}

uint16_t st7796_width(void) {
    return (s_panel.rotation == ST7796_PORTRAIT || s_panel.rotation == ST7796_PORTRAIT_FLIPPED)
               ? (uint16_t)ST7796_HEIGHT
               : (uint16_t)ST7796_WIDTH;
}

uint16_t st7796_height(void) {
    return (s_panel.rotation == ST7796_PORTRAIT || s_panel.rotation == ST7796_PORTRAIT_FLIPPED)
               ? (uint16_t)ST7796_WIDTH
               : (uint16_t)ST7796_HEIGHT;
}

void st7796_set_window(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    s_panel.win_x = x;
    s_panel.win_y = y;
    s_panel.win_w = w;
    s_panel.win_h = h;
}

void st7796_blit_async(uint16_t x, uint16_t y, uint16_t w, uint16_t h, const uint16_t *px) {
    if (px == NULL || w == 0u || h == 0u) {
        return;
    }
    s_panel.win_x = x;
    s_panel.win_y = y;
    s_panel.win_w = w;
    s_panel.win_h = h;
    copy_pixels(x, y, w, h, px, true);
}

bool st7796_blit_flash_async(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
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

void st7796_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color) {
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

void st7796_wait_idle(void) {
}

bool st7796_is_busy(void) {
    return false;
}

st7796_selftest_result_t st7796_self_test(void) {
    return ST7796_SELFTEST_UNSUPPORTED;
}

void st7796_set_backlight(uint8_t percent) {
    if (percent > 100u) {
        percent = 100u;
    }
    s_panel.backlight = percent;
}

void st7796_sleep(bool sleep) {
    s_panel.sleep = sleep;
}

void st7796_invert(bool on) {
    s_panel.invert = on;
}

void st7796_get_stats(st7796_stats_t *out) {
    if (out == NULL) {
        return;
    }
    *out = s_panel.stats;
}

void st7796_reset_stats(void) {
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
