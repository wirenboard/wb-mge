#pragma once

#include <stddef.h>
#include <stdint.h>

/* Deterministic stand-in for the hardware RNG: returns the values queued with
 * mock_esp_random_push(), then falls back to an incrementing counter. */
uint32_t esp_random(void);

/* Fills the buffer four bytes at a time from esp_random(), little-endian. */
void esp_fill_random(void *buf, size_t len);

void mock_esp_random_reset(void);
void mock_esp_random_push(uint32_t value);
