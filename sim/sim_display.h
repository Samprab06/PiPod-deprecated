/*
 * Simulator-side access to the fake panel.
 *
 * The driver stub in sim/stub/ owns a framebuffer of the selected panel size.
 * These accessors are NOT part of the real driver API: they exist so the
 * scenario runner can grab frames for PNG output and inspect the values that
 * were programmed into the panel.
 */

#ifndef SIM_DISPLAY_H
#define SIM_DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Same compile-time panel selection as lib/gfx/gfx_config.h and display.h. */
#ifndef PIPOD_DISPLAY_ST7796
#define PIPOD_DISPLAY_ST7796 0
#endif

#if PIPOD_DISPLAY_ST7796
#define SIM_FB_WIDTH 480
#define SIM_FB_HEIGHT 320
#else
#define SIM_FB_WIDTH 320
#define SIM_FB_HEIGHT 240
#endif

/** Framebuffer as written by the last blits (RGB565, row-major, SIM_FB_*). */
const uint16_t *sim_display_framebuffer(void);

/** Fill the whole framebuffer with one RGB565 colour. */
void sim_display_clear(uint16_t color);

/** Total pixels copied into the framebuffer since boot (blits + fills). */
uint64_t sim_display_pixels_copied(void);

/** Backlight percentage last programmed via ili9341_set_backlight(). */
uint8_t sim_display_backlight(void);

/** SPI clock last programmed via ili9341_init()/ili9341_set_spi_clock(). */
uint32_t sim_display_spi_clock(void);

/** Reset the pixel/transfer statistics only (framebuffer contents are kept). */
void sim_display_reset_stats(void);

/** True when ili9341_init() has been called. */
bool sim_display_initialized(void);

#ifdef __cplusplus
}
#endif

#endif /* SIM_DISPLAY_H */
