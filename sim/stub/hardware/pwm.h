/*
 * Host stub of hardware/pwm.h: the backlight PWM is modelled by the ILI9341
 * stub's set_backlight(), so every PWM call here is a no-op.
 */

#ifndef HARDWARE_PWM_H
#define HARDWARE_PWM_H

#include <stdbool.h>
#include <stdint.h>

#include "pico/types.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline uint pwm_gpio_to_slice_num(uint gpio) {
    return gpio / 2u;
}

static inline uint pwm_gpio_to_channel(uint gpio) {
    return gpio % 2u;
}

static inline void pwm_set_wrap(uint slice_num, uint16_t wrap) {
    (void)slice_num;
    (void)wrap;
}

static inline void pwm_set_clkdiv(uint slice_num, float div) {
    (void)slice_num;
    (void)div;
}

static inline void pwm_set_gpio_level(uint gpio, uint16_t level) {
    (void)gpio;
    (void)level;
}

static inline void pwm_set_enabled(uint slice_num, bool enabled) {
    (void)slice_num;
    (void)enabled;
}

#ifdef __cplusplus
}
#endif

#endif /* HARDWARE_PWM_H */
