#include <stdbool.h>
#include <stddef.h>
#include "esp_timer.h"

#define MOCK_ESP_TIMER_HANDLE ((esp_timer_handle_t)0x7133)

esp_timer_cb_t mock_esp_timer_callback = NULL;
uint64_t mock_esp_timer_period_us = 0;

/* When set, esp_timer_create() fails as it does without memory for the timer. */
bool mock_esp_timer_create_should_fail = false;

esp_err_t esp_timer_create(const esp_timer_create_args_t *create_args, esp_timer_handle_t *out_handle)
{
    if (mock_esp_timer_create_should_fail) {
        return ESP_ERR_NO_MEM;
    }
    mock_esp_timer_callback = create_args->callback;
    *out_handle = MOCK_ESP_TIMER_HANDLE;
    return ESP_OK;
}

esp_err_t esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t period)
{
    (void)timer;
    mock_esp_timer_period_us = period;
    return ESP_OK;
}

esp_err_t esp_timer_stop(esp_timer_handle_t timer)
{
    (void)timer;
    return ESP_OK;
}

esp_err_t esp_timer_delete(esp_timer_handle_t timer)
{
    (void)timer;
    return ESP_OK;
}
