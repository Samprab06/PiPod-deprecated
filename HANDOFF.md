# Handoff: PiPod (ECE 362 final project)

Read this first, then [PLAN.md](PLAN.md) (status, open issues, porting plan) and
[BUILD.md](BUILD.md) (how to build, flash and test). Snapshot: 2026-12-01,
commit `1741565` plus this file.

## 1. What the project is

An iPod-style music player on a **Purdue Proton board (RP2350B, 16 MB flash)**:

- ST7796 480x320 SPI display with an iPod-like UI
- WAV and MP3 playback through a TLV320DAC3100, switching between a speaker and headphones
- MPR121 capacitive click wheel
- Songs from a flash "song pack" or a microSD card

The team builds it on a **breadboard only**. A KiCad PCB exists in
`362-final-project/hardware/` but is not in use.

## 2. Repositories and folders

| Path | GitHub | Role |
|---|---|---|
| `D:\362Project` | `Samprab06/PiPod-deprecated` (HTTPS) | **All working code.** Pico SDK + CMake. `main` = `breadboard-mpr121`. Firmware, simulator, host tests, docs, UF2s in `dist/`. |
| `D:\362FinalProject` | `Samprab06/362-final-project` | **The final project.** PlatformIO. Every `.c`/`.h` file is a blank placeholder that the team fills **by hand** from PiPod-deprecated, following `PLAN.md` (a git-ignored copy of the same plan lives there). |
| `D:\PiPodSim` | none | A stale local copy of the simulator. The real one is `sim/` in PiPod-deprecated. |

GitHub access uses `gh` with HTTPS. SSH to GitHub isn't set up on this machine
(no known_hosts entry).

## 3. Rules the user set (follow them)

- **Never write `.c` or `.h` content in `D:\362FinalProject`.** The team ports
  it by hand. You may edit `platformio.ini`, the `.py` scripts, `PLAN.md`,
  `.gitignore` and `library.json`, and create blank placeholder files.
- **Ask before every commit and every push** unless the user just asked for
  one. Commit messages carry **no AI attribution** (no Co-Authored-By, no
  "Generated with").
- **No commits in `362-final-project` from the agent.** The user commits
  there themselves. Give them the commands when asked.
- **Ask when unsure.** Don't make assumptions about hardware or the user's intent.
- `PLAN.md` in the final project must not mention parts that were only used
  for testing. Those are the TTP223 touchpads, the old `input_wheel` module,
  the UART keyboard (`input_uart`), and `sim_*` / `audio_load_sim`. The final
  firmware keeps `input_buttons`, `input_clickwheel`, `input_mpr121` and
  `input_wheel_math.h`.
- The plan is organised **by feature phase and by function** (Display ->
  Audio -> Touch -> Storage -> Media -> UI -> Player), not as whole-file copies.
- Delegation (only if you use BanyanCode workers): use `opencode-go/hy4-flash`
  or `opencode-go/deepseek-v4.1-flash`, several in parallel on disjoint
  files. **Do not use `openai/gpt-6.1-sol`.** `opencode-go/hy4-flash-free`
  fails to start.

## 4. Hardware and wiring (breadboard)

The pin map is in `boards/pipod_breadboard_pins.h`. The full table is in
`docs/breadboard_pinout.md`.

| Part | Connections |
|---|---|
| ST7796 (SPI0) | SCK GP2, MOSI GP3, DC GP4, RST GP5, CS GP14, backlight on 3V3, no MISO. SPI at 75 MHz (verified by the user) |
| microSD (SPI1) | MISO GP8, CS GP9, SCK GP10, MOSI GP11, no card detect |
| DFRobot DFR0129 MPR121 (i2c1) | VIN **3V3** (its SDA/SCL pull-ups go to VIN), GND, SDA GP6, SCL GP7, IRQ GP12, ADDR not connected |
| TLV320DAC3100, Adafruit 6309 (i2c0) | VIN **5 V/VBUS** (class-D speaker), GND, SDA GP16, SCL GP17, RST GP15, DIN GP18, WSEL GP19, BCK GP20, IO/INT1 GP13. MCK, MIC, BIAS, AIN not connected. 4-8 ohm speaker on SPK+/-, headphones in the 3.5 mm jack |
| On-board buttons | GP21 SELECT, GP26 MENU |
| Debug UART0 | GP0 TX, GP1 RX, 115200. **The firmware log is on UART, not USB.** |

### Click wheel mapping

- The DFRobot wheel has 8 ring pads, numbered 0-7 clockwise from 3 o'clock.
  The centre is a mounting hole, not an electrode.
- The user plugs the cable **reversed**: wheel pad n goes to MPR121 channel 11-n.
- Ring clockwise from the top: ELE5 (tap = MENU), ELE4, ELE11 (NEXT), ELE10,
  ELE9 (PLAY/PAUSE), ELE8, ELE7 (PREV), ELE6.
