#include "setting_items.h"
#include <string.h>

/* Credentials auth.c authorizes against. */
static char mock_login[SETTING_ITEM_MAX_STR_LEN] = "admin";
static char mock_pass[SETTING_ITEM_MAX_STR_LEN] = "wirenboard";

/* When set, the storage cannot be read (NVS read error). */
bool mock_setting_items_read_should_fail = false;

/* Moves on every change of the password, as the real one does on a write. */
static uint32_t mock_pass_generation = 0;
static int mock_pass_reads = 0;

static const char *mock_default_value(const char *key)
{
    if (strcmp(key, KEY_PASS) == 0) {
        return "";          // the factory state: no password
    }
    return "admin";
}

esp_err_t setting_items_read_stored(const char *key, char *value)
{
    if (strcmp(key, KEY_PASS) == 0) {
        mock_pass_reads++;
    }
    if (mock_setting_items_read_should_fail) {
        value[0] = '\0';
        return ESP_FAIL;
    }
    if (strcmp(key, KEY_LOGIN) == 0) {
        strncpy(value, mock_login, SETTING_ITEM_MAX_STR_LEN - 1);
        return ESP_OK;
    }
    if (strcmp(key, KEY_PASS) == 0) {
        strncpy(value, mock_pass, SETTING_ITEM_MAX_STR_LEN - 1);
        return ESP_OK;
    }
    return ESP_ERR_NOT_FOUND;
}

/* As the real one: a storage that cannot be read gives the default value, and no error. */
esp_err_t setting_items_read(const char *key, char *value)
{
    esp_err_t result = setting_items_read_stored(key, value);
    if (result == ESP_FAIL) {
        strncpy(value, mock_default_value(key), SETTING_ITEM_MAX_STR_LEN - 1);
        return ESP_OK;
    }
    return result;
}

uint32_t setting_items_generation(const char *key)
{
    if (strcmp(key, KEY_PASS) == 0) {
        return mock_pass_generation;
    }
    return 0;
}

int mock_setting_items_pass_reads(void)
{
    return mock_pass_reads;
}

void mock_setting_items_set_pass(const char *pass)
{
    strncpy(mock_pass, pass, sizeof(mock_pass) - 1);
    mock_pass_generation++;
}

void mock_setting_items_reset(void)
{
    mock_setting_items_read_should_fail = false;
    strncpy(mock_login, "admin", sizeof(mock_login) - 1);
    strncpy(mock_pass, "wirenboard", sizeof(mock_pass) - 1);
    mock_pass_generation++;
    mock_pass_reads = 0;
}
