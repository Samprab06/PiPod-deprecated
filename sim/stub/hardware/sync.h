/*
 * Host stub of hardware/sync.h.
 *
 * Nothing runs concurrently in the simulator, so the spin lock API compiles to
 * plain loads/stores and interrupt masking returns a dummy status word.
 */

#ifndef HARDWARE_SYNC_H
#define HARDWARE_SYNC_H

#include <stdint.h>

#include "pico/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef volatile uint32_t spin_lock_t;

static inline uint32_t spin_lock_blocking(spin_lock_t *lock) {
    return *lock;
}

static inline void spin_unlock(spin_lock_t *lock, uint32_t saved) {
    *lock = saved;
}

static inline void spin_lock_unsafe_blocking(spin_lock_t *lock) {
    (*lock)++;
}

static inline void spin_unlock_unsafe(spin_lock_t *lock) {
    (*lock)--;
}

static inline uint32_t save_and_disable_interrupts(void) {
    return 0u;
}

static inline void restore_interrupts(uint32_t status) {
    (void)status;
}

static inline void __wfi(void) {
}

#ifdef __cplusplus
}
#endif

#endif /* HARDWARE_SYNC_H */
