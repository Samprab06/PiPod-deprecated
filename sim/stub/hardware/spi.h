/*
 * Host stub of hardware/spi.h.
 *
 * lib/display/ili9341.h exposes `spi_inst_t *spi` in its runtime config, so the
 * host build only needs the type plus the `spi0` name to compile that header.
 * The simulator's ILI9341 driver stub never touches real SPI hardware.
 */

#ifndef HARDWARE_SPI_H
#define HARDWARE_SPI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "pico/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Fake SPI instance; the simulator only ever has one. */
typedef struct spi_inst {
    int unused;
} spi_inst_t;

extern spi_inst_t sim_spi0;

#define spi0 (&sim_spi0)

static inline uint spi_init(spi_inst_t *spi, uint baudrate) {
    (void)spi;
    return baudrate;
}

static inline uint spi_set_baudrate(spi_inst_t *spi, uint baudrate) {
    (void)spi;
    return baudrate;
}

static inline uint spi_get_baudrate(const spi_inst_t *spi) {
    (void)spi;
    return 0u;
}

static inline void spi_set_format(spi_inst_t *spi, uint data_bits, uint cpol, uint cpha,
                                  uint order) {
    (void)spi;
    (void)data_bits;
    (void)cpol;
    (void)cpha;
    (void)order;
}

static inline void spi_write_blocking(spi_inst_t *spi, const uint8_t *src, size_t len) {
    (void)spi;
    (void)src;
    (void)len;
}

static inline void spi_write16_blocking(spi_inst_t *spi, const uint16_t *src, size_t len) {
    (void)spi;
    (void)src;
    (void)len;
}

static inline bool spi_is_busy(const spi_inst_t *spi) {
    (void)spi;
    return false;
}

#ifdef __cplusplus
}
#endif

#endif /* HARDWARE_SPI_H */
