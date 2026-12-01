#pragma once
#include <cstdint>
#define ESP_OK 0
typedef struct esp_timer *esp_timer_handle_t;
typedef void (*esp_timer_cb_t)(void *arg);
struct esp_timer_create_args_t {
    esp_timer_cb_t callback;
    void *arg;
    int dispatch_method;
    const char *name;
    bool skip_unhandled_events;
};
int esp_timer_create(const esp_timer_create_args_t *args, esp_timer_handle_t *out);
int esp_timer_start_once(esp_timer_handle_t t, uint64_t us);
int esp_timer_stop(esp_timer_handle_t t);
