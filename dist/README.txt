PiPod firmware and test song pack (Purdue Proton, RP2350B)
==========================================================

Files
  pipod_st7796.uf2 NEW firmware: ST7796 480x320 + real WAV/MP3 audio (flash this)
  pipod.uf2        older ILI9341 distribution image (not updated by this task)
  test_songs.uf2   the test song pack, written at flash offset 0x100000
  test_songs.bin   the same pack as a raw image (picotool / inspection)
  display_test.uf2 ILI9341 bring-up and SPI benchmarks
  spi_overclock.uf2 SPI margin sweep
  motion_test.uf2  UI motion/animation demo

Flashing (BOOTSEL drag-and-drop, in this order)
  1. Hold BOOTSEL, plug in USB, drag pipod_st7796.uf2 onto the RP2350 drive.
  2. Drag test_songs.uf2 onto the same drive.
  The pack lands at flash offset 0x100000 (14 MB region), so it does not
  overwrite the firmware. Re-flashing pipod_st7796.uf2 later does not erase it.
  The scan cache is rebuilt on the first boot of this version and when
  the pack or SD library changes. PiPod displays startup status during the scan.

Make a pack from your own songs
  python scripts/pack_media.py --in <folder> --out my_songs.bin --uf2 my_songs.uf2
  Capacity is 14 MB. MP3, FLAC, WAV, Ogg Vorbis and Opus are indexed; JPEG
  covers are decoded to 120x120 album art, other formats get a placeholder.
  Drag my_songs.uf2 onto the board instead of test_songs.uf2.

UART scan report (GP0 TX / GP1 RX, 115200 8N1)
  On boot the firmware validates the pack and either loads the scan cache or
  parses every file and decodes one cover per album. The first boot after a
  pack change takes several seconds (flash erase/program of the index and
  covers); later boots detect the same pack and load the cache. It prints one
  line per file with format, title, artist, album, duration, sample rate,
  channels, bitrate and art status, then totals, scan time, parse/art-decode
  counts and cache hit or miss. The second boot of the same pack is a cache hit
  (about 1 ms on the host) with zero tag parses. Without a valid pack the app
  tries SD first, then the flash pack; without either it uses an EMPTY library.

Audio: WAV PCM 8/16/24-bit mono/stereo and MP3 play through TLV320DAC3100
at 8000, 16000, 22050, 24000, 32000, 44100 or 48000 Hz. No resampling.
FLAC/Ogg/Opus are indexed. Selecting one shows an unsupported-format notice.
Timed lyrics on microSD use a same-folder, same-stem .lrc file, for example
Song.mp3 with Song.lrc. Use lines such as [00:12.50]First line.
Headphone insertion/removal automatically switches stereo headphones / mono
speaker with mute/settle sequencing. Plug headphones into the 3.5 mm jack and
wire a 4-8 ohm speaker across SPK+/SPK-. DAC VIN needs 5 V/VBUS for the speaker.
DFRobot VIN must be 3V3 (its SDA/SCL pullups go to VIN). The firmware scans
0x5A to 0x5D and uses 20 touch / 12 release. The wheel cable is reversed
(pad n -> channel 11-n). Wheel
taps: pad 0 MENU, pad 2 NEXT, pad 6 PREV. In menus, pad 8 selects and pad 4
toggles playback. On Now Playing, pad 8 toggles playback and pad 4 toggles
scrubbing. Slide around the ring to scroll. See docs/breadboard_pinout.md.
UART is diagnostics only; use the wheel and GP21/GP26 on-board buttons.
The headphone-to-speaker handoff was confirmed on the previous build.
This build requires a hardware check for the new UI and scrolling behavior.
