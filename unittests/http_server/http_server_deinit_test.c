#include "unity.h"
#include "console_log.h"

#include "array_size.h"
#include "esp_http_server.h"
#include "http_server.h"
#include "setting_items.h"

#include <string.h>

#define WEB_PORT                            8080

void mock_setting_items_set_web_port(int port);

void setUp(void)
{
    esp_http_server_init();
    mock_handlers_reset();
}

void tearDown(void)
{

}

void test_http_server_deinit_not_initialized(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server deinitialization when HTTP server is not initialized");
    LOG_MESSAGE();

    esp_err_t result = http_server_deinit();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server deinitialization should return ESP_OK when HTTP server is not initialized"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        0,
        mock_httpd_stop_call_count,
        "httpd_stop() should not be called when HTTP server is not initialized"
    );
}

void test_http_server_deinit_success(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server deinitialization in normal conditions");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);
    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server initialization should succeed"
    );

    result = http_server_deinit();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server deinitialization should return ESP_OK"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_httpd_stop_call_count,
        "httpd_stop() must be called once"
    );

    TEST_ASSERT_EQUAL_PTR_MESSAGE(
        mock_server_handle,
        mock_captured_httpd_stop_handle,
        "Handle used in httpd_stop() call must be equal to the handle of initialized HTTP server"
    );
}

void test_http_server_deinit_fail(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server deinitialization when httpd_stop() fails");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);
    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server initialization should succeed"
    );

    mock_httpd_stop_return_value = ESP_ERR_INVALID_STATE;
    result = http_server_deinit();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_ERR_INVALID_STATE,
        result,
        "HTTP server deinitialization should return the same error code that returns httpd_stop()"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_httpd_stop_call_count,
        "httpd_stop() must be called once"
    );

    TEST_ASSERT_EQUAL_PTR_MESSAGE(
        mock_server_handle,
        mock_captured_httpd_stop_handle,
        "Handle used in httpd_stop() call must be equal to the handle of initialized HTTP server"
    );
}

static void queued_work(void *arg)
{
    (void)arg;
}

// The settings update task restarts Ethernet itself when the server refuses the work, so a stopped
// server has to refuse it rather than hand it to a freed handle.
void test_http_server_queue_work_only_while_running(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server work queue follows the server lifecycle");
    LOG_MESSAGE();

    int arg = 0;

    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_ERR_INVALID_STATE, http_server_queue_work(queued_work, &arg),
        "a server that is not running must refuse the work");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_httpd_queue_work_call_count,
        "httpd_queue_work() must not be called without a running server");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, http_server_init(), "HTTP server initialization should succeed");

    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, http_server_queue_work(queued_work, &arg),
        "a running server must take the work");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_server_handle, mock_captured_queue_work_handle,
        "the work must go to the running server");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(queued_work, mock_captured_queue_work_fn, "the work function must be passed on");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(&arg, mock_captured_queue_work_arg, "the work argument must be passed on");

    mock_httpd_queue_work_return_value = ESP_FAIL;
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_FAIL, http_server_queue_work(queued_work, &arg),
        "a failure of httpd_queue_work() must reach the caller");

    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, http_server_deinit(), "HTTP server deinitialization should succeed");
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_ERR_INVALID_STATE, http_server_queue_work(queued_work, &arg),
        "a stopped server must refuse the work");
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, mock_httpd_queue_work_call_count,
        "httpd_queue_work() must not be called after the server has stopped");
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_http_server_deinit_not_initialized);
    RUN_TEST(test_http_server_deinit_success);
    RUN_TEST(test_http_server_deinit_fail);
    RUN_TEST(test_http_server_queue_work_only_while_running);

    return UNITY_END();
}