- ELE3 (pad 8 on the cable) is SELECT.
- Sliding round the ring scrolls. Tap is 350 ms or shorter, hold starts at
  500 ms, a move of more than 25 degrees counts as a scroll, 24 ticks per
  revolution.
- One mapping table drives all of this: `PIPOD_DFROBOT_RING` and
  `PIPOD_DFROBOT_CENTRE` in the pin header. `input_clickwheel_dfrobot_config()`
  reads it.

### Audio design decisions (fixed)

- MCLK isn't wired, so the DAC PLL runs from **BCLK**. PLL_CLKIN must be at
  least 512 kHz, so I2S uses **64 BCLK per frame**: 16-bit samples
  left-justified in 32-bit slots, standard I2S. That makes 8 kHz audio give
  512 kHz.
- Supported rates are 8, 16, 22.05, 24, 32, 44.1 and 48 kHz (PLL table in
  `lib/audio/tlv320dac3100.c`). There is no resampling. Other rates are
  logged and skipped.
- Formats: WAV PCM (8/16/24-bit, mono or stereo) and MP3 via minimp3 (CC0,
  `third_party/minimp3`). FLAC, Ogg and Opus are indexed but skipped at
  playback.
- The headset detect (page 0 reg 67, INT1 on GP13) switches outputs: with
  headphones in, the stereo headphone driver is on and the speaker is off;
  otherwise the speaker is on (mono). Switching mutes, waits to settle, then
  unmutes.
- P3 R16 = 0 after reset, so the detect and debounce timers use the internal
  oscillator. They default to MCLK, which isn't wired.

### Flash layout

- Firmware sits at `0x10000000`, and its image must stay **under 1,048,576
  bytes** (`MEDIA_FIRMWARE_MAX`).
- The song pack sits at offset `0x100000` (up to 14 MB). It comes from
  `dist/test_songs.uf2` or from `scripts/pack_media.py`.
- The current `pipod_st7796` image is about **993 KB**, so there is very
  little room. If it grows, move the pack offset or trim assets.

## 5. Code map (PiPod-deprecated)

- `apps/pipod/main.c`:
  - core 0 runs the audio producer, the input poll (200 Hz) and the player;
  - core 1 runs the display and UI;
  - `init_mpr121()` and `poll_mpr121()` feed the click wheel.
- `apps/pipod/player.c/.h`: the playback state machine (play, pause,
  next/prev, end of track, rate changes, skipping bad files). It drives the
  Now Playing screen through `ui_set_*()` and reads commands with
  `ui_poll_command()`.
- `lib/audio/`:
  - `tlv320dac3100.*`: codec, PLL table, power sequencing, `tlv_service()`
    state machine
  - `i2s_out.*` and `i2s_out.pio`: PIO + DMA ring
  - `audio_output.*`: jack switching
  - `decoder.*`, `wav.*`: decoding
  - `test/`: host tests
- `lib/input/`:
  - `input_mpr121.*`: driver; scans 0x5A..0x5D when `cfg.address == 0`
  - `input_clickwheel.*`: angle, scroll and tap logic
  - `input_wheel_math.h`: tick quantizer
  - `input_buttons.*`
  - The old `input_wheel`, `input_touchpads` and `input_uart` are test-only
    and are not part of the final build.
- `lib/display` (ST7796 + DMA), `lib/gfx` (+ generated fonts), `lib/ui`
  (+ generated assets), `lib/media` (song pack, metadata, album art, scan
  cache, SD library), `lib/storage` (FatFS over SPI), `lib/flashstream`.
- `sim/`: host UI simulator (`bash sim/build.sh [--st7796] [--media]`).
- `scripts/`: font, asset and test-media generators, and `pack_media.py`.
- `tools/` (git-ignored): arm-gnu 14.2, Pico SDK 2.3.1, picotool.
- `dist/`: UF2s. `pipod_st7796.uf2` is the current firmware.

## 6. PlatformIO setup (362-final-project)

`platformio.ini`:

- the course's proton platform:
  `norandomtechie/platform-raspberrypi#feature/proton-picosdk-support`
- `framework = picosdk`, picoprobe for upload and debug
- **Pico SDK 2.3.1 pinned** via `platform_packages`
  (`maxgerhardt/pico-sdk.git#287a9540983e0d2326802a5e8e49fe5ff8907770`).
  2.3.x is needed because `media_flash_pico.c` uses `multicore_lockout_ready()`.
- FatFS via `lib_deps` (`carlk3/no-OS-FatFS-SD-SDIO-SPI-RPi-Pico#v3.6.2`)
- `-O2`, and `PIPOD_DISPLAY_ST7796=1`

PlatformIO keeps **one global** SDK package
(`~/.platformio/packages/framework-picosdk`). Pinning 2.3.1 broke the old
ECE 362 labs; the user said that's fine.

The proton builder was written for SDK 2.2. Two scripts adapt it to 2.3.1:

- `sdk_paths.py` (pre): adds the `hardware_xip_cache` include, and creates a
  `pad_checksum` wrapper that calls the renamed `pad` script without `-s`.
