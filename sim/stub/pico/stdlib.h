/*
 * Host stub of pico/stdlib.h.
 *
 * Only the calls the UI sources make are provided; the rest of the SDK is not
 * needed on the host. sleep_*() live in pico/time.h and move the virtual clock.
 */

#ifndef PICO_STDLIB_H
#define PICO_STDLIB_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "pico/time.h"
#include "pico/types.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline void stdio_init_all(void) {
}

static inline void stdio_flush(void) {
}

static inline void tight_loop_contents(void) {
}

static inline void setup_default_uart(void) {
}

#ifdef __cplusplus
}
#endif

#endif /* PICO_STDLIB_H */
