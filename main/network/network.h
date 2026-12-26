#pragma once

#include "esp_err.h"
#include "esp_wifi.h"


esp_err_t network_init(void);

// Settings that network_commit_*_settings() took from NVS, for network_apply_*_settings() to put on the
// interface. The two steps are apart so that a caller can record new settings as the ones in force at once,
// for the next settings write to compare against, and restart the interface later.
typedef struct network_eth_apply network_eth_apply_t;
typedef struct network_wifi_apply network_wifi_apply_t;

bool network_check_eth_settings_changed(void);
// Take the Ethernet settings in NVS as the ones in force and hand them out in *apply, allocated; the caller
// passes them to network_apply_eth_settings(). *apply is NULL on an error.
esp_err_t network_commit_eth_settings(network_eth_apply_t **apply);
// Put committed Ethernet settings on the interface, then free them. The interface loses its IP address on
// the way, and every TCP connection over it is aborted.
esp_err_t network_apply_eth_settings(network_eth_apply_t *apply);

bool network_wifi_settings_applicable(void);
bool network_check_wifi_settings_changed(void);
// The same pair for Wi-Fi. *apply is also NULL, with ESP_OK, when the radio is not up in this boot: the
// settings stay in NVS for the next boot. Applying restarts the access point and the station, dropping their
// clients' connections. Settings the radio refuses count as changed at the next check, so the next settings
// write tries them again.
esp_err_t network_commit_wifi_settings(network_wifi_apply_t **apply);
esp_err_t network_apply_wifi_settings(network_wifi_apply_t *apply);

bool network_check_mdns_settings_changed(void);
esp_err_t network_update_mdns_settings(void);

wifi_mode_t network_get_wifi_mode(void);

#ifdef __unittest_env__
// Drop the cached network settings, so each test starts from a cold boot.
void network_test_reset(void);
#endif /* __unittest_env__ */
