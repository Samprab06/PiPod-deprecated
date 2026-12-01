/*
 * Host stub of pico/critical_section.h.
 *
 * The simulator is single-threaded, so a critical section is just a nesting
 * counter. Keeping the counter makes it obvious in a debugger whether a
 * enter/exit pair was balanced.
 */

#ifndef PICO_CRITICAL_SECTION_H
#define PICO_CRITICAL_SECTION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t depth; /**< Nesting depth; 0 when not inside a section. */
} critical_section_t;

static inline void critical_section_init(critical_section_t *cs) {
    if (cs != NULL) {
        cs->depth = 0;
    }
}

static inline void critical_section_enter_blocking(critical_section_t *cs) {
    if (cs != NULL) {
        cs->depth++;
    }
}

static inline void critical_section_exit(critical_section_t *cs) {
    if (cs != NULL && cs->depth > 0) {
        cs->depth--;
    }
}

#ifdef __cplusplus
}
#endif

#endif /* PICO_CRITICAL_SECTION_H */
