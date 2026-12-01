/*
 * Host stub of pico/multicore.h.
 *
 * The simulator drives ui_task() from one thread, so launching a core only
 * records the entry point; nothing is executed on a second thread.
 */

#ifndef PICO_MULTICORE_H
#define PICO_MULTICORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Recorded core-1 entry point; the host sim never runs it. */
extern void (*sim_core1_entry)(void);

static inline void multicore_launch_core1(void (*entry)(void)) {
    sim_core1_entry = entry;
}

static inline void multicore_reset_core1(void) {
    sim_core1_entry = NULL;
}

static inline void multicore_fifo_push_blocking(uint32_t word) {
    (void)word;
}

static inline uint32_t multicore_fifo_pop_blocking(void) {
    return 0u;
}

static inline bool multicore_fifo_rvalid(void) {
    return false;
}

#ifdef __cplusplus
}
#endif

#endif /* PICO_MULTICORE_H */
