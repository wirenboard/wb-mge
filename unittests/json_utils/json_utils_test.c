#include "unity.h"
#include "console_log.h"

#include "json_utils.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

void mock_esp_http_server_reset(void);
void mock_esp_http_server_set_request_body(const char *body);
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

// Receives the request with the log of json_utils.c, written to stderr, captured into log.
static cJSON *receive_json_capturing_the_log(char *log, size_t log_size)
{
    fflush(stderr);
    int saved_stderr = dup(STDERR_FILENO);
    FILE *capture = tmpfile();
    TEST_ASSERT_NOT_NULL(capture);
    dup2(fileno(capture), STDERR_FILENO);

    cJSON *json = json_utils_receive_json(&req);

    fflush(stderr);
    dup2(saved_stderr, STDERR_FILENO);
    close(saved_stderr);
    rewind(capture);
    size_t len = fread(log, 1, log_size - 1, capture);
    log[len] = '\0';
    fclose(capture);
    return json;
}

// A body that fails to parse is still what the client sent: the password of POST /auth or of
// POST /settings. The log, readable on the UART, gets its size only.
void test_unparsable_request_body_is_not_logged(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test json_utils - a body that fails to parse stays out of the log");
    LOG_MESSAGE();

    static const char body[] = "{\"login\":\"admin\",\"pass\":\"secret-in-the-body\"";
    mock_esp_http_server_set_request_body(body);
    req.content_len = sizeof(body) - 1;

    char log[1024];
    cJSON *json = receive_json_capturing_the_log(log, sizeof(log));

    TEST_ASSERT_NULL(json);
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(log, "Failed to parse JSON"), "the failure itself is still logged");
    TEST_ASSERT_NULL_MESSAGE(strstr(log, "secret-in-the-body"), "the body must not reach the log");
}

int main(void)
{
    // The log is silent by default; this suite reads what json_utils.c logs on errors.
    setenv("UT_LOG_LEVEL", "1", 1);

    UNITY_BEGIN();
    RUN_TEST(test_json_response_must_not_be_stored);
    RUN_TEST(test_json_error_must_not_be_stored);
    RUN_TEST(test_unparsable_request_body_is_not_logged);
    return UNITY_END();
}
