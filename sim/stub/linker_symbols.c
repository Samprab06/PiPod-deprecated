/*
 * Heap bounds normally provided by the SDK linker script (see ui_settings.c).
 *
 * The About screen estimates free RAM from the distance between these symbols.
 * The host uses the default MinGW PE linker script, which is subtly different
 * from the Pico one:
 *
 *  - `__end__` is assigned by the script inside the .endjunk output section.
 *    An empty .endjunk is discarded, which makes every reference to __end__
 *    fail ("defined in discarded section"), so the marker below keeps that
 *    section alive.
 *  - `__HeapLimit` does not exist. The fake heap below lives in .rsrc, which
 *    the default script places after .endjunk, and the limit symbol sits in the
 *    NOLOAD .stab section that follows .rsrc. That yields a stable ~200 KB
 *    "free heap" for the About screen without touching lib/ui.
 */

#include <stdint.h>

/* Keep .endjunk (and therefore the linker-provided __end__) alive. */
__attribute__((section(".endjunk"), used)) static char s_endjunk_marker[1];

/* 192 KB fake heap between __end__ and __HeapLimit. */
__attribute__((section(".rsrc"), used)) static char s_sim_heap[192u * 1024u];

/* Symbol address only; the section is NOLOAD so it costs no file space. */
char __HeapLimit __attribute__((section(".stab"), used));
