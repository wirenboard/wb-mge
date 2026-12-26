#pragma once

#include <esp_err.h>
#include <stdbool.h>

#include "unity.h"

typedef struct network_eth_apply network_eth_apply_t;
typedef struct network_wifi_apply network_wifi_apply_t;

extern int mock_network_update_mdns_settings_called;
extern esp_err_t mock_network_update_mdns_settings_return_value;

extern int mock_network_check_mdns_settings_changed_called;
extern bool mock_network_check_mdns_settings_changed_return_value;

// A commit that fails hands out NULL, as the real one does.
extern int mock_network_commit_eth_settings_called;
extern esp_err_t mock_network_commit_eth_settings_return_value;

extern int mock_network_apply_eth_settings_called;
extern esp_err_t mock_network_apply_eth_settings_return_value;

extern int mock_network_check_eth_settings_changed_called;
extern bool mock_network_check_eth_settings_changed_return_value;

// The Ethernet settings the mock keeps, as generations: NVS holds the one a settings write left, the
// current one is what the last commit took from NVS. The check reports a change while they differ, as
// the real one compares NVS against the settings in force.
extern int mock_network_eth_nvs_generation;
extern int mock_network_eth_current_generation;

// How many vTaskDelay() calls had happened when the apply was called (-1 = it was not called).
extern int mock_network_delays_before_eth_apply;
extern int mock_network_delays_before_wifi_apply;

extern int mock_network_commit_wifi_settings_called;
extern esp_err_t mock_network_commit_wifi_settings_return_value;

extern int mock_network_apply_wifi_settings_called;
extern esp_err_t mock_network_apply_wifi_settings_return_value;

extern int mock_network_check_wifi_settings_changed_called;
extern bool mock_network_check_wifi_settings_changed_return_value;

void mock_network_reset(void);

esp_err_t network_update_mdns_settings(void);
bool network_check_mdns_settings_changed(void);
bool network_check_eth_settings_changed(void);
esp_err_t network_commit_eth_settings(network_eth_apply_t **apply);
esp_err_t network_apply_eth_settings(network_eth_apply_t *apply);
bool network_check_wifi_settings_changed(void);
esp_err_t network_commit_wifi_settings(network_wifi_apply_t **apply);
esp_err_t network_apply_wifi_settings(network_wifi_apply_t *apply);
