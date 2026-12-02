# Media + DMA asset design spec (internal, not committed)

Read this together with docs/design.md. Platform: RP2350B on the Purdue Proton, Pico SDK 2.3.1, C11, no malloc after init. UI on core 1, audio and scanning on core 0.

## Goals
1. Extract metadata (tags, stream info, embedded cover art location) from MP3 (ID3v2.2/2.3/2.4 + ID3v1, Xing/Info/VBRI for duration), FLAC (STREAMINFO, VORBIS_COMMENT, PICTURE), WAV (fmt, data, LIST/INFO, `id3 ` chunk) and Ogg Vorbis / Ogg Opus (identification + comment headers, METADATA_BLOCK_PICTURE base64, duration from the last granule position).
2. Until the SD card arrives, songs live in the onboard 16 MB QSPI flash as a read-only "media pack" written from the PC with picotool. All file access goes through `media_source_t` (lib/media/media_source.h), so SD support later only adds a backend.
3. Use DMA for bulk data wherever possible: flash -> display (precomputed UI assets and album art), and later flash -> audio decoder input.
4. Everything runs first in the PC simulator (sim/), then on the board.

Audio decoding and I2S are NOT in scope. We only provide the byte-stream interface for the audio teammate.

## Flash layout (16 MB, XIP base 0x10000000)
| Region | Offset | Size | Contents |
|---|---|---|---|
| firmware | 0x000000 | 1 MB | the program (pipod is about 0.5 MB) |
| media pack | 0x100000 | 14 MB | PPAK image, written by `picotool load pack.bin -o 0x10100000` (or the generated pack.uf2) |
| cache | 0xF00000 | 1 MB | written on the device at scan time: library index + decoded 120x120 RGB565 art |

These are defined once in lib/media/flash_layout.h (`MEDIA_PACK_OFFSET`, `MEDIA_PACK_MAX`, `MEDIA_CACHE_OFFSET`, `MEDIA_CACHE_SIZE`). The firmware link must not grow past 1 MB: add a CMake/size check that fails the build if it does.

## Library index (lib/media/media_library.c)

`media_library_scan()` is called once at boot on core 0, before core 1 exists.
It opens the pack, derives `media_pack_cache_key()` from the TOC CRC and:

1. **Cache hit** (same key): loads the index from the cache (no tag parse, no
   JPEG decode, ~1 ms on the host) and rebuilds the RAM vectors/art views.
2. **Cache miss**: `media_cache_reset()`, then for every file
   `media_meta_parse()` with a 4 KB static scratch. Albums are grouped by
   (album artist if set, else artist, album), case-insensitively. The first
   decodable embedded baseline JPEG is stored for each album. If one
   track has missing, unsupported, or corrupt art, later tracks can still
   supply the cover. After the scan, an album without a usable cover gets
   `media_art_placeholder_120()` seeded by a hash of artist+album. The cover is
   written to the cache (28,800 B, 4-byte aligned) only while the index reserve
   still fits. Track blocks (160 B each: metadata + title + artist) are
   appended as files are parsed. At the end the sorted order vectors, the
   artist/album records, the track-offset table and a root record are appended
   and the cache is committed with `media_cache_commit_ex()`.

The 12 user bytes of the cache header (`PPCH`) hold `"PPLB"`, the root-record
offset and a layout version, so the index does not need a fixed cache offset.
Cache layout after a scan:

```
0x000000  cache header sector (user bytes -> root offset)
0x001000  track blocks (160 B each) and album covers (28,800 B each),
          interleaved in scan order
   ...    u32 track offset table
          artist records (56 B: name[48], album range)
          album records  (64 B: name[48], artist, song range, art offset)
          u16 artist order, album order, album-by-artist order
          u16 all-songs-by-title order, songs-by-(album,disc,track,title) order
   ...    root record (64 B, last; validated magic + version + bounds)
```

Sorting is case-insensitive ASCII; a leading `"The "` is ignored for names
(artists, albums, all-song titles). Songs within an album are ordered by disc,
then track number (unknown = last), then title. Tie-breaks use the record index,
so the order is deterministic.

