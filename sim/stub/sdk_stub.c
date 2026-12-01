/*
 * Host implementations for the Pico SDK stubs that cannot live in a header:
 * the virtual clock, the queue ring buffer and the fake SPI instance.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hardware/spi.h"
#include "pico/multicore.h"
#include "pico/time.h"
#include "pico/util/queue.h"

/* ------------------------------------------------------------------------- */
/* Virtual clock                                                             */
/* ------------------------------------------------------------------------- */

static uint64_t s_time_us;

uint64_t sim_time_us(void) {
    return s_time_us;
}

void sim_time_advance_us(uint64_t delta_us) {
    s_time_us += delta_us;
}

/* ------------------------------------------------------------------------- */
/* Fake hardware instances                                                   */
/* ------------------------------------------------------------------------- */

spi_inst_t sim_spi0;
void (*sim_core1_entry)(void);

/* ------------------------------------------------------------------------- */
/* queue_t                                                                   */
/* ------------------------------------------------------------------------- */

bool queue_init(queue_t *q, size_t element_size, size_t element_count) {
    if (q == NULL || element_size == 0u || element_count == 0u) {
        return false;
    }
    memset(q, 0, sizeof *q);
    q->data = (uint8_t *)calloc(element_count, element_size);
    if (q->data == NULL) {
        return false;
    }
    q->element_size = element_size;
    q->element_count = element_count;
    q->count = 0u;
    q->read_index = 0u;
    q->write_index = 0u;
    return true;
}

void queue_free(queue_t *q) {
    if (q == NULL) {
        return;
    }
    free(q->data);
    memset(q, 0, sizeof *q);
}

bool queue_try_add(queue_t *q, const void *data) {
    if (q == NULL || q->data == NULL || data == NULL) {
        return false;
    }
    if (q->count >= q->element_count) {
        return false;
    }
    memcpy(q->data + q->write_index * q->element_size, data, q->element_size);
    q->write_index = (q->write_index + 1u) % q->element_count;
    q->count++;
    return true;
}

bool queue_try_remove(queue_t *q, void *data) {
    if (q == NULL || q->data == NULL || data == NULL) {
        return false;
    }
    if (q->count == 0u) {
        return false;
    }
    memcpy(data, q->data + q->read_index * q->element_size, q->element_size);
    q->read_index = (q->read_index + 1u) % q->element_count;
    q->count--;
    return true;
}

bool queue_is_empty(queue_t *q) {
    return (q == NULL) || (q->count == 0u);
}

bool queue_is_full(queue_t *q) {
    return (q != NULL) && (q->count >= q->element_count);
}

size_t queue_get_level(queue_t *q) {
    return (q == NULL) ? 0u : q->count;
}
