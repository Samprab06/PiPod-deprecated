/**
 * @file ui_sim.c
 * @brief Host-side UI simulator: renders lib/ui into PNG screenshots.
 *
 * The simulator links the REAL lib/ui + lib/gfx + fonts + demo assets plus
 * apps/pipod/sim_library.c, with the Pico SDK and the ILI9341 driver replaced
 * by sim/stub/. It drives the UI with a scripted scenario at a virtual 30 fps
 * (33 ms frames), grabs the fake panel framebuffer whenever a screenshot is
 * requested, and writes one PNG per screen plus a 2x contact sheet.
 *
 * Per-frame renderer statistics (pixels pushed, dirty rects, strip bands) are
 * written to sim/out/frame_stats.csv and summarised per scenario step as
 * "pixels -> SPI time -> achievable fps" for docs/performance work.
 *
 * The PNG writer is self-contained: stored-deflate blocks (no compression) with
 * crc32/adler32, so the host tool has no third-party dependencies.
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

#include "flash_layout.h"
#include "gfx_render.h"
#include "display.h"
#include "media_flash_host.h"
#include "media_library.h"
#include "pico/time.h" /* virtual clock control for the simulator */
#include "sim_display.h"
#include "sim_library.h"
#include "sim_player.h"
#include "ui.h"
#include "ui_assets_sel.h"

/*
 * The Settings screen traps the wheel on the Backlight row (ui_settings_wheel()
 * consumes every tick while row 0 is selected), so About cannot be reached with
 * scripted input. The internal entry point is used only to open About; it is
 * flagged in sim/README.md as a UI bug, not a simulator feature.
 */
#include "ui_internal.h"

#define FRAME_US 33000u          /**< Virtual frame period: 30 fps. */
/* Panel SPI clock; refreshed from the selected driver after display_init(). */
static double s_spi_hz = 75000000.0;
#define SHOT_COUNT 15            /**< Max screenshots in one run. */
#define MAX_STEPS 20             /**< Distinct scenario steps. */

/* ------------------------------------------------------------------------- */
/* Small I/O helpers                                                         */
/* ------------------------------------------------------------------------- */

static bool write_bytes(FILE *f, const void *p, size_t n) {
    if (n == 0u) {
        return true;
    }
    return fwrite(p, 1u, n, f) == n;
}

static void sim_mkdir(const char *path) {
#ifdef _WIN32
    (void)_mkdir(path);
#else
    (void)mkdir(path, 0755);
#endif
}

/* ------------------------------------------------------------------------- */
/* PNG writer: stored deflate blocks + crc32/adler32                         */
/* ------------------------------------------------------------------------- */

static uint32_t s_crc_table[256];
static bool s_crc_ready;

