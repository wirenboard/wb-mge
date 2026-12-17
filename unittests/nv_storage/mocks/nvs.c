// NVS as nv_storage.c uses it: a set of namespaces that exist, and a record of what was done to them.
#include <string.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "nvs_mock.h"

#define MOCK_NVS_MAX_NAMESPACES 4
#define MOCK_NVS_NAME_LEN       16

static char namespaces[MOCK_NVS_MAX_NAMESPACES][MOCK_NVS_NAME_LEN];
static int namespace_count = 0;
static char open_namespace[MOCK_NVS_NAME_LEN];

int mock_nvs_readwrite_opens = 0;
int mock_nvs_erase_all_calls = 0;
int mock_nvs_commit_calls = 0;
int mock_nvs_open_handles = 0;
char mock_nvs_erased_namespace[MOCK_NVS_NAME_LEN];
esp_err_t mock_nvs_erase_all_result = ESP_OK;

void mock_nvs_reset(void)
{
    namespace_count = 0;
    mock_nvs_readwrite_opens = 0;
    mock_nvs_erase_all_calls = 0;
    mock_nvs_commit_calls = 0;
    mock_nvs_open_handles = 0;
    mock_nvs_erased_namespace[0] = '\0';
    mock_nvs_erase_all_result = ESP_OK;
}

void mock_nvs_add_namespace(const char *name)
{
    strncpy(namespaces[namespace_count], name, MOCK_NVS_NAME_LEN - 1);
    namespace_count++;
}

static bool namespace_exists(const char *name)
{
    for (int i = 0; i < namespace_count; i++) {
        if (strcmp(namespaces[i], name) == 0) {
            return true;
        }
    }
    return false;
}

esp_err_t nvs_open(const char *namespace_name, nvs_open_mode_t open_mode, nvs_handle_t *out_handle)
{
    if (open_mode == NVS_READWRITE) {
        mock_nvs_readwrite_opens++;
        if (!namespace_exists(namespace_name)) {
            mock_nvs_add_namespace(namespace_name);
        }
    } else if (!namespace_exists(namespace_name)) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    strncpy(open_namespace, namespace_name, MOCK_NVS_NAME_LEN - 1);
    mock_nvs_open_handles++;
    *out_handle = 1;
    return ESP_OK;
}

void nvs_close(nvs_handle_t handle)
{
    (void)handle;
    mock_nvs_open_handles--;
}

esp_err_t nvs_erase_all(nvs_handle_t handle)
{
    (void)handle;
    mock_nvs_erase_all_calls++;
    strncpy(mock_nvs_erased_namespace, open_namespace, MOCK_NVS_NAME_LEN - 1);
    return mock_nvs_erase_all_result;
}

esp_err_t nvs_commit(nvs_handle_t handle)
{
    (void)handle;
    mock_nvs_commit_calls++;
    return ESP_OK;
}

// The rest of nv_storage.c, not exercised here.
esp_err_t nvs_flash_init(void) { return ESP_OK; }
esp_err_t nvs_flash_erase(void) { return ESP_OK; }
esp_err_t nvs_get_stats(const char *part_name, nvs_stats_t *nvs_stats) { (void)part_name; (void)nvs_stats; return ESP_FAIL; }
esp_err_t nvs_set_str(nvs_handle_t handle, const char *key, const char *value) { (void)handle; (void)key; (void)value; return ESP_OK; }
esp_err_t nvs_get_str(nvs_handle_t handle, const char *key, char *out_value, size_t *length)
{
    (void)handle; (void)key; (void)out_value; (void)length;
    return ESP_ERR_NVS_NOT_FOUND;
}
esp_err_t nvs_erase_key(nvs_handle_t handle, const char *key) { (void)handle; (void)key; return ESP_OK; }

void _esp_error_check_failed(esp_err_t rc, const char *file, int line, const char *function, const char *expression)
{
    (void)rc; (void)file; (void)line; (void)function; (void)expression;
}
