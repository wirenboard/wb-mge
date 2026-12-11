#include "unity.h"
#include "console_log.h"

#include "nv_storage.h"
#include "nvs_mock.h"

#include <string.h>

// The namespace the Wi-Fi driver keeps its own copy of the access point and station settings in.
#define WIFI_DRIVER_NAMESPACE "nvs.net80211"

void setUp(void)
{
    mock_nvs_reset();
}

void tearDown(void)
{
}

// A factory reset must not leave the station password of the former network behind.
void test_wifi_driver_copy_is_erased(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test NVS - the Wi-Fi driver's copy is erased");
    LOG_MESSAGE();

    mock_nvs_add_namespace("storage");
    mock_nvs_add_namespace(WIFI_DRIVER_NAMESPACE);

    TEST_ASSERT_EQUAL(ESP_OK, nvs_erase_wifi_driver_config());

    TEST_ASSERT_EQUAL_INT(1, mock_nvs_erase_all_calls);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(WIFI_DRIVER_NAMESPACE, mock_nvs_erased_namespace,
        "only the driver's namespace is erased, never the settings");
    TEST_ASSERT_EQUAL_INT(1, mock_nvs_commit_calls);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_nvs_open_handles, "every handle is closed");
}

void test_wifi_driver_copy_that_was_never_stored_writes_nothing(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test NVS - no driver copy, no write to the flash");
    LOG_MESSAGE();

    mock_nvs_add_namespace("storage");

    TEST_ASSERT_EQUAL(ESP_OK, nvs_erase_wifi_driver_config());

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_nvs_readwrite_opens, "opening for writing would create the namespace");
    TEST_ASSERT_EQUAL_INT(0, mock_nvs_erase_all_calls);
    TEST_ASSERT_EQUAL_INT(0, mock_nvs_open_handles);
}

void test_wifi_driver_copy_erase_error_is_reported(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test NVS - an erase error is reported, the handle closed");
    LOG_MESSAGE();

    mock_nvs_add_namespace(WIFI_DRIVER_NAMESPACE);
    mock_nvs_erase_all_result = ESP_FAIL;

    TEST_ASSERT_EQUAL(ESP_FAIL, nvs_erase_wifi_driver_config());
    TEST_ASSERT_EQUAL_INT(0, mock_nvs_commit_calls);
    TEST_ASSERT_EQUAL_INT(0, mock_nvs_open_handles);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_wifi_driver_copy_is_erased);
    RUN_TEST(test_wifi_driver_copy_that_was_never_stored_writes_nothing);
    RUN_TEST(test_wifi_driver_copy_erase_error_is_reported);
    return UNITY_END();
}
