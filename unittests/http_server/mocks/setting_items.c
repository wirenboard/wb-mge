#include "esp_http_server.h"
#include "setting_items.h"
#include <string.h>

static int mock_web_port = WEB_PORT_DEFAULT;
static char mock_hostname[SETTING_ITEM_MAX_STR_LEN] = "WB-MGE-TEST";
static char mock_allowed_hosts[SETTING_ITEM_MAX_STR_LEN] = "";

esp_err_t setting_items_read(const char *key, char *value)
{
    const char *source = NULL;
    if (strcmp(key, KEY_HOSTNAME) == 0) {
        source = mock_hostname;
    } else if (strcmp(key, KEY_ALLOWED_HOSTS) == 0) {
        source = mock_allowed_hosts;
    } else {
        return ESP_FAIL;
    }
    strncpy(value, source, SETTING_ITEM_MAX_STR_LEN - 1);
    value[SETTING_ITEM_MAX_STR_LEN - 1] = '\0';
    return ESP_OK;
}

void mock_setting_items_set_allowed_hosts(const char *value)
{
    strncpy(mock_allowed_hosts, value, sizeof(mock_allowed_hosts) - 1);
    mock_allowed_hosts[sizeof(mock_allowed_hosts) - 1] = '\0';
}

int setting_items_read_int(const char *key)
{
    if (strcmp(key, KEY_WEB_PORT) == 0) {
        return mock_web_port;
    }
    return 0;
}

void mock_setting_items_set_web_port(int port)
{
    mock_web_port = port;
}
