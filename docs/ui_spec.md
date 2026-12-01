# UI visual and behaviour spec (iPod-inspired, 320x240 landscape)

The public API is `lib/ui/ui.h`. It is a contract with the teammates: do not change it. Any change needs an explicit note in the task report.

## Palette (RGB565 through GFX_RGB)
- Background: white (255,255,255). Primary text: (20,20,24). Secondary text: (110,110,118).
- Status bar: vertical gradient (250,250,252) to (214,216,222), with a 1px bottom line (160,162,170).
- Selection highlight: vertical gradient (74,144,226) to (32,98,196), with white text on it.
- Progress track: (210,212,218), fill: the selection gradient colours, knob: none (iPod classic style).
- Volume overlay uses the same bar style, with a speaker glyph drawn from primitives.

## Layout
- **Status bar** y 0..21 (22 px): the screen title is centred (font_inter_14, semibold look not required). A play or pause glyph sits at the left (x 8). The battery glyph is at the right (outline 20x10 plus a nub, filled according to the level). Shuffle/repeat glyphs (small) sit left of the battery when active.
- **Content** y 22..239 (218 px).
- **Menu rows**: 27 px high, so 8 visible rows (216 px) plus a 2 px top pad. Text uses font_inter_16sb at x 12. A right chevron ">" (2 px stroke made from triangles/lines) at x 300 marks submenus. A subtitle, when present, is drawn right-aligned in font_inter_12, secondary colour, before the chevron. When the list is longer than 8 rows, a scrollbar runs at x 314..318: track (230,230,234), thumb (150,150,158) rounded, proportional.
- **Now Playing**: art 120x120 at (14, 40) with a 1px (200,200,206) frame. A soft reflection below it is optional, only if it fits the budget: the bottom 24 rows mirrored and blended 30%->0% into white, from y 162 to 186. The right column at x 148..308 holds: "3 of 12" (font_inter_12 secondary) at baseline 52; the title (font_inter_20b) at baseline 84, which marquee-scrolls when wider than 160 px (30 px/s, 1.5 s pause at each end, clipped to the column); the artist (font_inter_14) at baseline 108; the album (font_inter_14 secondary) at baseline 128. The progress bar is at y 196, x 14..306, 6 px tall, rounded. Elapsed "1:23" sits left and remaining "-2:41" sits right, in font_inter_12 at baseline 220. When nothing is playing, the screen shows a centred "Nothing playing" message.
- **Volume overlay** (Now Playing): turning the wheel changes the volume by 2 per tick, clamped 0..100, and sends UI_CMD_SET_VOLUME. The progress-bar area is replaced by speaker-low glyph, bar, speaker-high glyph for 1.5 s after the last tick, with a 150 ms fade or slide back.
- **Scrub mode**: SELECT on Now Playing toggles scrubbing. The wheel then seeks 2 s per tick (accelerating to 10 s per tick when ticks arrive within 60 ms of each other), the bar is drawn with a diamond knob, UI_CMD_SEEK is sent (debounced to at most 10/s), and the mode exits after 2 s idle or on SELECT.

## Menu tree
Main ("PiPod"): Music >, Now Playing (only when a track is set), Shuffle Songs, Settings >.
Music: Playlists >, Artists >, Albums >, Songs >.
Artists → Albums (parent = artist) → Songs (parent = album). Albums → Songs (parent = album). The top-level Songs list shows every song (parent UI_ID_ALL). Playlists → playlist songs.
Selecting a song sends UI_CMD_PLAY_LIST {list, parent_id, index, item_id} and pushes Now Playing.
Settings: Backlight (wheel adjusts 10..100 % in place and calls ili9341_set_backlight; the value is shown as the row subtitle), Shuffle (On/Off toggle sends UI_CMD_SET_SHUFFLE), Repeat (On/Off sends UI_CMD_SET_REPEAT), Display Clock (cycles the achievable rates **18.75 / 25 / 37.5 / 75 MHz** via ili9341_set_spi_clock and shows the achieved MHz, e.g. "18.75 MHz"; 75 MHz is the driver default), Performance overlay (On/Off: a tiny FPS/CPU% readout drawn in the status bar), About (a static screen: "PiPod", build date, display clock, free-RAM estimate).
Lists are virtualised: fetch rows through ui_library_t only for visible rows, and cache them (a ring of 10 ui_list_item_t, keyed by list/parent/index). Stacks are at most 8 levels deep, and each level stores {kind, parent_id, selected index, scroll offset}.

## Buttons
- MENU click: go back (pop). At root: do nothing. MENU long-press: go home.
- SELECT click: activate the row. On Now Playing: toggle scrub.
- PLAY_PAUSE click: UI_CMD_TOGGLE_PAUSE (any screen). PLAY_PAUSE long-press: nothing (reserved for "sleep").
- NEXT/PREV click: UI_CMD_NEXT / UI_CMD_PREV. Long-press: repeated UI_CMD_SEEK of +/-3 s every 200 ms while held (fast-forward/rewind), using the last known position and duration.
- A click is a release before long_press_ms. A long press fires once at long_press_ms, while the button is still held.

## Animation (time-based, using time_us_32, never frame-count based)
- Selection highlight: its y animates toward the target with a critically damped spring or exponential easing (about 90 ms to settle). Only the union of the old and new highlight rows is invalidated each frame.
- List scrolling: when the selection would leave the view, the list offset animates smoothly in pixels. Only the content area is invalidated while it moves. Wheel acceleration: if ticks arrive less than 40 ms apart, each tick moves 2 rows; under 20 ms, 4 rows (lists of 50 items or more only).
- Screen push/pop: a 220 ms horizontal slide with ease-out cubic. Push: the new screen enters from the right and the old one exits left; pop is the reverse. Both screens are drawn with an x offset and the content area is invalidated for the duration. The status bar title cross-fades or switches at the midpoint.
- Marquee: invalidate only the title clip rect.
- Progress: invalidate the bar and time labels only when the displayed pixel or second changes.
- When nothing is animating and no state has changed, a frame renders nothing (idle frame) and the core sleeps.

## Performance targets (must hold on the hardware)
- 30 FPS while animating. Rendering one 320x16 strip must stay well under the strip's DMA time (81,920 bits / 75 MHz = **1.092 ms**), so CPU work overlaps DMA. Precomputed assets (status title, static menu rows, album art) travel straight from flash through the XIP stream unit instead of the strips.
- UI RAM of 64 KB or less, including gfx strip buffers (20 KB). No malloc.
