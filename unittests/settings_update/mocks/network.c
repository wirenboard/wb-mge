#include "network.h"
// The restart must wait for the last reply to leave, so the mock records how many delays it had seen.
#include "freertos/task.h"

// settings_update only passes these around; the mock hands out one static object of each.
struct network_eth_apply {
    int unused;
};

struct network_wifi_apply {
    int unused;
};

static network_eth_apply_t mock_eth_apply;
static network_wifi_apply_t mock_wifi_apply;

int mock_network_update_mdns_settings_called = 0;
esp_err_t mock_network_update_mdns_settings_return_value = ESP_OK;

int mock_network_check_mdns_settings_changed_called = 0;
bool mock_network_check_mdns_settings_changed_return_value = false;

int mock_network_commit_eth_settings_called = 0;
esp_err_t mock_network_commit_eth_settings_return_value = ESP_OK;

int mock_network_apply_eth_settings_called = 0;
esp_err_t mock_network_apply_eth_settings_return_value = ESP_OK;

int mock_network_check_eth_settings_changed_called = 0;
bool mock_network_check_eth_settings_changed_return_value = false;

int mock_network_eth_nvs_generation = 0;
int mock_network_eth_current_generation = 0;
int mock_network_delays_before_eth_apply = -1;

int mock_network_commit_wifi_settings_called = 0;
esp_err_t mock_network_commit_wifi_settings_return_value = ESP_OK;

int mock_network_apply_wifi_settings_called = 0;
esp_err_t mock_network_apply_wifi_settings_return_value = ESP_OK;

int mock_network_check_wifi_settings_changed_called = 0;
bool mock_network_check_wifi_settings_changed_return_value = false;

int mock_network_delays_before_wifi_apply = -1;

esp_err_t network_update_mdns_settings(void)
{
    mock_network_update_mdns_settings_called++;
    return mock_network_update_mdns_settings_return_value;
}

bool network_check_mdns_settings_changed(void)
{
    mock_network_check_mdns_settings_changed_called++;
    return mock_network_check_mdns_settings_changed_return_value;
}

esp_err_t network_commit_eth_settings(network_eth_apply_t **apply)
{
    mock_network_commit_eth_settings_called++;
    if (mock_network_commit_eth_settings_return_value != ESP_OK) {
        *apply = NULL;
        return mock_network_commit_eth_settings_return_value;
    }
    mock_network_eth_current_generation = mock_network_eth_nvs_generation;
    *apply = &mock_eth_apply;
    return ESP_OK;
}

esp_err_t network_apply_eth_settings(network_eth_apply_t *apply)
{
    TEST_ASSERT_EQUAL_PTR_MESSAGE(&mock_eth_apply, apply, "Ethernet must be applied with what the commit handed out");
    mock_network_delays_before_eth_apply = mock_vTaskDelay_data.called;
    mock_network_apply_eth_settings_called++;
    return mock_network_apply_eth_settings_return_value;
}

bool network_check_eth_settings_changed(void)
{
    mock_network_check_eth_settings_changed_called++;
    return mock_network_check_eth_settings_changed_return_value ||
           (mock_network_eth_nvs_generation != mock_network_eth_current_generation);
}

esp_err_t network_commit_wifi_settings(network_wifi_apply_t **apply)
{
    mock_network_commit_wifi_settings_called++;
    if (mock_network_commit_wifi_settings_return_value != ESP_OK) {
        *apply = NULL;
        return mock_network_commit_wifi_settings_return_value;
    }
    *apply = &mock_wifi_apply;
    return ESP_OK;
}

esp_err_t network_apply_wifi_settings(network_wifi_apply_t *apply)
{
    TEST_ASSERT_EQUAL_PTR_MESSAGE(&mock_wifi_apply, apply, "Wi-Fi must be applied with what the commit handed out");
    mock_network_delays_before_wifi_apply = mock_vTaskDelay_data.called;
    mock_network_apply_wifi_settings_called++;
    return mock_network_apply_wifi_settings_return_value;
}

bool network_check_wifi_settings_changed(void)
{
    mock_network_check_wifi_settings_changed_called++;
    return mock_network_check_wifi_settings_changed_return_value;
}

void mock_network_reset(void)
{
    mock_network_update_mdns_settings_called = 0;
    mock_network_update_mdns_settings_return_value = ESP_OK;

    mock_network_check_mdns_settings_changed_called = 0;
    mock_network_check_mdns_settings_changed_return_value = false;

    mock_network_commit_eth_settings_called = 0;
    mock_network_commit_eth_settings_return_value = ESP_OK;

    mock_network_apply_eth_settings_called = 0;
    mock_network_apply_eth_settings_return_value = ESP_OK;

    mock_network_check_eth_settings_changed_called = 0;
    mock_network_check_eth_settings_changed_return_value = false;

    mock_network_eth_nvs_generation = 0;
    mock_network_eth_current_generation = 0;
    mock_network_delays_before_eth_apply = -1;

    mock_network_commit_wifi_settings_called = 0;
    mock_network_commit_wifi_settings_return_value = ESP_OK;

    mock_network_apply_wifi_settings_called = 0;
    mock_network_apply_wifi_settings_return_value = ESP_OK;

    mock_network_check_wifi_settings_changed_called = 0;
    mock_network_check_wifi_settings_changed_return_value = false;

    mock_network_delays_before_wifi_apply = -1;
}
