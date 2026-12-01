/*
 * Host stub of pico/time.h driven by the simulator's virtual clock.
 *
 * Time only moves when the simulator calls sim_time_advance_us(), so a scripted
 * scenario renders exactly the same frames on every run regardless of host
 * speed. sleep_*() advance the virtual clock instead of sleeping: the sim never
 * blocks, and ui_run() would still make progress if a scenario used it.
 */

#ifndef PICO_TIME_H
#define PICO_TIME_H

#include <stdbool.h>
#include <stdint.h>

#include "pico/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Absolute time in microseconds since the virtual boot. */
typedef uint64_t absolute_time_t;

/* --- simulator clock control (declared here for the SDK-facing side) ---- */

/** Current virtual time in microseconds. */
uint64_t sim_time_us(void);

/** Advance the virtual clock by @p delta_us microseconds. */
void sim_time_advance_us(uint64_t delta_us);

/* --- SDK-compatible time API ------------------------------------------- */

static inline uint32_t time_us_32(void) {
    return (uint32_t)sim_time_us();
}

static inline uint64_t time_us_64(void) {
    return sim_time_us();
}

static inline absolute_time_t get_absolute_time(void) {
    return (absolute_time_t)sim_time_us();
}

static inline int64_t absolute_time_diff_us(absolute_time_t from, absolute_time_t to) {
    return (int64_t)(to - from);
}

static inline absolute_time_t delayed_by_us(absolute_time_t t, uint64_t us) {
    return (absolute_time_t)(t + us);
}

static inline absolute_time_t delayed_by_ms(absolute_time_t t, uint32_t ms) {
    return (absolute_time_t)(t + (uint64_t)ms * 1000u);
}

static inline absolute_time_t make_timeout_time_us(uint64_t us) {
    return delayed_by_us(get_absolute_time(), us);
}

static inline absolute_time_t make_timeout_time_ms(uint32_t ms) {
    return delayed_by_ms(get_absolute_time(), ms);
}

static inline bool time_reached(absolute_time_t t) {
    return sim_time_us() >= (uint64_t)t;
}

static inline void sleep_until(absolute_time_t t) {
    const uint64_t now = sim_time_us();
    if ((uint64_t)t > now) {
        sim_time_advance_us((uint64_t)t - now);
    }
}

static inline void sleep_us(uint64_t us) {
    sim_time_advance_us(us);
}

static inline void sleep_ms(uint32_t ms) {
    sim_time_advance_us((uint64_t)ms * 1000u);
}

static inline void busy_wait_us_32(uint32_t us) {
    sim_time_advance_us((uint64_t)us);
}

static inline void busy_wait_us(uint64_t us) {
    sim_time_advance_us(us);
}

static inline void busy_wait_ms(uint32_t ms) {
    sim_time_advance_us((uint64_t)ms * 1000u);
}

static inline uint32_t to_ms_since_boot(absolute_time_t t) {
    return (uint32_t)((uint64_t)t / 1000u);
}

#ifdef __cplusplus
}
#endif

#endif /* PICO_TIME_H */
