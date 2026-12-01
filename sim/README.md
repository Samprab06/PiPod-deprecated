# Host UI simulator

`sim/` builds the **real** `lib/ui`, `lib/gfx`, the generated fonts and demo
assets, plus `apps/pipod/sim_library.c`, against host stubs for the Pico SDK
and the ILI9341 driver. It renders a scripted scenario into PNG screenshots
and writes per-frame renderer statistics; no board is needed.

## Build and run

Requires gcc (MSYS2 UCRT64 by default, override with `CC=...`):

```sh
bash sim/build.sh            # build + run the UI scenario at 320x240 (01..10)
bash sim/build.sh --st7796   # build + run the UI scenario at 480x320 (01..10)
bash sim/build.sh --media    # build + run the media-pack scenario (11..15)
bash sim/build.sh --no-run   # build only
```

`--st7796` compiles the real stack (lib/ui, lib/gfx, display.h) with
`-DPIPOD_DISPLAY_ST7796=1`, exactly like the ST7796 firmware target: the strip
buffers become 480 px wide, lib/ui selects the 480x320 layout, fonts and
precomputed assets, and the host driver stub becomes `sim/stub/st7796_sim.c`
(480x320 framebuffer, 37.5 MHz default clock). `--media` can be combined with
`--st7796`; pack generation needs a `python`/`py` on PATH (the build probes
`python`, then `py`, then `python3`, and accepts `PYTHON=...` as an override).

`--media` generates `test_media/` first when it is missing, packs it with
`scripts/pack_media.py` into `sim/out/test_media.pack`, loads that into the
host flash image at `MEDIA_PACK_OFFSET`, runs `media_library_scan()` and drives
the UI through `media_library_ui()`. The pack/library code in the binary is the
same code the device runs; only the flash primitives are the host backend
(`lib/media/host/media_flash_host.c`).

Warnings in `sim/` fail the build; warnings in real `lib/` sources are printed
and counted but do not stop it.

Sources:

- sim driver: `sim/ui_sim.c`, `sim/stub/*`
- UI/gfx: `lib/ui/*.c`, `lib/ui/assets/ui_assets.c`, `lib/gfx/*.c`, `lib/gfx/fonts/*.c`
- app: `apps/pipod/sim_library.c`, `apps/pipod/sim_player.c` (real fake engine)
- media: `lib/media/media_library.c`, `media_pack.c`, `media_cache.c`,
  `media_meta*.c`, `media_art.c`, `lib/media/host/media_flash_host.c`,
  `third_party/tjpgd/tjpgd.c`
- demo art: `lib/ui_demo_assets/*.c`

The precomputed UI assets (`lib/ui/assets/`) are the flash images the direct
layer path streams to the panel. `sim/stub/ili9341_sim.c` implements
`ili9341_blit_flash_async()` by copying them into the framebuffer and counting
`flash_bytes`, so the renderer's direct path runs exactly as on the device.

## Outputs

| Path | Contents |
|---|---|
| `docs/screenshots/*.png` | one screenshot per 320x240 scenario step (`01..10`, `11..15` in media mode) |
| `docs/screenshots/480x320/*.png` | the same steps rendered by `--st7796` |
| `docs/screenshots/contact_sheet.png` | 2x contact sheet of the ten UI screens (1x at 480x320) |
| `sim/out/frame_stats.csv` | per-frame `pixels,direct_px,strip_px,rects,bands,est_spi_ms` (320x240) |
| `sim/out/frame_stats_480.csv` | the same for the 480x320 build |
| `sim/out/frame_stats_media.csv` | the same for `--media` (320x240) |
| `sim/out/frame_stats_media_480.csv` | the same for `--media --st7796` |
| `sim/out/test_media.pack` | the packed `test_media/` folder |
| `sim/out/media_flash.bin` | 16 MB host flash image (pack + scan cache) |
| `sim/out/blit_trace.txt` | per-blit window trace |
| `sim/out/ui_sim.exe` | host binary |

`est_spi_ms` is pure wire time at the selected panel clock (`pixels * 16 / hz`;
75 MHz for the ILI9341 default, 37.5 MHz for the ST7796 default); it is a
host-derived estimate, not a hardware measurement. The per-step summary also
prints the share of pixels that travelled through the direct flash path
(`direct_%`).

Every screenshot is preceded by a pixel-identity check: the simulator repaints
the same screen once with `gfx_direct_set_enabled(false)` (strip only) and once
with the direct layers, compares both framebuffers and restores the renderer
statistics. `[verify] ... direct == strip (pixel-identical)` means the
precomputed assets and the scene drawing agree bit for bit; a mismatch is
reported with the first differing pixel and counted in the final summary.

## Notes

- The Settings wheel is trapped on the Backlight row by `ui_settings_wheel()`,
  so the scenario opens About through `ui_settings_activate()` directly. That
  is a UI bug, not a simulator feature.
- Media mode keeps `sim/out/media_flash.bin` between runs, so the first run is
  a full scan and later runs are cache hits. Delete the file to force a
  rescan, or change the pack (the key follows the pack TOC).
- Non-ASCII tags are UTF-8 in the library; the fonts are ASCII-only, so the UI
  draws every non-ASCII byte as `?` (for example "Héloïse Brünn" becomes
  "H??lo??se Br??nn"). The UART scan report prints the raw UTF-8 bytes.
