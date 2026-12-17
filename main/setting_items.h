#pragma once

#include <esp_err.h>
#include <stdbool.h>
#include <stdint.h>

#define SETTING_ITEM_MAX_STR_LEN            64          // WPA2 passwords can be up to 63 characters + null terminator

// Keys for storing settings
#define KEY_HOSTNAME                "hostname"
#define KEY_WEB_PORT                "web_port"
// Names besides its own that the web server answers to (main/host_check.h), separated by commas
// and/or spaces.
#define KEY_ALLOWED_HOSTS           "allowed_hosts"
#define KEY_LOGIN                   "login"
#define KEY_PASS                    "pass"

#define KEY_BAUDRATE1               "baudrate_1"
#define KEY_STOPBITS1               "stopbits_1"
#define KEY_PARITY1                 "parity_1"
#define KEY_DATABITS1               "databits_1"

#define KEY_BAUDRATE2               "baudrate_2"
#define KEY_STOPBITS2               "stopbits_2"
#define KEY_PARITY2                 "parity_2"
#define KEY_DATABITS2               "databits_2"

#define KEY_ETH_IP_STATIC           "eth_ip_static"
#define KEY_ETH_MASK_STATIC         "eth_mask_static"
#define KEY_ETH_GW_STATIC           "eth_gw_static"
#define KEY_ETH_DHCPC               "eth_dhcpc"

#define KEY_WIFI_PERM_DISABLE       "wifi_perm_dis"
#define KEY_WIFI_MODE               "wifi_mode"
#define KEY_WIFI_AUTH_AP            "ap_auth"
#define KEY_WIFI_AUTH_STA           "sta_auth"
#define KEY_AP_IP_STATIC            "ap_ip_static"
#define KEY_AP_MASK_STATIC          "ap_mask_static"
#define KEY_AP_GW_STATIC            "ap_gw_static"
#define KEY_AP_SSID                 "ap_ssid"
#define KEY_AP_PASS                 "ap_pass"
#define KEY_STA_SSID                "sta_ssid"
#define KEY_STA_PASS                "sta_pass"
#define KEY_STA_DHCPC               "sta_dhcpc"
#define KEY_STA_IP_STATIC           "sta_ip_static"
#define KEY_STA_MASK_STATIC         "sta_mask_static"
#define KEY_STA_GW_STATIC           "sta_gw_static"

#define KEY_BRIDGE_MODE1            "bridge_mode_1"
#define KEY_BRIDGE_PORT1            "bridge_port_1"
#define KEY_BRIDGE_IP1              "bridge_ip_1"
#define KEY_BRIDGE_MB1              "bridge_modbus_1"
#define KEY_BRIDGE_MODE2            "bridge_mode_2"
#define KEY_BRIDGE_PORT2            "bridge_port_2"
#define KEY_BRIDGE_IP2              "bridge_ip_2"
#define KEY_BRIDGE_MB2              "bridge_modbus_2"

#define KEY_485_VOUT                "vout"
#define KEY_485_TERM_1              "485_term_1"
#define KEY_485_TERM_2              "485_term_2"
#define KEY_485_FAIL_SAFE_1         "485_fail_safe_1"
#define KEY_485_FAIL_SAFE_2         "485_fail_safe_2"
#define KEY_485_TX_DISABLED_1       "485_tx_dis_1"
#define KEY_485_TX_DISABLED_2       "485_tx_dis_2"

// Enable MIO on RS485-2
#define KEY_IO_BUS_ENABLED          "io_bus"

// WiFi modes
#define WIFI_MODE_AP_STR            "ap"
#define WIFI_MODE_STA_STR           "sta"
#define WIFI_MODE_APSTA_STR         "apsta"
#define WIFI_MODE_NONE_STR          "none"

// Wifi auth
#define WIFI_AUTH_OPEN_STR          "open"
#define WIFI_AUTH_WPA2_PSK_STR      "wpa2_psk"
#define WIFI_AUTH_WPA3_PSK_STR      "wpa3_psk"

// Where the stored access point password comes from
#define AP_PASS_SOURCE_EFUSE_STR    "efuse"     // the factory one from eFuse, printed on the label
#define AP_PASS_SOURCE_MAC_STR      "mac"       // the one derived from the MAC on devices without it
#define AP_PASS_SOURCE_USER_STR     "user"      // any other, the empty one of an open network too

// UART stop bits
#define UART_STOP_BITS_1_STR        "1"
#define UART_STOP_BITS_1_5_STR      "1.5"
#define UART_STOP_BITS_2_STR        "2"

// UART data bits
#define UART_DATA_5_BITS_STR        "5"
#define UART_DATA_6_BITS_STR        "6"
#define UART_DATA_7_BITS_STR        "7"
#define UART_DATA_8_BITS_STR        "8"

// UART parity
#define UART_PARITY_DISABLE_STR     "none"
#define UART_PARITY_EVEN_STR        "even"
#define UART_PARITY_ODD_STR         "odd"

