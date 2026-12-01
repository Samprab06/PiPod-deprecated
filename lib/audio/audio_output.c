#include "audio_output.h"
#include PIPOD_PINS_HEADER
#include "pico/stdlib.h"
#include <stdio.h>
static volatile bool edge;
static bool candidate, initialized;
static uint64_t changed_at, poll_at;
static tlv_output_t current = TLV_OUT_SPEAKER;
static void gpio_irq(uint gpio, uint32_t events) {
    (void)events;
    if (gpio == PIPOD_PIN_DAC_INT) edge = true;
}
void audio_output_init(void) {
    gpio_init(PIPOD_PIN_DAC_INT); gpio_set_dir(PIPOD_PIN_DAC_INT,GPIO_IN);
    gpio_set_irq_enabled_with_callback(PIPOD_PIN_DAC_INT,
        GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true, gpio_irq);
    edge = true;
    printf("[audio] output: speaker\n");
}
void audio_output_update(void) {
    uint64_t now = time_us_64();
    tlv_service();
    bool pending = initialized && candidate != (current == TLV_OUT_HEADPHONES);
    if (!edge && now-poll_at < (pending ? 20000u : 250000u)) return;
    edge = false; poll_at = now;
    bool hp;
    if (!tlv_headphones_present(&hp)) return;
    if (!initialized || candidate != hp) {
        candidate = hp; changed_at = now; initialized = true;
    }
    tlv_output_t desired = hp ? TLV_OUT_HEADPHONES : TLV_OUT_SPEAKER;
    if (now-changed_at >= 150000 && desired != current && tlv_set_output(desired)) {
        current = desired;
        printf("[audio] output: %s\n", hp ? "headphones" : "speaker");
    }
}
tlv_output_t audio_output_current(void) { return current; }