static void crc32_init(void) {
    for (uint32_t n = 0; n < 256u; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++) {
            c = ((c & 1u) != 0u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        }
        s_crc_table[n] = c;
    }
    s_crc_ready = true;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, size_t len) {
    for (size_t i = 0; i < len; i++) {
        crc = s_crc_table[(crc ^ buf[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
}

static void put_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static bool png_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t hdr[8];
    put_be32(hdr, len);
    memcpy(hdr + 4, type, 4u);
    if (!write_bytes(f, hdr, sizeof hdr) || !write_bytes(f, data, len)) {
        return false;
    }
    uint32_t crc = crc32_update(0xFFFFFFFFu, (const uint8_t *)type, 4u);
    crc = crc32_update(crc, data, len) ^ 0xFFFFFFFFu;
    uint8_t tail[4];
    put_be32(tail, crc);
    return write_bytes(f, tail, sizeof tail);
}

/** zlib stream using stored (uncompressed) deflate blocks. */
static uint8_t *zlib_store(const uint8_t *raw, size_t len, size_t *out_len) {
    const size_t blocks = (len / 65535u) + 1u;
    const size_t cap = 2u + blocks * 5u + len + 4u;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (out == NULL) {
        return NULL;
    }
    size_t o = 0u;
    out[o++] = 0x78u; /* CMF: deflate, 32K window */
    out[o++] = 0x01u; /* FLG: no dictionary, fastest */

    size_t pos = 0u;
    do {
        size_t n = len - pos;
        if (n > 65535u) {
            n = 65535u;
        }
        const bool final = (pos + n) == len;
        out[o++] = final ? 0x01u : 0x00u; /* BFINAL in bit 0, BTYPE = 00 */
        out[o++] = (uint8_t)(n & 0xFFu);
        out[o++] = (uint8_t)(n >> 8);
        const uint16_t nlen = (uint16_t)~(uint16_t)n;
        out[o++] = (uint8_t)(nlen & 0xFFu);
        out[o++] = (uint8_t)(nlen >> 8);
        memcpy(out + o, raw + pos, n);
        o += n;
        pos += n;
    } while (pos < len);

    uint32_t a = 1u;
    uint32_t b = 0u;
    for (size_t i = 0; i < len; i++) {
        a = (a + raw[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    put_be32(out + o, (b << 16) | a);
    o += 4u;

    *out_len = o;
    return out;
}

static void rgb565_to_rgb888(uint8_t *dst, uint16_t px) {
    const uint32_t r = (px >> 11) & 0x1Fu;
    const uint32_t g = (px >> 5) & 0x3Fu;
    const uint32_t b = px & 0x1Fu;
    dst[0] = (uint8_t)((r << 3) | (r >> 2));
    dst[1] = (uint8_t)((g << 2) | (g >> 4));
    dst[2] = (uint8_t)((b << 3) | (b >> 2));
}

/**
 * @brief Write an RGB565 buffer as a truecolour PNG.
 *
 * @param scale Integer nearest-neighbour upscale factor (1 = native).
 */
static bool write_png(const char *path, const uint16_t *px, int w, int h, int scale) {
    if (path == NULL || px == NULL || w <= 0 || h <= 0 || scale <= 0) {
        return false;
    }
    if (!s_crc_ready) {
        crc32_init();
    }

    const int out_w = w * scale;
    const int out_h = h * scale;
    const size_t stride = (size_t)out_w * 3u + 1u;
    uint8_t *raw = (uint8_t *)malloc(stride * (size_t)out_h);
    if (raw == NULL) {
        return false;
    }
    for (int y = 0; y < out_h; y++) {
        uint8_t *row = raw + (size_t)y * stride;
        row[0] = 0u; /* filter: none */
        const uint16_t *src = px + (size_t)(y / scale) * (size_t)w;
        for (int x = 0; x < out_w; x++) {
            rgb565_to_rgb888(row + 1u + (size_t)x * 3u, src[x / scale]);
        }
    }

    size_t zlen = 0u;
    uint8_t *z = zlib_store(raw, stride * (size_t)out_h, &zlen);
    free(raw);
    if (z == NULL) {
        return false;
    }

    bool ok = true;
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        free(z);
        return false;
    }
    static const uint8_t sig[8] = {137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
    ok = ok && write_bytes(f, sig, sizeof sig);

    uint8_t ihdr[13];
    put_be32(ihdr, (uint32_t)out_w);
    put_be32(ihdr + 4, (uint32_t)out_h);
    ihdr[8] = 8u;  /* bit depth */
    ihdr[9] = 2u;  /* colour type: truecolour RGB */
    ihdr[10] = 0u; /* compression: deflate */
    ihdr[11] = 0u; /* filter: adaptive */
    ihdr[12] = 0u; /* interlace: none */
    ok = ok && png_chunk(f, "IHDR", ihdr, sizeof ihdr);
    ok = ok && png_chunk(f, "IDAT", z, (uint32_t)zlen);
    ok = ok && png_chunk(f, "IEND", NULL, 0u);
    free(z);
    if (fclose(f) != 0) {
        ok = false;
    }
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Frame statistics                                                          */
/* ------------------------------------------------------------------------- */

typedef struct {
    char name[40];
    uint32_t frames;
    uint32_t drawn;
    uint64_t pixels;
    uint64_t direct;
    uint64_t strip;
    uint32_t max_pixels;
} step_stat_t;

static step_stat_t s_steps[MAX_STEPS];
static int s_step_count;
static const char *s_step = "01_main_menu";

static step_stat_t *step_get(const char *name) {
    for (int i = 0; i < s_step_count; i++) {
        if (strcmp(s_steps[i].name, name) == 0) {
            return &s_steps[i];
        }
    }
    if (s_step_count >= MAX_STEPS) {
        return &s_steps[MAX_STEPS - 1];
    }
    step_stat_t *s = &s_steps[s_step_count++];
    memset(s, 0, sizeof *s);
    (void)snprintf(s->name, sizeof s->name, "%s", name);
    return s;
}

static void step_begin(const char *name) {
    s_step = name;
    (void)step_get(name);
}

static void step_add(uint32_t pixels, uint32_t drawn, uint32_t direct, uint32_t strip) {
    step_stat_t *s = step_get(s_step);
    s->frames++;
    s->drawn += drawn;
    s->pixels += (uint64_t)pixels;
    s->direct += (uint64_t)direct;
    s->strip += (uint64_t)strip;
    if (pixels > s->max_pixels) {
        s->max_pixels = pixels;
    }
}

/** On-target SPI time for @p pixels RGB565 at the panel clock, in milliseconds. */
static double est_spi_ms(double pixels) {
    return (pixels * 16.0 / s_spi_hz) * 1000.0;
}

/** Max achievable frame rate from the SPI time alone, capped at 30 fps. */
static double max_fps_from_pixels(double pixels) {
    const double ms = est_spi_ms(pixels);
    if (ms <= 0.0) {
        return 30.0;
    }
    const double fps = 1000.0 / ms;
    return (fps > 30.0) ? 30.0 : fps;
}

/* ------------------------------------------------------------------------- */
/* Screenshots                                                               */
/* ------------------------------------------------------------------------- */

typedef struct {
    char name[40];
    uint16_t pix[SIM_FB_WIDTH * SIM_FB_HEIGHT];
} shot_t;

static shot_t s_shots[SHOT_COUNT];
static int s_shot_count;
#if PIPOD_DISPLAY_ST7796
static const char *s_shot_dir = "docs/screenshots/480x320";
static const char *s_csv_path = "sim/out/frame_stats_480.csv";
#else
static const char *s_shot_dir = "docs/screenshots";
static const char *s_csv_path = "sim/out/frame_stats.csv";
#endif

/* --- media-pack mode ---------------------------------------------------- */

#define MEDIA_SIM_PACK "sim/out/test_media.pack"
#define MEDIA_SIM_FLASH "sim/out/media_flash.bin"

static bool             s_media_mode;
static bool             s_media_player;
static media_library_t  s_media_lib;
static uint32_t         s_media_scan_ms;


/* ------------------------------------------------------------------------- */
/* Direct-path pixel identity check                                          */
/* ------------------------------------------------------------------------- */


static int s_verify_failures;

/* Repaint the whole screen twice (direct layers off / on) and compare the
 * framebuffers. This is the proof that every precomputed asset matches what
 * the strip renderer draws for the same state. */
static void verify_pixel_identity(const char *name) {
    static uint16_t direct_fb[SIM_FB_WIDTH * SIM_FB_HEIGHT];
    static uint16_t strip_fb[SIM_FB_WIDTH * SIM_FB_HEIGHT];
    gfx_render_stats_t saved;

    display_wait_idle();
    memcpy(direct_fb, sim_display_framebuffer(), sizeof direct_fb);
    gfx_render_get_stats(&saved);

    /* Strip-only repaint. */
    gfx_direct_set_enabled(false);
    ui_invalidate_view_all();
    ui_render_now();
    display_wait_idle();
    memcpy(strip_fb, sim_display_framebuffer(), sizeof strip_fb);

    /* Direct repaint: restores the on-screen frame for the screenshot. */
    gfx_direct_set_enabled(true);
    ui_invalidate_view_all();
    ui_render_now();
    display_wait_idle();

    /* The two diagnostic passes are not scenario frames. */
    gfx_render_set_stats(&saved);

    size_t diff = 0u;
    size_t restore_diff = 0u;
    int fx = -1;
    int fy = -1;
    int fxe = -1;
    int fye = -1;
    const uint16_t *restored = sim_display_framebuffer();
    for (int y = 0; y < SIM_FB_HEIGHT; y++) {
        for (int x = 0; x < SIM_FB_WIDTH; x++) {
            const size_t i = (size_t)y * SIM_FB_WIDTH + (size_t)x;
            if (direct_fb[i] != strip_fb[i]) {
                if (diff == 0u) {
                    fx = x;
                    fy = y;
                }
                fxe = x;
                fye = y;
                diff++;
            }
            if (direct_fb[i] != restored[i]) {
                restore_diff++;
            }
        }
    }

    if (diff == 0u && restore_diff == 0u) {
        printf("[verify] %-20s direct == strip (pixel-identical)\n", name);
    } else {
        s_verify_failures++;
        printf("[verify] %-20s MISMATCH: %lu px differ", name, (unsigned long)diff);
        if (fx >= 0) {
            printf(" (first at %d,%d: %04X vs %04X, bbox %d,%d..%d,%d)", fx, fy,
                   direct_fb[(size_t)fy * SIM_FB_WIDTH + (size_t)fx],
                   strip_fb[(size_t)fy * SIM_FB_WIDTH + (size_t)fx], fx, fy, fxe, fye);
        }
        if (restore_diff != 0u) {
            printf(", %lu px changed by the restore pass", (unsigned long)restore_diff);
        }
        printf("\n");
    }
}

static void screenshot(const char *name) {
    if (s_shot_count >= SHOT_COUNT) {
        fprintf(stderr, "[shot] too many screenshots; %s skipped\n", name);
        return;
    }
    display_wait_idle();
    verify_pixel_identity(name);
    display_wait_idle();

    shot_t *shot = &s_shots[s_shot_count];
    (void)snprintf(shot->name, sizeof shot->name, "%s", name);
    memcpy(shot->pix, sim_display_framebuffer(), sizeof shot->pix);

    char path[512];
    (void)snprintf(path, sizeof path, "%s/%s.png", s_shot_dir, name);
    if (write_png(path, shot->pix, SIM_FB_WIDTH, SIM_FB_HEIGHT, 1)) {
        printf("[shot] %s\n", path);
    } else {
        fprintf(stderr, "[shot] failed to write %s: %s\n", path, strerror(errno));
    }
    s_shot_count++;
}

/** Build the 5x2 contact sheet at 2x per screen. */
static void write_contact_sheet(void) {
    const int cols = 5;
    const int rows = 2;
    /* 480x320 cells are shown at 1x so the sheet stays a sane size. */
    const int scale = (SIM_FB_WIDTH > 320) ? 1 : 2;
    const int cell_w = SIM_FB_WIDTH * scale;
    const int cell_h = SIM_FB_HEIGHT * scale;
    const int sheet_w = cols * cell_w;
    const int sheet_h = rows * cell_h;

    uint16_t *sheet = (uint16_t *)malloc((size_t)sheet_w * (size_t)sheet_h * sizeof(uint16_t));
    if (sheet == NULL) {
        fprintf(stderr, "[shot] contact sheet allocation failed\n");
        return;
    }
    /* Missing cells stay black; the scenario always fills all ten. */
    memset(sheet, 0, (size_t)sheet_w * (size_t)sheet_h * sizeof(uint16_t));

    for (int i = 0; i < s_shot_count && i < cols * rows; i++) {
        const int cx = (i % cols) * cell_w;
        const int cy = (i / cols) * cell_h;
        for (int y = 0; y < cell_h; y++) {
            const uint16_t *src = s_shots[i].pix + (size_t)(y / scale) * SIM_FB_WIDTH;
            uint16_t *dst = sheet + (size_t)(cy + y) * (size_t)sheet_w + (size_t)cx;
            for (int x = 0; x < cell_w; x++) {
                dst[x] = src[x / scale];
            }
        }
    }

    char path[512];
    (void)snprintf(path, sizeof path, "%s/contact_sheet.png", s_shot_dir);
    if (write_png(path, sheet, sheet_w, sheet_h, 1)) {
        printf("[shot] %s (%dx%d)\n", path, sheet_w, sheet_h);
    } else {
        fprintf(stderr, "[shot] failed to write %s: %s\n", path, strerror(errno));
    }
    free(sheet);
}

/* ------------------------------------------------------------------------- */
/* Frame loop and input scripting                                            */
/* ------------------------------------------------------------------------- */

static FILE *s_csv;
static uint32_t s_frame;
static uint32_t s_next_advance_us = FRAME_US;

static void frame(void);
static void print_summary(void);

static void drain_commands(void) {
    ui_command_t cmd;
    while (ui_poll_command(&cmd)) {
        printf("[cmd] frame=%lu type=%u list=%u index=%u parent=%lu item=%lu value=%ld\n",
               (unsigned long)s_frame, (unsigned)cmd.type, (unsigned)cmd.list,
               (unsigned)cmd.index, (unsigned long)cmd.parent_id, (unsigned long)cmd.item_id,
               (long)cmd.value);
    }
}

static void frame(void) {
    gfx_render_stats_t before;
    gfx_render_stats_t after;
    gfx_render_get_stats(&before);

    ui_task();

    gfx_render_get_stats(&after);
    const uint32_t pixels = after.pixels - before.pixels;
    const uint32_t rects = after.rects - before.rects;
    const uint32_t bands = after.bands - before.bands;
    const uint32_t drawn = after.frames - before.frames;
    uint32_t direct = after.direct_pixels - before.direct_pixels;
    uint32_t strip = after.strip_pixels - before.strip_pixels;

    step_add(pixels, drawn, direct, strip);
    if (s_csv != NULL) {
        (void)fprintf(s_csv, "%lu,%s,%lu,%lu,%lu,%lu,%lu,%.3f\n", (unsigned long)s_frame, s_step,
                      (unsigned long)pixels, (unsigned long)direct, (unsigned long)strip,
                      (unsigned long)rects, (unsigned long)bands, est_spi_ms((double)pixels));
    }
    if (s_media_player) {
        /* The real fake-engine code from apps/pipod drains the UI commands and
         * publishes the now-playing state back into the UI. */
        sim_player_update();
    } else {
        drain_commands();
    }

    s_frame++;
    sim_time_advance_us(s_next_advance_us);
    s_next_advance_us = FRAME_US;
}

static void frames(int n) {
    for (int i = 0; i < n; i++) {
        frame();
    }
}

static void advance_before_next_frame(uint32_t us) {
    s_next_advance_us = us;
}

static void click(ui_button_t button) {
    (void)ui_post_button(button, true);
    frame();
    frame();
    (void)ui_post_button(button, false);
    frame();
}

/* ------------------------------------------------------------------------- */
/* Scenario                                                                  */
/* ------------------------------------------------------------------------- */

static void fill_fake_player(void) {
    ui_track_info_t track;
    memset(&track, 0, sizeof track);
    if (!sim_song_info(SIM_FIRST_SONG_ID + 42u, &track)) {
        fprintf(stderr, "sim library: song lookup failed\n");
        exit(1);
    }
    (void)snprintf(track.title, sizeof track.title,
                   "The Extraordinarily Long Midnight Signal Transmission");
    track.duration_ms = 245000u; /* 4:05 */
    track.queue_index = 3u;
    track.queue_length = 12u;

    ui_set_now_playing(&track);
    ui_set_play_state(UI_PLAY_PLAYING);
    ui_set_position(0u);
    ui_set_volume(60u);
    ui_set_battery(76u, false);
    ui_set_modes(true, false);
}

static void run_scenario(void) {
    /* --- 01: main menu (full repaint after the snapshot arrives) --------- */
    gfx_render_reset_stats();
    step_begin("01_main_menu");
    frames(6);
    screenshot("01_main_menu");

    /* --- 02: Music sub-menu (push from row 0) ----------------------------- */
    step_begin("02_music_menu");
    click(UI_BTN_SELECT);
    frames(10); /* 220 ms slide + highlight settle */
    screenshot("02_music_menu");

    /* --- 03: Songs list, scrolled ~20 rows -------------------------------- */
    step_begin("03_songs_list");
    (void)ui_post_wheel(3); /* Playlists -> Artists -> Albums -> Songs */
    frames(6);
    click(UI_BTN_SELECT);
    frames(12);
    for (int i = 0; i < 10; i++) { /* one tick per frame => acceleration x2 */
        (void)ui_post_wheel(1);
        frame();
    }
    frames(15);
    screenshot("03_songs_list_scrolled");

    /* --- 04: mid push slide, ~110 ms after SELECT on Music ---------------- */
    step_begin("04_transition");
    ui_go_home();
    frames(10);
    (void)ui_post_button(UI_BTN_SELECT, true);
    frame();
    (void)ui_post_button(UI_BTN_SELECT, false);
    frame(); /* click lands here: push starts, t = one frame */
    advance_before_next_frame(44000u); /* leave 44 ms for the frame after next */
    frame();                           /* +33 ms, t = two frames */
    frame();                           /* +44 ms => 110 ms after the push, t ~= 0.5 */
    screenshot("04_transition_mid");

    /* --- 05: Now Playing with marquee and 40 % progress ------------------- */
    step_begin("05_now_playing");
    frames(8); /* finish the slide */
    ui_go_home();
    frames(10);
    (void)ui_post_wheel(1); /* main row 1 = Now Playing */
    frames(6);
    click(UI_BTN_SELECT);
    frames(12);
    ui_set_position(98000u); /* ~40 % of 4:05 */
    frames(75);              /* 2.5 s: marquee is scrolling */
    screenshot("05_now_playing");

    /* --- 06: volume overlay (wheel on Now Playing) ------------------------ */
    step_begin("06_volume");
    (void)ui_post_wheel(3);
    frames(2);
    screenshot("06_volume_overlay");
    frames(60); /* 2 s: overlay times out and fades */

    /* --- 07: scrub mode --------------------------------------------------- */
    step_begin("07_scrub");
    click(UI_BTN_SELECT); /* enter scrub */
    frames(2);
    (void)ui_post_wheel(1); /* +2 s */
    frame();
    (void)ui_post_wheel(1); /* +10 s (fast tick) */
    frames(2);
    screenshot("07_scrub_mode");

    /* --- 08: Settings ----------------------------------------------------- */
    step_begin("08_settings");
    ui_go_home();
    frames(10);
    (void)ui_post_wheel(2); /* main row 3 = Settings */
    frames(6);
    click(UI_BTN_SELECT);
    frames(12);
    screenshot("08_settings");

    /* --- 09: About (unreachable by wheel; see the note above) ------------- */
    step_begin("09_about");
    ui_settings_activate(NULL, 5u);
    frames(12);
    screenshot("09_about");

    /* --- 10: Albums list -------------------------------------------------- */
    step_begin("10_albums");
    ui_go_home();
    frames(10);
    (void)ui_post_wheel(-3); /* main row 3 -> row 0 (Music) */
    frames(6);
    click(UI_BTN_SELECT);
    frames(12);
    (void)ui_post_wheel(2); /* Music row 0 -> row 2 (Albums) */
    frames(6);
    click(UI_BTN_SELECT);
    frames(12);
    screenshot("10_albums_list");

    /* --- 11: steady-state repaint of a static menu (no animation) --------- */
    /* Measures what the direct flash path is worth when nothing moves: the
     * status title box and every menu row come from flash, only the 2 px pad,
     * the area below the last row and the icon glyphs use the strip path. */
    ui_go_home();
    frames(10);
    step_begin("11_static_repaint");
    for (int i = 0; i < 3; i++) {
        ui_invalidate_view_all();
        frame();
    }
}

/* ------------------------------------------------------------------------- */
/* Media-pack scenario (11..15)                                              */
/* ------------------------------------------------------------------------- */

static void media_scan_report(const media_scan_report_t *r) {
    if (r == NULL) {
        return;
    }
    if (r->meta == NULL) {
        printf("[scan] %2u/%u %-32s skipped (status %d)\n",
               (unsigned)(r->index + 1u), (unsigned)r->count,
               r->name != NULL ? r->name : "?", (int)r->meta_status);
        return;
    }
    const media_meta_t *m = r->meta;
    const unsigned secs = m->duration_ms / 1000u;
    printf("[scan] %2u/%u %-28s %-5s %-22s %-20s %u:%02u %5lu Hz %uch %4lu kbps\n",
           (unsigned)(r->index + 1u), (unsigned)r->count,
           r->name != NULL ? r->name : "?", media_format_name(m->format),
           m->title[0] != '\0' ? m->title : "(untitled)",
           m->artist[0] != '\0' ? m->artist : "(no artist)", secs / 60u, secs % 60u,
           (unsigned long)m->sample_rate, (unsigned)m->channels,
           (unsigned long)m->bitrate_kbps);
}

static bool ensure_media_pack(void) {
    FILE *f = fopen(MEDIA_SIM_PACK, "rb");
    if (f != NULL) {
        fclose(f);
        return true;
    }
    printf("[media] building %s from test_media/ (scripts/pack_media.py)\n",
           MEDIA_SIM_PACK);
    const int rc = system("python -I scripts/pack_media.py --in test_media "
                          "--out sim/out/test_media.pack");
    if (rc != 0) {
        fprintf(stderr, "ui_sim: could not build %s; run "
                        "python -I scripts/gen_test_media.py first\n",
                MEDIA_SIM_PACK);
        return false;
    }
    return true;
}

static bool find_track_by_title(const char *title, media_track_info_t *out) {
    const ui_library_t *lib = media_library_ui(&s_media_lib);
    if (lib == NULL) {
        return false;
    }
    const uint32_t n = lib->count(UI_LIST_SONGS, UI_ID_ALL, lib->ctx);
    for (uint32_t i = 0; i < n; i++) {
        ui_list_item_t item;
        media_track_info_t ti;
        if (!lib->get_item(UI_LIST_SONGS, UI_ID_ALL, i, &item, lib->ctx)) {
            continue;
        }
        if (media_library_track(&s_media_lib, item.id, &ti) &&
            strcmp(ti.title, title) == 0) {
            *out = ti;
            return true;
        }
    }
    return false;
}

static void publish_media_track(const media_track_info_t *ti) {
    ui_track_info_t t;
    memset(&t, 0, sizeof(t));
    t.track_id = ti->id;
    t.album_id = ti->album_id;
    (void)snprintf(t.title, sizeof(t.title), "%s", ti->title);
    (void)snprintf(t.artist, sizeof(t.artist), "%s", ti->artist);
    (void)snprintf(t.album, sizeof(t.album), "%s", ti->album);
    t.duration_ms = ti->duration_ms;
    t.queue_index = 1u;
    t.queue_length = 1u;
    ui_set_now_playing(&t);
    ui_set_play_state(UI_PLAY_PLAYING);
    ui_set_position(1200u);
}

static void run_media_scenario(void) {
    /* --- 11: Artists list, real tag names --------------------------------- */
    gfx_render_reset_stats();
    step_begin("11_artists");
    frames(6);
    click(UI_BTN_SELECT); /* PiPod row 0 = Music */
    frames(10);
    (void)ui_post_wheel(1); /* Playlists -> Artists */
    frames(4);
    click(UI_BTN_SELECT);
    frames(12);
    screenshot("11_artists");

    /* --- 12: All albums (real album names + artist subtitles) ------------- */
    step_begin("12_albums_real");
    click(UI_BTN_MENU); /* back to Music (Artists was row 1) */
    frames(12);
    (void)ui_post_wheel(1); /* Artists -> Albums */
    frames(4);
    click(UI_BTN_SELECT);
    frames(12);
    screenshot("12_albums_real");

    /* --- 13: Songs of "Filtered Air" (album index 1, JPEG cover) ---------- */
    step_begin("13_album_songs");
    (void)ui_post_wheel(1); /* Field Notes -> Filtered Air */
    frames(4);
    click(UI_BTN_SELECT);
    frames(12);
    screenshot("13_album_songs");

    /* --- 14: Now Playing with the embedded JPEG cover --------------------- */
    step_begin("14_now_playing_real");
    click(UI_BTN_SELECT); /* first song: PLAY_LIST, UI pushes Now Playing */
    frames(40);           /* ~1.3 s of the 3 s clip, marquee settled */
    screenshot("14_now_playing_real_art");

    /* --- 15: Now Playing for a track whose album has no embedded art ------ */
    step_begin("15_now_playing_placeholder");
    s_media_player = false; /* stop the fake engine from overwriting state */
    media_track_info_t no_art;
    if (find_track_by_title("Dust Highway", &no_art)) {
        printf("[media] placeholder track: %s - %s (%s)\n", no_art.artist,
               no_art.title, no_art.album);
        publish_media_track(&no_art);
    } else {
        fprintf(stderr, "[media] placeholder track not found\n");
    }
    frames(30);
    screenshot("15_now_playing_placeholder");
}

static int run_media_mode(void) {
    if (!ensure_media_pack()) {
        return 1;
    }
    if (!media_host_flash_init(MEDIA_SIM_FLASH)) {
        fprintf(stderr, "ui_sim: cannot open %s\n", MEDIA_SIM_FLASH);
        return 1;
    }
    if (!media_host_flash_load(MEDIA_PACK_OFFSET, MEDIA_SIM_PACK)) {
        fprintf(stderr, "ui_sim: cannot load %s into the flash image\n",
                MEDIA_SIM_PACK);
        return 1;
    }

    const clock_t t0 = clock();
    const bool ok = media_library_scan(&s_media_lib, media_scan_report);
    const clock_t t1 = clock();
    s_media_scan_ms =
        (uint32_t)((1000.0 * (double)(t1 - t0)) / (double)CLOCKS_PER_SEC);

    const media_scan_stats_t *st = media_library_stats(&s_media_lib);
    printf("[media] scan %s in %lu ms: %u tracks, %u albums, %u artists, "
           "%u files (%u skipped)\n",
           ok ? (st->cache_hit ? "HIT" : "miss") : "FAILED",
           (unsigned long)s_media_scan_ms, (unsigned)st->tracks,
           (unsigned)st->albums, (unsigned)st->artists, (unsigned)st->files,
           (unsigned)st->skipped);
    printf("[media] parsers %lu, art decodes %lu, cached covers %u "
           "(%u placeholders), cache %lu B\n",
           (unsigned long)st->parse_calls, (unsigned long)st->art_decodes,
           (unsigned)st->art_albums, (unsigned)st->art_placeholders,
           (unsigned long)st->cache_bytes);

    const ui_library_t *lib = media_library_ui(&s_media_lib);
    if (lib == NULL) {
        fprintf(stderr, "ui_sim: the pack has no usable tracks\n");
        return 1;
    }

    const ui_config_t cfg = {
        .library = lib,
        .target_fps = 30u,
        .initial_volume = 60u,
        .long_press_ms = 600u,
    };
    ui_init(&cfg);

    sim_player_set_library(lib, &s_media_lib);
    sim_player_init();
    s_media_player = true;

    run_media_scenario();
    print_summary();
    return 0;
}

/* ------------------------------------------------------------------------- */
/* Report                                                                    */
/* ------------------------------------------------------------------------- */

static void print_summary(void) {
    printf("\n=== per-step frame statistics (33 ms virtual frames, %.1f MHz SPI) ===\n",
           s_spi_hz / 1e6);
    printf("%-16s %7s %6s %10s %10s %9s %11s %11s %9s %8s %9s\n", "step", "frames", "drawn",
           "avg_px", "max_px", "direct_%", "avg_spi_ms", "max_spi_ms", "budget_%", "fps_avg",
           "fps_worst");
    printf("%-16s %7s %6s %10s %10s %9s %11s %11s %9s %8s %9s\n", "----------------", "-------",
           "------", "----------", "----------", "---------", "-----------", "-----------",
           "---------", "--------", "---------");

    uint64_t total_px = 0u;
    uint64_t total_direct = 0u;
    uint64_t total_strip = 0u;
    for (int i = 0; i < s_step_count; i++) {
        const step_stat_t *s = &s_steps[i];
        const double avg_px = (s->frames > 0u) ? (double)s->pixels / (double)s->frames : 0.0;
        const double max_spi = est_spi_ms((double)s->max_pixels);
        /* Share of a 30 fps frame budget (33.333 ms) taken by the worst frame. */
        const double budget = max_spi * 100.0 / (1000.0 / 30.0);
        const double direct_pct =
            (s->pixels > 0u) ? (100.0 * (double)s->direct / (double)s->pixels) : 0.0;
        total_px += s->pixels;
        total_direct += s->direct;
        total_strip += s->strip;
        printf("%-16s %7lu %6lu %10.0f %10lu %8.1f%% %11.3f %11.3f %9.1f %8.1f %9.1f\n",
               s->name, (unsigned long)s->frames, (unsigned long)s->drawn, avg_px,
               (unsigned long)s->max_pixels, direct_pct, est_spi_ms(avg_px), max_spi, budget,
               max_fps_from_pixels(avg_px), max_fps_from_pixels((double)s->max_pixels));
    }

    printf("\ndirect DMA share: %llu / %llu px = %.1f%% of all pixels pushed (%llu strip)\n",
           (unsigned long long)total_direct, (unsigned long long)total_px,
           (total_px > 0u) ? 100.0 * (double)total_direct / (double)total_px : 0.0,
           (unsigned long long)total_strip);
    printf("direct-path verification: %s (%d screenshot(s) mismatched)\n",
           (s_verify_failures == 0) ? "all identical" : "FAILED", s_verify_failures);

    printf("\ntotal frames: %lu  virtual time: %.2f s\n", (unsigned long)s_frame,
           (double)sim_time_us() / 1e6);
    printf("panel: %llu pixels copied  backlight %u%%  SPI %lu Hz\n",
           (unsigned long long)sim_display_pixels_copied(), (unsigned)sim_display_backlight(),
           (unsigned long)sim_display_spi_clock());
}

/* ------------------------------------------------------------------------- */
/* main                                                                      */
/* ------------------------------------------------------------------------- */

int main(int argc, char **argv) {
    int argi = 1;
    if (argc > argi && strcmp(argv[argi], "--media") == 0) {
        s_media_mode = true;
        argi++;
    }
    if (argc > argi) {
        s_shot_dir = argv[argi++];
    }
    if (argc > argi) {
        s_csv_path = argv[argi++];
    }
    if (s_media_mode) {
        /* Keep the media run's statistics out of the UI-only CSV. */
#if PIPOD_DISPLAY_ST7796
        s_csv_path = "sim/out/frame_stats_media_480.csv";
#else
        s_csv_path = "sim/out/frame_stats_media.csv";
#endif
    }

    sim_mkdir("docs");
    sim_mkdir(s_shot_dir);
    sim_mkdir("sim");
    sim_mkdir("sim/out");

    s_csv = fopen(s_csv_path, "wb");
    if (s_csv == NULL) {
        fprintf(stderr, "ui_sim: cannot open %s: %s\n", s_csv_path, strerror(errno));
        return 1;
    }
    (void)fprintf(s_csv,
                  "frame,scenario_step,pixels,direct_px,strip_px,rects,bands,est_spi_ms\n");

    display_config_t dcfg;
    display_default_config(&dcfg);
    if (!display_init(&dcfg)) {
        fprintf(stderr, "ui_sim: display_init failed\n");
        return 1;
    }
    s_spi_hz = (double)display_get_spi_clock();
    if (s_spi_hz <= 0.0) {
        s_spi_hz = 75000000.0;
    }
    printf("ui_sim: panel %ux%u, SPI %lu Hz, backlight %u%%, fast pins %s\n",
           (unsigned)display_width(), (unsigned)display_height(),
           (unsigned long)display_get_spi_clock(), (unsigned)sim_display_backlight(),
           dcfg.fast_pins ? "on" : "off");
    printf("ui_sim: precomputed UI assets %u B (%u titles, %u rows)\n",
           (unsigned)UI_ASSETS_FLASH_BYTES, (unsigned)UI_ASSETS_TITLE_COUNT,
           (unsigned)UI_ASSETS_ROW_COUNT);

    if (s_media_mode) {
        const int rc = run_media_mode();
        if (fclose(s_csv) != 0) {
            fprintf(stderr, "ui_sim: failed to flush %s\n", s_csv_path);
            return 1;
        }
        s_csv = NULL;
        printf("[csv] %s\n", s_csv_path);
        return rc;
    }

    const ui_config_t cfg = {
        .library = sim_library_get(),
        .target_fps = 30u,
        .initial_volume = 60u,
        .long_press_ms = 600u,
    };
    ui_init(&cfg);
    fill_fake_player();

    run_scenario();
    write_contact_sheet();

    if (fclose(s_csv) != 0) {
        fprintf(stderr, "ui_sim: failed to flush %s\n", s_csv_path);
        return 1;
    }
    s_csv = NULL;
    printf("[csv] %s\n", s_csv_path);

    print_summary();
    return 0;
}