// Bridge modes
#define BRIDGE_MODE_SERVER_STR      "server"
#define BRIDGE_MODE_CLIENT_STR      "client"

// Port manager mode keys (per-port NVS keys)
#define KEY_PORT_MODE1              "port_mode_1"
#define KEY_PORT_MODE2              "port_mode_2"

// Per-port cache overlay enable keys (persisted, orthogonal to transport mode)
#define KEY_CACHE_EN_1              "cache_en_1"
#define KEY_CACHE_EN_2              "cache_en_2"

// Cache Modbus TCP server port NVS key (max 15 chars for ESP32 NVS)
#define KEY_CACHE_MODBUS_PORT               "cache_mb_port"
// Cache Modbus TCP server enable/disable NVS key (max 15 chars for ESP32 NVS)
#define KEY_CACHE_MODBUS_SERVER_ENABLED     "cache_mb_srv_en"
// Cache value timeout in seconds NVS key (max 15 chars for ESP32 NVS)
#define KEY_CACHE_VALUE_TIMEOUT_S           "cache_val_tout"

// Firmware update channel NVS key (max 15 chars for ESP32 NVS)
#define KEY_UPDATE_CHANNEL                  "upd_channel"

// Port manager mode string values (transport-only)
#define PORT_MODE_DISABLED_STR      "disabled"
#define PORT_MODE_TCP_BRIDGE_STR    "tcp_bridge"
#define PORT_MODE_PASSIVE_STR       "passive"
#define PORT_MODE_REPEATER_STR      "repeater"

// Firmware update channel string values. These names are used verbatim as lookup
// keys in the wb-releases manifest, so they must not be renamed.
#define UPDATE_CHANNEL_STABLE_STR   "stable"
#define UPDATE_CHANNEL_TESTING_STR  "testing"

// Setting types - used for type checking and JSON mapping
typedef enum {
    SETTING_ITEM_TYPE_STRING,
    SETTING_ITEM_TYPE_BOOL,
    SETTING_ITEM_TYPE_INT,
    SETTING_ITEM_TYPE_INVALID
} setting_item_type_t;

// Storage interface for dependency injection (mainly for testing)
typedef struct {
    bool (*has_key)(const char* key);
    esp_err_t (*write_str)(const char* key, const char* value);
    esp_err_t (*read_str)(const char* key, char* value);
    // Optional: remove a key from storage. May be NULL for backends that cannot erase.
    esp_err_t (*erase_key)(const char* key);
} setting_storage_iface_t;

// Core functions
esp_err_t setting_items_init(void);
esp_err_t setting_items_init_with_storage(const setting_storage_iface_t *storage_iface);
esp_err_t setting_items_save(const char *key, const char *value);
esp_err_t setting_items_read(const char *key, char *value);

// As setting_items_read(), but a failed read of the storage comes back as its error, with value
// empty, and not as the default value; a setting never written still reads as its default. For a
// reader to whom the default is the wrong answer: the web password, whose default is none.
esp_err_t setting_items_read_stored(const char *key, char *value);

// Convenience wrapper functions for common types
bool setting_items_read_bool(const char *key);
int setting_items_read_int(const char *key);

esp_err_t setting_items_save_bool(const char *key, bool value);
esp_err_t setting_items_save_int(const char *key, int value);
esp_err_t setting_items_set_defaults(bool only_uninitialized);

// One-time legacy migration: derive port_mode_N from a pre-existing bridge_mode_N
// (old single-axis firmware) when port_mode_N is absent. Idempotent and best-effort
// per port. Must run after the storage interface is set and BEFORE set_defaults().
esp_err_t setting_items_migrate_port_mode(void);

// Iterator functions for all settings
size_t setting_items_get_count(void);
const char *setting_items_get_key_at(size_t index);

// Get default value for specified key from setting_items array
const char *setting_items_get_default_value(const char *key);

// Type introspection functions
setting_item_type_t setting_items_get_type(const char *key);
const char *setting_items_type_to_string(setting_item_type_t type);

// Where the access point password in use comes from: one of AP_PASS_SOURCE_*_STR, or NULL before
// setting_items_init(). The production test checks with it that a device uses the password from eFuse.
const char *setting_items_ap_pass_source(void);

// Whether the setting holds a secret (a password): its value is never written to the log and never
// given back by GET /settings.
bool setting_items_is_secret(const char *key);

// The value to write to the log for this setting: "[HIDDEN]" for a secret, the value itself otherwise.
const char *setting_items_value_for_log(const char *key, const char *value);

// Moves after every write of this setting to the storage and never on a read; 0 for an unknown key. A
// reader that keeps a copy of a setting, because reading the storage is slow, reads it again only once
// this number has moved.
uint32_t setting_items_generation(const char *key);

// Validate a setting value without writing to NVS.
// Returns ESP_OK if valid (or no validator), ESP_ERR_INVALID_ARG if validation fails,
// ESP_ERR_NOT_FOUND if the key is unknown.
esp_err_t setting_items_validate(const char *key, const char *value);
