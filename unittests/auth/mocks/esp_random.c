#include "esp_random.h"
#include <string.h>

#define MOCK_RANDOM_QUEUE_LEN   8

static uint32_t queued[MOCK_RANDOM_QUEUE_LEN];
static int queued_count = 0;
static int queued_taken = 0;
static uint32_t counter = 0;

uint32_t esp_random(void)
{
    if (queued_taken < queued_count) {
        return queued[queued_taken++];
    }
    return ++counter;
}

void mock_esp_random_reset(void)
{
    queued_count = 0;
    queued_taken = 0;
    counter = 0;
}

void mock_esp_random_push(uint32_t value)
{
    if (queued_count < MOCK_RANDOM_QUEUE_LEN) {
        queued[queued_count++] = value;
    }
}

void esp_fill_random(void *buf, size_t len)
{
    uint8_t *out = buf;
    for (size_t i = 0; i < len; i += sizeof(uint32_t)) {
        uint32_t word = esp_random();
        size_t n = ((len - i) < sizeof(word)) ? (len - i) : sizeof(word);
        memcpy(&out[i], &word, n);
    }
}
