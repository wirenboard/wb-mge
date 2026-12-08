#include "unity.h"
#include "console_log.h"

#include "json_utils.h"

#include <string.h>

void mock_esp_http_server_reset(void);
const char *mock_esp_http_server_header(const char *field);
const char *mock_esp_http_server_type(void);
const char *mock_esp_http_server_status(void);
const char *mock_esp_http_server_body(void);

static httpd_req_t req;

void setUp(void)
{
    mock_esp_http_server_reset();
    memset(&req, 0, sizeof(req));
}

void tearDown(void)
{
}

// Answers carry settings and device state, some of them secret, so no browser or proxy cache may
// keep a copy of them.
void test_json_response_must_not_be_stored(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test json_utils - a JSON answer is sent with Cache-Control: no-store");
    LOG_MESSAGE();

    cJSON *response = cJSON_CreateObject();
    cJSON_AddStringToObject(response, "login", "admin");
    json_utils_send_response(&req, NULL, response);

    TEST_ASSERT_EQUAL_STRING("application/json", mock_esp_http_server_type());
    TEST_ASSERT_EQUAL_STRING("no-store", mock_esp_http_server_header("Cache-Control"));
    TEST_ASSERT_NOT_NULL(strstr(mock_esp_http_server_body(), "\"login\""));
}

void test_json_error_must_not_be_stored(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test json_utils - an error answer is not stored either");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, json_utils_send_error(&req, "Invalid settings value"));

    TEST_ASSERT_EQUAL_STRING("400 Bad Request", mock_esp_http_server_status());
    TEST_ASSERT_EQUAL_STRING("no-store", mock_esp_http_server_header("Cache-Control"));
    TEST_ASSERT_NOT_NULL(strstr(mock_esp_http_server_body(), "Invalid settings value"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_json_response_must_not_be_stored);
    RUN_TEST(test_json_error_must_not_be_stored);
    return UNITY_END();
}