- `sdk_link.py` (post): switches to
  `src/<mcu>/pico_platform/memmap_default.ld`, generates
  `pico_psram_region.ld`, adds the linker include paths and
  `default_locations.ld`, and rewrites the old script path inside
  LINKFLAGS. Verified: the full firmware links and picotool reports a valid
  RP2350 image.

Other files:

- `lib/ui/library.json` compiles only `ui_assets_build.c` from `assets/`.
- `.gitignore` ignores `.pio`, `PLAN.md` and KiCad temp files.

PIO (`.pio` assembler) handling under this platform wasn't confirmed. If
pioasm doesn't run, put the generated
`build_audio/lib/audio/i2s_out.pio.h` at `lib/audio/i2s_out.pio.h`. PLAN
phase 2.3 covers this.

**Placeholders still missing** in the final project (to create blank when
asked): `lib/audio/*` (tlv320dac3100, i2s_out + .pio, audio_output, decoder,
wav), `src/player.c/.h`, `lib/minimp3/minimp3.h`.

The user has started filling `include/pipod_breadboard_pins.h` and
`src/pipod_pins.h`. PLAN step 1.1 lists what still needs fixing:
- the TTP223 entries left in `PIPOD_PIN_LIST`
- `PIPOD_PIN_COUNT 23u`
- the missing DFRobot ring block
- the commented-out DAC pins
- the address: they wrote 0x5A

## 7. Open issues, in priority order

1. **The wheel did not respond** on the first hardware test with
   `pipod_st7796.uf2`.
   - Likely cause: the firmware passes a fixed address
     (`PIPOD_MPR121_ADDRESS` = 0x5B). The user's own header says 0x5A.
   - Fix (not done yet; the user asked for it, then redirected to this
     handoff): in `apps/pipod/main.c` `init_mpr121()`, set
     `cfg.address = 0;` so the driver scans 0x5A..0x5D.
   - Then rebuild, and build with `-DPIPOD_TOUCH_DEBUG=1` for pad logging.
   - Ask the user for the UART0 boot log (`[mpr121] ACK at 0x..`,
     `reset CDT=0x24`, or `[input] WARNING`).
   - Also check the wiring: VIN at 3V3, SDA GP6, SCL GP7, IRQ GP12.
   - If the chip is found but there are still no events: check the touch
     thresholds (12/6) and the `threshold = 6` delta gate in
     `input_clickwheel.c`, and whether ELE3 reads as permanently touched.
     A held centre suppresses ring input.
2. **Audio not yet heard on hardware.** Bring-up order:
   1. DAC ACK at 0x18
   2. PLL lock
   3. headphones
   4. speaker (5 V VIN)
   5. jack insert and remove switching
3. **Porting.** Phases 2, 5, 6 and 7 of PLAN.md were never compiled in
   PlatformIO (phases 1, 3 and 4 were). Check each with `pio run` before
   giving it to the team.
4. `dist/pipod.uf2` (the older ILI9341 target) was rebuilt but isn't the
   breadboard target. Use `pipod_st7796.uf2`.

## 8. Build quick reference

Full detail is in BUILD.md.

```sh
export PATH=/c/msys64/ucrt64/bin:$PATH
cmake -S . -B build_audio -G "MinGW Makefiles" \
  -DCMAKE_MAKE_PROGRAM=C:/msys64/ucrt64/bin/mingw32-make.exe \
  -DPICO_SDK_PATH=D:/362Project/tools/pico-sdk \
  -DPICO_TOOLCHAIN_PATH=D:/362Project/tools/arm-gnu \
  -DPICO_PLATFORM=rp2350-arm-s -DPICO_BOARD=proton \
  -DPICO_BOARD_HEADER_DIRS=D:/362Project/boards -DPIPOD_PINS=BREADBOARD
cmake --build build_audio --target pipod_st7796 -j8
```

- Keep build folders on short paths (`D:/362Project/build_*`). A build under
  `%TEMP%` crashed the linker.
- `python` on this machine is the Microsoft Store stub. Use `py`.
- There is no `jq`. Use `node` for JSON.
- Host tests: the clickwheel, WAV and MP3 tests pass (commands in BUILD.md).
- Simulator: builds and runs at both sizes.

## 9. History in brief

| When | What |
|---|---|
| Oct-Nov 2026 | Display, UI, media pack, SD and MPR121 work on the Pico SDK repo. The TTP223 and UART inputs were used for testing only. |
| 2026-11-30 | The PlatformIO final project was created. SDK pinned to 2.3.1 with the builder scripts. The KiCad PCB moved to `hardware/`. The simulator, host tests and docs were committed to PiPod-deprecated (`ac44a9c`). |
| 2026-12-01 | TLV320DAC3100 audio, the DFRobot wheel (reversed cable), WAV/MP3 player, an audio review with fixes, BUILD.md and the phased PLAN.md (`1741565`). First hardware test: the wheel did not respond. |