Limits and RAM: **512 tracks / 128 albums / 128 artists** (static). Overflow
entries are skipped and counted (`stats.skipped`). After the scan the library
keeps only `uint16` order vectors, the `u32` track-offset table and one
`gfx_image_t` per album (`sizeof(media_library_t)` about **6 KB**); all strings
are read from the cache through `media_cache_ptr()`. The transient scan work
area (title copies for sorting, album/artist tables, one 28,800 B cover and the
4 KB TJpgDec pool) is static and adds about **87 KB** of `.bss`; pipod's total
BSS is about 134 KB of the 512 KB SRAM. The 1 MB cache holds the index (about
10-100 KB depending on tags) plus at most ~30 covers; albums beyond that get no
cached image (the UI draws its placeholder).

The audio side gets a `media_source_t` over the audio payload from
`media_library_track()`; see lib/media/media_stream.h and docs/api.md
"Audio integration".

## PPAK media pack format (little-endian)
```
header (32 bytes): char magic[4]="PPAK"; u16 version=1; u16 file_count; u32 total_size;
                   u32 toc_offset; u32 toc_crc32; u8 reserved[12]
toc entry (80 bytes each): char name[64] (UTF-8 path, NUL padded); u32 offset (from pack start,
                   4096-aligned); u32 size; u32 crc32; u32 flags (0)
```
The file data is contiguous. On the device the media_source backend sets `xip_base` to the file's XIP address, so readers can memcpy or DMA straight from flash.

## Flash writes (cache region)
Flash program/erase stalls all XIP, including code on both cores and any audio. Only write during the library scan (before playback), using the SDK's `flash_safe_execute()` (the other core must have called `flash_safe_execute_core_init()` or be idle). Never write during playback. The host simulator backs the whole 16 MB flash with a file (sim/out/flash.bin), so the same cache code runs on both.

## Album art
Embedded JPEG is decoded once at scan time with TJpgDec (third_party/tjpgd, R0.03, keep its copyright notice) through a filtering reader (raw / ID3 unsync / base64 + FLAC-PICTURE unwrap). It is scaled to exactly 120x120 RGB565 (centre-crop to square, TJpgDec 1/2/4/8 prescale and then box filter), and written to the cache region. PNG and other formats get a placeholder for now. The UI then gets a `gfx_image_t` whose `pixels` point at the XIP cache address, so it can be DMA'd straight to the display.

## DMA from flash to display
The RP2350 XIP streaming unit (datasheet 4.4.3: XIP_CTRL STREAM_ADDR / STREAM_CTR, FIFO read through the XIP_AUX port, DREQ_XIP_STREAM) streams flash in the background without stalling code fetches. There is only one, so lib/flashstream arbitrates it (non-blocking claim/release, audio has priority). When the stream unit is busy, the display falls back to the normal CPU strip render for that element.

Display path: stream DMA channel (DREQ_XIP_STREAM, 32-bit) -> RAM ping-pong buffer -> SPI DMA channel (SPI TX DREQ, 16-bit). This must never let the SPI channel read a half that hasn't been filled yet (chunk handshake or chained control blocks). Channels are claimed dynamically.

gfx integration ("direct layers"): an opaque image fully on-screen and fully inside one dirty rect area can be sent by DMA instead of being rendered into strips. Vertical clipping works by pointer offset; horizontal clipping or anything drawn on top means falling back to strip rendering. Precomputed assets (scripts/gen_ui_assets.py, generated into lib/ui/assets/) are: status bar backgrounds for the static screen titles, static menu rows (normal + highlighted) for the Main/Music/Settings menus, and status icons. Album art comes from the cache region.

## Display defaults (user decision 2026-10-29)
75 MHz SPI + fast pin drive become the driver defaults (ILI9341_SPI_HZ = 75000000, fast drive on in init). The settings clock menu stays.

## Test media
scripts/gen_test_media.py uses ffmpeg (on PATH) to synthesise short sine/chord clips, with fictional tags only, in MP3 (ID3v2.3 and v2.4 + v1, APIC JPEG), FLAC (Vorbis + PICTURE), WAV (LIST INFO), Ogg Vorbis and Ogg Opus (METADATA_BLOCK_PICTURE). It covers edge cases: UTF-16 tags, non-ASCII, very long titles, missing tags, PNG art, no art, VBR MP3 with a Xing header. Covers are made from assets/demo_art/*.png. Output goes to test_media/ (not committed). It also writes test_media/expected.json from ffprobe for the host tests.

lib/media/test/library_host_test.c packs test_media/, scans it into the
file-backed flash image, checks the counts/orders/art pointers/audio source,
and proves the cache path (a second scan parses 0 tags; a changed pack forces a
full rescan).
