/*
 * Host stub of the Pico SDK base types (pico/types.h).
 *
 * The UI sources use the SDK's `uint` shorthand in public driver structs, so
 * the host build needs the same typedef. Everything else is plain C11.
 */

#ifndef PICO_TYPES_H
#define PICO_TYPES_H

#include <stdint.h>

typedef unsigned int uint;

#endif /* PICO_TYPES_H */
