#include "esp_http_server.h"
#include "setting_items.h"
#include <string.h>

static int mock_web_port = WEB_PORT_DEFAULT;
static char mock_hostname[SETTING_ITEM_MAX_STR_LEN] = "WB-MGE-TEST";
static char mock_allowed_hosts[SETTING_ITEM_MAX_STR_LEN] = "";
static int mock_hostname_reads = 0;
static uint32_t mock_allowed_hosts_generation = 0;
static uint32_t mock_other_generation = 0;
static int mock_read_failures = 0;

esp_err_t setting_items_read_stored(const char *key, char *value)
{
    const char *source = NULL;
    if (strcmp(key, KEY_HOSTNAME) == 0) {
        mock_hostname_reads++;
        source = mock_hostname;
    } else if (strcmp(key, KEY_ALLOWED_HOSTS) == 0) {
        source = mock_allowed_hosts;
    } else {
        return ESP_FAIL;
    }
    if (mock_read_failures > 0) {
        mock_read_failures--;
        value[0] = '\0';
        return ESP_ERR_NO_MEM;
    }
    strncpy(value, source, SETTING_ITEM_MAX_STR_LEN - 1);
    value[SETTING_ITEM_MAX_STR_LEN - 1] = '\0';
    return ESP_OK;
}

esp_err_t setting_items_read(const char *key, char *value)
{
    return setting_items_read_stored(key, value);
}

// The next reads of the storage fail, as NVS does when it cannot open a handle.
void mock_setting_items_fail_next_reads(int count)
{
    mock_read_failures = count;
}

void mock_setting_items_set_allowed_hosts(const char *value)
{
    strncpy(mock_allowed_hosts, value, sizeof(mock_allowed_hosts) - 1);
    mock_allowed_hosts[sizeof(mock_allowed_hosts) - 1] = '\0';
    mock_allowed_hosts_generation++;                                        // a write moves its generation
}

void mock_setting_items_write_other(void)
{
    mock_other_generation++;
}

uint32_t setting_items_generation(const char *key)
{
    if (strcmp(key, KEY_ALLOWED_HOSTS) == 0) {
        return mock_allowed_hosts_generation;
    }
    if (strcmp(key, KEY_HOSTNAME) == 0) {
        return 0;
    }
    return mock_other_generation;
}

int mock_setting_items_hostname_reads(void)
{
    return mock_hostname_reads;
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
