/*
 * Host stub of pico/util/queue.h: a tiny fixed-capacity ring buffer.
 *
 * Like the SDK queue it copies whole elements, is lock-free from the caller's
 * point of view (the real one is spin-locked; the simulator is single-threaded)
 * and reports false instead of blocking when full or empty. The backing store is
 * allocated by queue_init(), matching the SDK's contract that a queue_t must be
 * initialised before use.
 */

#ifndef PICO_UTIL_QUEUE_H
#define PICO_UTIL_QUEUE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t *data;        /**< element_count * element_size bytes. */
    size_t element_size;  /**< Bytes per element. */
    size_t element_count; /**< Ring capacity in elements. */
    size_t count;         /**< Elements currently stored. */
    size_t read_index;    /**< Head (oldest element). */
    size_t write_index;   /**< Tail (next free slot). */
} queue_t;

/** Initialise a queue holding @p element_count elements of @p element_size bytes. */
bool queue_init(queue_t *q, size_t element_size, size_t element_count);

/** Release the backing store and clear the queue. */
void queue_free(queue_t *q);

/** Append one element; false when the queue is full. */
bool queue_try_add(queue_t *q, const void *data);

/** Pop the oldest element; false when the queue is empty. */
bool queue_try_remove(queue_t *q, void *data);

/** True when no element is stored. */
bool queue_is_empty(queue_t *q);

/** True when no free slot remains. */
bool queue_is_full(queue_t *q);

/** Number of stored elements. */
size_t queue_get_level(queue_t *q);

#ifdef __cplusplus
}
#endif

#endif /* PICO_UTIL_QUEUE_H */
