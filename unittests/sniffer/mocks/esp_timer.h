#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* Stub for esp_timer_get_time — returns 0 in unit test environment */
static inline int64_t esp_timer_get_time(void) { return 0; }

typedef void (*esp_timer_cb_t)(void *arg);
typedef struct esp_timer *esp_timer_handle_t;

typedef enum {
    ESP_TIMER_TASK,
} esp_timer_dispatch_t;

typedef struct {
    esp_timer_cb_t callback;
    void *arg;
    esp_timer_dispatch_t dispatch_method;
    const char *name;
    bool skip_unhandled_events;
} esp_timer_create_args_t;

/* A periodic timer never fires by itself here: a test calls mock_esp_timer_callback. */
esp_err_t esp_timer_create(const esp_timer_create_args_t *create_args, esp_timer_handle_t *out_handle);
esp_err_t esp_timer_start_periodic(esp_timer_handle_t timer, uint64_t period);
esp_err_t esp_timer_stop(esp_timer_handle_t timer);
esp_err_t esp_timer_delete(esp_timer_handle_t timer);

extern esp_timer_cb_t mock_esp_timer_callback;
extern uint64_t mock_esp_timer_period_us;
