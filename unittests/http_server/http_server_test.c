#include "unity.h"
#include "console_log.h"

#include "array_size.h"
#include "esp_http_server.h"
#include "http_server.h"
#include "http_server_register.h"
#include "host_check.h"
#include "setting_items.h"

#include <string.h>

#define WEB_PORT                            8080

extern const uint8_t favicon_start[] asm("_binary_favicon_webp_start");
extern const uint8_t favicon_end[] asm("_binary_favicon_webp_end");

extern const uint8_t index_css_start[] asm("_binary_index_css_gz_start");
extern const uint8_t index_css_end[] asm("_binary_index_css_gz_end");

extern const uint8_t index_js_start[] asm("_binary_index_js_gz_start");
extern const uint8_t index_js_end[] asm("_binary_index_js_gz_end");

extern const uint8_t index_html_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_html_end[] asm("_binary_index_html_gz_end");

typedef struct {
    char uri[HTTPD_MAX_URI_LEN];
    enum http_method method;
} expected_uri_registry_entry_t;

void mock_setting_items_set_web_port(int port);
void mock_setting_items_set_allowed_hosts(const char *value);
int mock_setting_items_hostname_reads(void);
void mock_setting_items_fail_next_reads(int count);
extern int mock_sniffer_forget_server_called;
extern int mock_sniffer_forget_server_stops_before;
void mock_setting_items_write_other(void);

// Return the value recorded for a response header set during request handling,
// or NULL if the handler never set that header. Handlers may set multiple
// headers, so we scan the full recorded list rather than only the last one.
static const char* find_response_header(const char* field)
{
    for (int i = 0; i < mock_header_count; i++) {
        if (strcmp(mock_header_fields[i], field) == 0) {
            return mock_header_values[i];
        }
    }
    return NULL;
}

void setUp(void)
{
    esp_http_server_init();
    mock_handlers_reset();
    mock_setting_items_set_allowed_hosts("");
    mock_setting_items_fail_next_reads(0);
}

void tearDown(void)
{

}

// Test that HTTP server initialization uses the configured port and calls all required functions
void test_http_server_init_success(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server initialization - success case");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server initialization should succeed"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_wifi_scan_init_call_count,
        "wifi_scan_init should be called once"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_auth_init_call_count,
        "auth_init should be called once"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_httpd_start_call_count,
        "httpd_start should be called once"
    );

    TEST_ASSERT_EQUAL_UINT16_MESSAGE(
        WEB_PORT,
        mock_captured_config.server_port,
        "HTTP server should use configured port"
    );
}

// Test that port 0 falls back to the default port (80)
void test_http_server_init_default_port_fallback(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server initialization - default port fallback");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(0);

    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server initialization should succeed with default port"
    );

    TEST_ASSERT_EQUAL_UINT16_MESSAGE(
        WEB_PORT_DEFAULT,
        mock_captured_config.server_port,
        "HTTP server should use default port 80 when configured port is 0"
    );
}

// Test that HTTP server initialization fails when WiFi module initialization fails
void test_http_server_init_wifi_scan_failure(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server initialization - WiFi scan init failure");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);
    mock_wifi_scan_init_return_value = ESP_FAIL;

    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_FAIL,
        result,
        "HTTP server initialization should fail when WiFi scan init fails"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_wifi_scan_init_call_count,
        "wifi_scan_init should be called once"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        0,
        mock_httpd_start_call_count,
        "httpd_start should not be called when wifi_scan_init fails"
    );
}

// Test that HTTP server initialization fails when authentication module initialization fails
void test_http_server_init_auth_failure(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server initialization - auth init failure");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);
    mock_auth_init_return_value = ESP_FAIL;

    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_FAIL,
        result,
        "HTTP server initialization should fail when auth init fails"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_auth_init_call_count,
        "auth_init should be called once"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        0,
        mock_httpd_start_call_count,
        "httpd_start should not be called when auth_init fails"
    );
}

// Test that HTTP server initialization fails when httpd_start fails
void test_http_server_init_httpd_start_failure(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server initialization - httpd_start failure");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);
    mock_httpd_start_return_value = ESP_FAIL;

    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_FAIL,
        result,
        "HTTP server initialization should fail when httpd_start fails"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_wifi_scan_init_call_count,
        "wifi_scan_init should be called once"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_auth_init_call_count,
        "auth_init should be called once"
    );

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        1,
        mock_httpd_start_call_count,
        "httpd_start should be called once"
    );
}

// Test that HTTP server configuration parameters are set correctly during initialization
void test_http_server_config_parameters(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server configuration parameters");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(3000);

    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server initialization should succeed"
    );

    TEST_ASSERT_EQUAL_UINT16_MESSAGE(
        MAX_URI_HANDLERS,
        mock_captured_config.max_uri_handlers,
        "max_uri_handlers should be set to the default value"
    );

    TEST_ASSERT_EQUAL_MESSAGE(
        STACK_SIZE,
        mock_captured_config.stack_size,
        "stack_size should be set to the default value"
    );

    TEST_ASSERT_EQUAL_UINT16_MESSAGE(
        HTTP_SERVER_MAX_OPEN_SOCKETS,
        mock_captured_config.max_open_sockets,
        "max_open_sockets should be set to the default value"
    );

    TEST_ASSERT_EQUAL_UINT16_MESSAGE(
        3000,
        mock_captured_config.server_port,
        "server_port should be set to configured value"
    );

    TEST_ASSERT_EQUAL_UINT16_MESSAGE(
        HTTP_RECV_WAIT_TIMEOUT_S,
        mock_captured_config.recv_wait_timeout,
        "recv_wait_timeout must be set explicitly: the OTA stall limit is derived from it"
    );

    TEST_ASSERT_EQUAL_UINT16_MESSAGE(
        HTTP_SEND_WAIT_TIMEOUT_S,
        mock_captured_config.send_wait_timeout,
        "send_wait_timeout must be set explicitly: a client that stops reading must not hold the server"
    );

    TEST_ASSERT_TRUE_MESSAGE(
        mock_captured_config.lru_purge_enable,
        "with every slot taken, the least recently used session must make room for a new client"
    );
}

// Test URI handler registration during HTTP server initialization
void test_http_server_uri_handlers_registration(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server URI handlers registration");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        ESP_OK,
        result,
        "HTTP server initialization should succeed"
    );

    const expected_uri_registry_entry_t expected_uri_registry[] = {
        {"/auth",                           HTTP_POST},
        {"/session",                        HTTP_GET},
        {"/logout",                         HTTP_POST},
        {"/",                               HTTP_GET},
        {"/index.css",                      HTTP_GET},
        {"/index.js",                       HTTP_GET},
        {"/favicon.webp",                   HTTP_GET},
        {"/update",                         HTTP_POST},
        {"/info",                           HTTP_GET},
        {"/settings",                       HTTP_GET},
        {"/settings",                       HTTP_POST},
        {"/cmd",                            HTTP_POST},
        {"/wifi_scan/start",                HTTP_POST},
        {"/wifi_scan/results",              HTTP_GET},
        {"/ap_clients",                     HTTP_GET},
        {"/uptime",                         HTTP_GET},
        {"/wb_test",                        HTTP_GET},
        {"/wb_test",                        HTTP_POST},
        {"/hostname",                       HTTP_GET},
        {"/roboto-latin-wght-normal.woff2",        HTTP_GET},
        {"/roboto-cyrillic-wght-normal.woff2",     HTTP_GET},
        {"/roboto-cyrillic-ext-wght-normal.woff2", HTTP_GET}
    };

    size_t expected_count = ARRAY_SIZE(expected_uri_registry);

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        expected_count,
        mock_uri_registry_count,
        "All expected URI handlers should be registered"
    );

    for (size_t i = 0; i < expected_count; i++) {
        bool found = false;
        for (size_t j = 0; j < mock_uri_registry_count; j++) {
            if (strcmp(expected_uri_registry[i].uri, mock_uri_registry[j].uri) == 0) {
                if (expected_uri_registry[i].method == mock_uri_registry[j].method) {
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            char search_message[MESSAGE_BUFFER_SIZE];
            const char* method_name = get_method_as_string(expected_uri_registry[i].method);
            snprintf(search_message, sizeof(search_message),
                    "URI %s with method %s should be registered", expected_uri_registry[i].uri, method_name);
            TEST_FAIL_MESSAGE(search_message);
        }
    }
}

// Test port edge cases during HTTP server initialization
void test_http_server_port_edge_cases(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server port edge cases");
    LOG_MESSAGE();

    const int test_ports[] = {1, 80, 443, WEB_PORT, 65535};
    const size_t num_ports = ARRAY_SIZE(test_ports);

    for (size_t i = 0; i < num_ports; i++) {
        esp_http_server_init();

        mock_setting_items_set_web_port(test_ports[i]);

        esp_err_t result = http_server_init();

        TEST_ASSERT_EQUAL_INT_MESSAGE(
            ESP_OK,
            result,
            "HTTP server initialization should succeed for all valid ports"
        );

        TEST_ASSERT_EQUAL_UINT16_MESSAGE(
            test_ports[i],
            mock_captured_config.server_port,
            "HTTP server should use the configured port"
        );
    }
}

// Test multiple HTTP server initialization calls
void test_http_server_multiple_init_calls(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP server multiple initialization calls");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result1 = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result1, "First initialization should succeed");

    int first_call_count = mock_httpd_start_call_count;

    esp_err_t result2 = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result2, "Second initialization should succeed");

    TEST_ASSERT_EQUAL_INT_MESSAGE(
        first_call_count + 1,
        mock_httpd_start_call_count,
        "httpd_start should be called again on second init"
    );
}

// Test HTTP request simulation GET / -> index_html_get_handler
void test_http_request_index_html(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP request simulation - GET / → index_html_get_handler");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "HTTP server should initialize successfully");

    mock_simulate_http_request(HTTP_GET, "/");

    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_set_type_req,
                                 "httpd_resp_set_type should be called with correct req parameter");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_set_hdr_req,
                                 "httpd_resp_set_hdr should be called with correct req parameter");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_send_req,
                                 "httpd_resp_send should be called with correct req parameter");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_set_type_call_count,
                                 "httpd_resp_set_type should be called once");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("text/html", mock_last_content_type,
                                   "Content type should be set to text/html");

    const char *enc = find_response_header("Content-Encoding");
    TEST_ASSERT_NOT_NULL_MESSAGE(enc, "Content-Encoding header should be set");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("gzip", enc, "Content-Encoding should be gzip");

    const char *etag = find_response_header("ETag");
    TEST_ASSERT_NOT_NULL_MESSAGE(etag, "ETag header should be set on the 200 path");

    const char *cc = find_response_header("Cache-Control");
    TEST_ASSERT_NOT_NULL_MESSAGE(cc, "Cache-Control header should be set");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("no-cache", cc, "Cache-Control should be no-cache");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_send_call_count,
                                 "httpd_resp_send should be called once");
    TEST_ASSERT_EQUAL_PTR_MESSAGE((const char *)index_html_start, mock_last_send_buf,
                                 "httpd_resp_send should be called with index_html_start as buffer");
    TEST_ASSERT_EQUAL_INT_MESSAGE(index_html_end - index_html_start, mock_last_send_buf_len,
                                 "httpd_resp_send should be called with correct buffer length");
}

// Test that a matching If-None-Match on / yields 304 Not Modified with an empty body
void test_http_request_index_html_not_modified(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP request simulation - GET / with matching ETag -> 304");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "HTTP server should initialize successfully");

    // First, a normal request to capture the asset's ETag.
    mock_simulate_http_request(HTTP_GET, "/");
    const char *etag = find_response_header("ETag");
    TEST_ASSERT_NOT_NULL_MESSAGE(etag, "ETag header should be set on the 200 path");

    char etag_copy[128];
    strncpy(etag_copy, etag, sizeof(etag_copy) - 1);
    etag_copy[sizeof(etag_copy) - 1] = '\0';

    // Now replay the request with a matching If-None-Match header.
    mock_handlers_reset();
    mock_header_count = 0;
    mock_httpd_resp_send_call_count = 0;
    mock_set_request_header("If-None-Match", etag_copy);

    mock_simulate_http_request(HTTP_GET, "/");

    TEST_ASSERT_EQUAL_STRING_MESSAGE("304 Not Modified", mock_last_status,
                                   "Matching If-None-Match should yield 304 Not Modified");
    const char *etag304 = find_response_header("ETag");
    TEST_ASSERT_NOT_NULL_MESSAGE(etag304, "ETag header should still be set on the 304 path");
    TEST_ASSERT_EQUAL_STRING_MESSAGE(etag_copy, etag304, "304 ETag should match the asset ETag");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_send_call_count,
                                 "httpd_resp_send should be called once for the 304");
    TEST_ASSERT_NULL_MESSAGE(mock_last_send_buf, "304 body should be empty (NULL buffer)");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_last_send_buf_len, "304 body length should be 0");
}

// Test HTTP request simulation GET /index.css -> index_css_get_handler
void test_http_request_index_css(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP request simulation - GET /index.css → index_css_get_handler");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "HTTP server should initialize successfully");

    mock_simulate_http_request(HTTP_GET, "/index.css");

    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_set_type_req,
                                 "httpd_resp_set_type should be called with correct req parameter");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_set_hdr_req,
                                 "httpd_resp_set_hdr should be called with correct req parameter");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_send_req,
                                 "httpd_resp_send should be called with correct req parameter");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_set_type_call_count,
                                 "httpd_resp_set_type should be called once");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("text/css", mock_last_content_type,
                                   "Content type should be set to text/css");

    const char *enc = find_response_header("Content-Encoding");
    TEST_ASSERT_NOT_NULL_MESSAGE(enc, "Content-Encoding header should be set");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("gzip", enc, "Content-Encoding should be gzip");

    const char *etag = find_response_header("ETag");
    TEST_ASSERT_NOT_NULL_MESSAGE(etag, "ETag header should be set on the 200 path");

    const char *cc = find_response_header("Cache-Control");
    TEST_ASSERT_NOT_NULL_MESSAGE(cc, "Cache-Control header should be set");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("no-cache", cc, "Cache-Control should be no-cache");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_send_call_count,
                                 "httpd_resp_send should be called once");
    TEST_ASSERT_EQUAL_PTR_MESSAGE((const char *)index_css_start, mock_last_send_buf,
                                 "httpd_resp_send should be called with index_css_start as buffer");
    TEST_ASSERT_EQUAL_INT_MESSAGE(index_css_end - index_css_start, mock_last_send_buf_len,
                                 "httpd_resp_send should be called with correct buffer length");
}

// Test HTTP request simulation GET /index.js -> index_js_get_handler
void test_http_request_index_js(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP request simulation - GET /index.js → index_js_get_handler");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "HTTP server should initialize successfully");

    mock_simulate_http_request(HTTP_GET, "/index.js");

    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_set_type_req,
                                 "httpd_resp_set_type should be called with correct req parameter");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_set_hdr_req,
                                 "httpd_resp_set_hdr should be called with correct req parameter");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_send_req,
                                 "httpd_resp_send should be called with correct req parameter");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_set_type_call_count,
                                 "httpd_resp_set_type should be called once");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("application/javascript", mock_last_content_type,
                                   "Content type should be set to application/javascript");

    const char *enc = find_response_header("Content-Encoding");
    TEST_ASSERT_NOT_NULL_MESSAGE(enc, "Content-Encoding header should be set");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("gzip", enc, "Content-Encoding should be gzip");

    const char *etag = find_response_header("ETag");
    TEST_ASSERT_NOT_NULL_MESSAGE(etag, "ETag header should be set on the 200 path");

    const char *cc = find_response_header("Cache-Control");
    TEST_ASSERT_NOT_NULL_MESSAGE(cc, "Cache-Control header should be set");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("no-cache", cc, "Cache-Control should be no-cache");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_send_call_count,
                                 "httpd_resp_send should be called once");
    TEST_ASSERT_EQUAL_PTR_MESSAGE((const char *)index_js_start, mock_last_send_buf,
                                 "httpd_resp_send should be called with index_js_start as buffer");
    TEST_ASSERT_EQUAL_INT_MESSAGE(index_js_end - index_js_start, mock_last_send_buf_len,
                                 "httpd_resp_send should be called with correct buffer length");
}

// Test HTTP request simulation GET /favicon.webp -> favicon_get_handler
void test_http_request_favicon(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP request simulation - GET /favicon.webp → favicon_get_handler");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "HTTP server should initialize successfully");

    mock_simulate_http_request(HTTP_GET, "/favicon.webp");

    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_set_type_req,
                                 "httpd_resp_set_type should be called with correct req parameter");
    TEST_ASSERT_EQUAL_PTR_MESSAGE(mock_current_request, mock_last_send_req,
                                 "httpd_resp_send should be called with correct req parameter");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_set_type_call_count,
                                 "httpd_resp_set_type should be called once");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("image/webp", mock_last_content_type,
                                   "Content type should be set to image/webp");

    // favicon.webp is embedded raw now: it must NOT carry a gzip Content-Encoding.
    TEST_ASSERT_NULL_MESSAGE(find_response_header("Content-Encoding"),
                            "favicon should not have a Content-Encoding header");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_send_call_count,
                                 "httpd_resp_send should be called once");
    TEST_ASSERT_EQUAL_PTR_MESSAGE((const char *)favicon_start, mock_last_send_buf,
                                 "httpd_resp_send should be called with favicon_start as buffer");
    TEST_ASSERT_EQUAL_INT_MESSAGE(favicon_end - favicon_start, mock_last_send_buf_len,
                                 "httpd_resp_send should be called with correct buffer length");
}

// Test that the Roboto woff2 font is served raw (no gzip) with immutable caching
void test_http_request_font_roboto_latin(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP request simulation - GET roboto-latin woff2 (raw, no gzip)");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "HTTP server should initialize successfully");

    mock_simulate_http_request(HTTP_GET, "/roboto-latin-wght-normal.woff2");

    TEST_ASSERT_EQUAL_STRING_MESSAGE("font/woff2", mock_last_content_type,
                                   "Content type should be set to font/woff2");

    // woff2 is already compressed and embedded raw: no gzip Content-Encoding.
    TEST_ASSERT_NULL_MESSAGE(find_response_header("Content-Encoding"),
                            "font should not have a Content-Encoding header");

    const char *cc = find_response_header("Cache-Control");
    TEST_ASSERT_NOT_NULL_MESSAGE(cc, "font Cache-Control header should be set");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("public, max-age=31536000, immutable", cc,
                                   "font Cache-Control should be long-lived immutable");

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_resp_send_call_count,
                                 "httpd_resp_send should be called once");
}

// Test HTTP request simulation for all external handlers
void test_http_request_external_handlers(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test HTTP request simulation - all external handlers");
    LOG_MESSAGE();

    mock_setting_items_set_web_port(WEB_PORT);

    esp_err_t result = http_server_init();
    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "HTTP server should initialize successfully");

    // Test authentication handlers
    LOG_INFO("Testing authentication handlers...");
    mock_simulate_http_request(HTTP_POST, "/auth");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_auth_login_handler_called,
                                 "auth_login_handler should be called for POST /auth");

    mock_simulate_http_request(HTTP_GET, "/session");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_auth_session_check_handler_called,
                                 "auth_session_check_handler should be called for GET /session");

    mock_simulate_http_request(HTTP_POST, "/logout");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_auth_logout_handler_called,
                                 "auth_logout_handler should be called for POST /logout");

    // Test OTA handler
    LOG_INFO("Testing OTA handler...");
    mock_simulate_http_request(HTTP_POST, "/update");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_ota_update_post_handler_called,
                                 "ota_update_post_handler should be called for POST /update");

    // Test info handlers
    LOG_INFO("Testing info handlers...");
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_info_get_handler_called,
                                 "info_get_handler should be called for GET /info");

    // Test settings handlers
    LOG_INFO("Testing settings handlers...");
    mock_simulate_http_request(HTTP_GET, "/settings");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_settings_get_handler_called,
                                 "settings_get_handler should be called for GET /settings");

    mock_simulate_http_request(HTTP_POST, "/settings");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_settings_post_handler_called,
                                 "settings_post_handler should be called for POST /settings");

    // Test command handler
    LOG_INFO("Testing command handler...");
    mock_simulate_http_request(HTTP_POST, "/cmd");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_cmd_post_handler_called,
                                 "cmd_post_handler should be called for POST /cmd");

    // Test WiFi scan handlers
    LOG_INFO("Testing WiFi scan handlers...");
    mock_simulate_http_request(HTTP_POST, "/wifi_scan/start");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_wifi_scan_start_handler_called,
                                 "wifi_scan_start_handler should be called for POST /wifi_scan/start");

    mock_simulate_http_request(HTTP_GET, "/wifi_scan/results");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_wifi_scan_results_handler_called,
                                 "wifi_scan_results_handler should be called for GET /wifi_scan/results");

    // Test utility handlers
    LOG_INFO("Testing utility handlers...");
    mock_simulate_http_request(HTTP_GET, "/ap_clients");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_ap_clients_get_handler_called,
                                 "ap_clients_get_handler should be called for GET /ap_clients");

    mock_simulate_http_request(HTTP_GET, "/uptime");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_uptime_get_handler_called,
                                 "uptime_get_handler should be called for GET /uptime");


    mock_simulate_http_request(HTTP_GET, "/hostname");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_hostname_get_handler_called,
                                 "hostname_get_handler should be called for GET /hostname");

    // Test WB Test handlers
    LOG_INFO("Testing WB Test handlers...");
    mock_simulate_http_request(HTTP_GET, "/wb_test");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_wb_test_get_handler_called,
                                 "wb_test_get_handler should be called for GET /wb_test");

    mock_simulate_http_request(HTTP_POST, "/wb_test");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_wb_test_post_handler_called,
                                 "wb_test_post_handler should be called for POST /wb_test");

    LOG_INFO("All external handlers tested successfully");
}

#define FOREIGN_HOST                        "evil.example"
#define FAKE_WS_URI                         "/fake/ws"

static int fake_ws_handler_calls = 0;
static void *fake_ws_handler_user_ctx = NULL;
static int fake_ws_user_ctx_marker = 0;

static esp_err_t fake_ws_handler(httpd_req_t *req)
{
    fake_ws_handler_calls++;
    fake_ws_handler_user_ctx = req->user_ctx;
    return ESP_OK;
}

static void start_server_with_fake_ws_handler(void)
{
    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());

    static const httpd_uri_t fake_ws_uri = {
        .uri = FAKE_WS_URI,
        .method = HTTP_GET,
        .handler = fake_ws_handler,
        .user_ctx = &fake_ws_user_ctx_marker,
        .is_websocket = true,
    };
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_register_uri_handler(mock_server_handle, &fake_ws_uri));
    fake_ws_handler_calls = 0;
    fake_ws_handler_user_ctx = NULL;
}

// A WebSocket frame reaches the handler with a method other than GET and without headers.
static void send_fake_ws_frame(void)
{
    for (int i = 0; i < mock_uri_registry_count; i++) {
        if (strcmp(mock_uri_registry[i].uri, FAKE_WS_URI) == 0) {
            httpd_req_t frame = { .handle = mock_server_handle, .method = HTTP_POST,
                                  .user_ctx = mock_uri_registry[i].user_ctx };
            TEST_ASSERT_EQUAL_INT(ESP_OK, mock_uri_registry[i].handler(&frame));
            return;
        }
    }
    TEST_FAIL_MESSAGE("The fake WebSocket handler is not registered");
}

void test_http_server_refuses_a_foreign_host(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - a foreign name gets 421, the handler never runs");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", FOREIGN_HOST ":8080");

    mock_simulate_http_request(HTTP_GET, "/info");

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_info_get_handler_called, "The handler must not run");
    TEST_ASSERT_EQUAL_STRING("421 Misdirected Request", mock_last_status);
    TEST_ASSERT_EQUAL_STRING("text/plain; charset=utf-8", mock_last_content_type);
    TEST_ASSERT_NOT_NULL(strstr(mock_last_send_body, "\"" FOREIGN_HOST "\""));
    TEST_ASSERT_NOT_NULL(strstr(mock_last_send_body, "\"Allowed names\""));
    TEST_ASSERT_NULL_MESSAGE(strstr(mock_last_send_body, "8080"), "The port is not part of the name");
    TEST_ASSERT_NULL_MESSAGE(strstr(mock_last_send_body, "WB-MGE-TEST"), "The reply must not name the device");
    TEST_ASSERT_EQUAL_size_t(strlen(mock_last_send_body), (size_t)mock_last_send_buf_len);
}

void test_http_server_refuses_a_foreign_host_on_static_files(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - static files are checked too");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", FOREIGN_HOST);

    mock_simulate_http_request(HTTP_GET, "/");

    TEST_ASSERT_EQUAL_STRING("421 Misdirected Request", mock_last_status);
    TEST_ASSERT_NULL_MESSAGE(find_response_header("Content-Encoding"), "index.html must not be served");
}

void test_http_server_serves_its_own_names(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - addresses and the device names are served");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());

    const char *hosts[] = { "10.42.0.157", "127.0.0.1:18080", "[::1]:80", "wb-mge-test", "WB-MGE-TEST.local.",
                            "localhost:21000" };
    for (size_t i = 0; i < ARRAY_SIZE(hosts); i++) {
        mock_handlers_reset();
        mock_set_request_header("Host", hosts[i]);
        mock_simulate_http_request(HTTP_GET, "/info");
        TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_info_get_handler_called, hosts[i]);
    }

    mock_handlers_reset();
    mock_set_request_header("Host", NULL);
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_info_get_handler_called, "A request without Host must be served");
}

void test_http_server_serves_allowed_names(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - names from allowed_hosts are served");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", "mge.lab.example");

    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT(0, mock_info_get_handler_called);

    mock_setting_items_set_allowed_hosts("other.example, mge.lab.example");
    mock_handlers_reset();
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT(1, mock_info_get_handler_called);
}

// A read of the settings storage is slow (it is flash), and the Host check runs on every request.
void test_http_server_host_check_reads_the_names_again_only_after_they_change(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - the names are read again only after they change");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", "WB-MGE-TEST");

    int reads = mock_setting_items_hostname_reads();
    mock_simulate_http_request(HTTP_GET, "/info");
    mock_simulate_http_request(HTTP_GET, "/info");
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT(1, mock_setting_items_hostname_reads() - reads);

    // Another setting written, e.g. a port mode, which a client often changes right before it connects.
    mock_setting_items_write_other();
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT(1, mock_setting_items_hostname_reads() - reads);

    mock_setting_items_set_allowed_hosts("other.example");
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT(2, mock_setting_items_hostname_reads() - reads);
}

// The sniffer keeps the handle of the server for its WebSocket client: it has to let go of it before
// httpd_stop() frees the server.
void test_http_server_deinit_makes_the_sniffer_forget_the_server_first(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test deinit - the sniffer forgets the server before it stops");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    int forgets = mock_sniffer_forget_server_called;
    int stops = mock_httpd_stop_call_count;

    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_deinit());

    TEST_ASSERT_EQUAL_INT(forgets + 1, mock_sniffer_forget_server_called);
    TEST_ASSERT_EQUAL_INT_MESSAGE(stops, mock_sniffer_forget_server_stops_before, "before httpd_stop()");
    TEST_ASSERT_EQUAL_INT(stops + 1, mock_httpd_stop_call_count);
}

// A failed read of the names is not kept: answered by empty names until the next write, the device
// would refuse its own name for good.
void test_http_server_reads_the_names_again_after_a_failed_read(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - a failed read of the names is tried again");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_setting_items_set_allowed_hosts("mge.example.com");
    mock_set_request_header("Host", "mge.example.com");

    mock_setting_items_fail_next_reads(2);
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_info_get_handler_called, "without the names the request is refused");
    TEST_ASSERT_EQUAL_STRING("421 Misdirected Request", mock_last_status);

    int reads = mock_setting_items_hostname_reads();
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_setting_items_hostname_reads() - reads, "the names are read again");
    TEST_ASSERT_EQUAL_INT(1, mock_info_get_handler_called);
}

void test_http_server_refuses_an_overlong_host(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - an overlong Host is refused and cut in the reply");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());

    char host[HOST_CHECK_MAX_HOST_LEN + 20];
    memset(host, 'a', sizeof(host) - 1);
    host[sizeof(host) - 1] = '\0';
    mock_set_request_header("Host", host);
    mock_setting_items_set_allowed_hosts("a");

    mock_simulate_http_request(HTTP_GET, "/info");

    TEST_ASSERT_EQUAL_INT(0, mock_info_get_handler_called);
    TEST_ASSERT_EQUAL_STRING("421 Misdirected Request", mock_last_status);
    char cut[HOST_CHECK_MAX_ECHO_LEN + 3];
    cut[0] = '"';
    memset(cut + 1, 'a', HOST_CHECK_MAX_ECHO_LEN);
    cut[HOST_CHECK_MAX_ECHO_LEN + 1] = '"';
    cut[HOST_CHECK_MAX_ECHO_LEN + 2] = '\0';
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(mock_last_send_body, cut), "The name must be cut to the echo limit");
}

void test_http_server_passes_the_user_ctx_of_the_handler(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - the handler gets its own user_ctx");

    start_server_with_fake_ws_handler();

    mock_simulate_http_request(HTTP_GET, FAKE_WS_URI);

    TEST_ASSERT_EQUAL_INT(1, fake_ws_handler_calls);
    TEST_ASSERT_EQUAL_PTR(&fake_ws_user_ctx_marker, fake_ws_handler_user_ctx);
}

void test_http_server_closes_a_websocket_upgrade_with_a_foreign_host(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - a WebSocket upgrade from a foreign name is closed");

    start_server_with_fake_ws_handler();
    mock_set_request_header("Host", FOREIGN_HOST);
    mock_set_request_header("Upgrade", "websocket");

    mock_simulate_http_request(HTTP_GET, FAKE_WS_URI);

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, fake_ws_handler_calls, "The handler must not run");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_sess_trigger_close_call_count, "The connection must be closed");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_httpd_resp_send_call_count, "101 has left already: no reply after it");

    mock_set_request_header("Upgrade", NULL);
    mock_simulate_http_request(HTTP_GET, FAKE_WS_URI);

    TEST_ASSERT_EQUAL_INT(0, fake_ws_handler_calls);
    TEST_ASSERT_EQUAL_STRING("421 Misdirected Request", mock_last_status);
}

void test_http_server_passes_websocket_frames(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Host check - frames of an accepted WebSocket are not checked");

    start_server_with_fake_ws_handler();
    mock_set_request_header("Host", FOREIGN_HOST);

    send_fake_ws_frame();

    TEST_ASSERT_EQUAL_INT(1, fake_ws_handler_calls);
    TEST_ASSERT_EQUAL_PTR(&fake_ws_user_ctx_marker, fake_ws_handler_user_ctx);
}

#define DEVICE_ADDRESS                      "10.42.0.157"
#define FOREIGN_ORIGIN                      "http://" FOREIGN_HOST

void test_http_server_refuses_a_change_from_another_site(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - a POST from another site's page gets 403");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", DEVICE_ADDRESS);
    mock_set_request_header("Origin", FOREIGN_ORIGIN);

    mock_simulate_http_request(HTTP_POST, "/settings");

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_settings_post_handler_called, "The handler must not run");
    TEST_ASSERT_EQUAL_STRING("403 Forbidden", mock_last_status);
    TEST_ASSERT_EQUAL_STRING("text/plain; charset=utf-8", mock_last_content_type);
    TEST_ASSERT_NOT_NULL(strstr(mock_last_send_body, "another site"));
    TEST_ASSERT_NULL_MESSAGE(strstr(mock_last_send_body, FOREIGN_HOST), "The reply need not repeat the site");
}

void test_http_server_refuses_a_change_from_a_page_without_a_site(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - Origin: null is refused");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", DEVICE_ADDRESS);
    mock_set_request_header("Origin", "null");

    mock_simulate_http_request(HTTP_POST, "/cmd");

    TEST_ASSERT_EQUAL_INT(0, mock_cmd_post_handler_called);
    TEST_ASSERT_EQUAL_STRING("403 Forbidden", mock_last_status);
}

void test_http_server_takes_changes_from_its_own_pages_and_from_scripts(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - its own pages and clients without Origin pass");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", DEVICE_ADDRESS);

    mock_set_request_header("Origin", "http://" DEVICE_ADDRESS);
    mock_simulate_http_request(HTTP_POST, "/settings");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_settings_post_handler_called, "Its own page must be served");

    mock_handlers_reset();
    mock_set_request_header("Origin", NULL);
    mock_simulate_http_request(HTTP_POST, "/settings");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_settings_post_handler_called, "A script sends no Origin");
}

// Without CORS headers the browser does not show another site the answer to a read.
void test_http_server_lets_another_site_send_reads(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - GET is not checked");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", DEVICE_ADDRESS);
    mock_set_request_header("Origin", FOREIGN_ORIGIN);

    mock_simulate_http_request(HTTP_GET, "/info");

    TEST_ASSERT_EQUAL_INT(1, mock_info_get_handler_called);
}

void test_http_server_closes_a_websocket_upgrade_from_another_site(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - a WebSocket from another site's page is closed");

    start_server_with_fake_ws_handler();
    mock_set_request_header("Host", DEVICE_ADDRESS);
    mock_set_request_header("Upgrade", "websocket");
    mock_set_request_header("Origin", FOREIGN_ORIGIN);

    mock_simulate_http_request(HTTP_GET, FAKE_WS_URI);

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, fake_ws_handler_calls, "The handler must not run");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_sess_trigger_close_call_count, "The connection must be closed");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_httpd_resp_send_call_count, "101 has left already: no reply after it");

    mock_set_request_header("Origin", "http://" DEVICE_ADDRESS);
    mock_simulate_http_request(HTTP_GET, FAKE_WS_URI);
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, fake_ws_handler_calls, "Its own page must get the WebSocket");
}

// What keeps a page of another site from framing the web interface and the browser from guessing
// another type for a reply: set on every reply of a registered handler, refusals included.
static void assert_browser_security_headers(void)
{
    const char *csp = find_response_header("Content-Security-Policy");
    TEST_ASSERT_NOT_NULL_MESSAGE(csp, "Content-Security-Policy must be set");
    TEST_ASSERT_NOT_NULL(strstr(csp, "default-src 'self'"));
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(csp, "connect-src 'self' https://fw-releases.wirenboard.com"),
        "the firmware update downloads its image from the release server");
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(csp, "img-src 'self' data:"), "the stylesheet holds data: images");
    TEST_ASSERT_NOT_NULL(strstr(csp, "frame-ancestors 'none'"));
    TEST_ASSERT_EQUAL_STRING("DENY", find_response_header("X-Frame-Options"));
    TEST_ASSERT_EQUAL_STRING("nosniff", find_response_header("X-Content-Type-Options"));
    TEST_ASSERT_EQUAL_STRING("no-referrer", find_response_header("Referrer-Policy"));
}

void test_http_server_replies_carry_the_browser_security_headers(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test security headers - on the page and on the API");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", DEVICE_ADDRESS);

    mock_simulate_http_request(HTTP_GET, "/");
    assert_browser_security_headers();
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(mock_header_count, (int)mock_captured_config.max_resp_headers,
        "the server must have room for every header a reply sets");
}

void test_http_server_refusals_carry_the_browser_security_headers(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test security headers - on a 421 too");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", FOREIGN_HOST);

    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_STRING("421 Misdirected Request", mock_last_status);
    assert_browser_security_headers();
}

// What the server answers by itself, before any handler runs: an unknown URI, a method the URI does
// not take, a request it cannot parse. Those replies carry the same headers, and the connection
// still closes after them, as it does by default.
void test_http_server_own_errors_carry_the_browser_security_headers(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test security headers - on the server's own 404, 405 and 400");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());

    for (int error = 0; error < HTTPD_ERR_CODE_MAX; error++) {
        TEST_ASSERT_NOT_NULL_MESSAGE(mock_err_handlers[error], "every error the server answers itself needs the headers");
    }

    const httpd_err_code_t errors[] = {HTTPD_404_NOT_FOUND, HTTPD_405_METHOD_NOT_ALLOWED, HTTPD_400_BAD_REQUEST};
    for (size_t i = 0; i < (sizeof(errors) / sizeof(errors[0])); i++) {
        mock_header_count = 0;
        TEST_ASSERT_EQUAL_INT(ESP_FAIL, mock_simulate_httpd_error(errors[i]));
        TEST_ASSERT_EQUAL_INT(errors[i], mock_last_send_err_code);
        assert_browser_security_headers();
    }
}

// The server is restarted on a web port change and registers its handlers again: after any number
// of restarts they are still reached through the checks.
void test_http_server_handlers_work_after_restarts(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test registration - handlers work after restarts");

    mock_setting_items_set_web_port(WEB_PORT);
    for (int i = 0; i < 3; i++) {
        esp_http_server_init();
        TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
        TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_deinit());
    }
    esp_http_server_init();
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_set_request_header("Host", "WB-MGE-TEST");
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_info_get_handler_called, "the handler must still be reached");
    TEST_ASSERT_NOT_NULL_MESSAGE(find_response_header("X-Frame-Options"), "through the checks");

    static const httpd_uri_t null_uri = { .uri = "/null", .method = HTTP_GET, .handler = NULL };
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, http_server_register_uri_handler(mock_server_handle, &null_uri));
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, http_server_register_uri_handler(mock_server_handle, NULL));
}

// What works before a login: the login itself, the logout, the device name the login page shows
// and the page's own files.
static const char *const public_uris[] = {
    "/auth", "/logout", "/hostname", "/", "/index.css", "/index.js", "/favicon.webp",
    "/roboto-latin-wght-normal.woff2", "/roboto-cyrillic-wght-normal.woff2",
    "/roboto-cyrillic-ext-wght-normal.woff2",
};

static bool is_public_uri(const char *uri)
{
    for (size_t i = 0; i < (sizeof(public_uris) / sizeof(public_uris[0])); i++) {
        if (strcmp(public_uris[i], uri) == 0) {
            return true;
        }
    }
    return false;
}

// Every route the server registers needs a session but the public ones: a route added without
// thinking about it is closed by default.
void test_http_server_asks_every_route_but_the_public_ones_for_a_session(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test session check - every route but the public ones answers 401");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_auth_has_session = false;

    int protected_routes = 0;
    for (int i = 0; i < mock_uri_registry_count; i++) {
        const mock_uri_registry_entry_t *entry = &mock_uri_registry[i];
        mock_last_status[0] = '\0';
        mock_simulate_http_request(entry->method, entry->uri);
        if (is_public_uri(entry->uri)) {
            TEST_ASSERT_NOT_EQUAL_MESSAGE(0, strcmp("401 Unauthorized", mock_last_status), entry->uri);
        } else {
            TEST_ASSERT_EQUAL_STRING_MESSAGE("401 Unauthorized", mock_last_status, entry->uri);
            protected_routes++;
        }
    }
    TEST_ASSERT_GREATER_THAN_INT(10, protected_routes);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_info_get_handler_called, "no protected handler may run");
    TEST_ASSERT_EQUAL_INT(0, mock_settings_post_handler_called);
    TEST_ASSERT_EQUAL_INT(0, mock_ota_update_post_handler_called);
    TEST_ASSERT_EQUAL_INT(1, mock_auth_login_handler_called);

    // The headers recorded so far include those of the public routes: start afresh for one 401.
    mock_header_count = 0;
    mock_simulate_http_request(HTTP_GET, "/info");
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_last_status);
    assert_browser_security_headers();
}

// The Host check comes first: a request by a foreign name learns nothing about sessions.
void test_http_server_checks_the_host_before_the_session(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test session check - a foreign name gets 421, not 401");

    mock_setting_items_set_web_port(WEB_PORT);
    TEST_ASSERT_EQUAL_INT(ESP_OK, http_server_init());
    mock_auth_has_session = false;
    mock_set_request_header("Host", FOREIGN_HOST);

    mock_simulate_http_request(HTTP_GET, "/info");

    TEST_ASSERT_EQUAL_STRING("421 Misdirected Request", mock_last_status);
    TEST_ASSERT_EQUAL_INT(0, mock_info_get_handler_called);
}

// The 101 of a WebSocket upgrade has left before any handler runs: without a session the
// connection is closed, and its frames are never checked again.
void test_http_server_closes_a_websocket_upgrade_without_a_session(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test session check - a WebSocket upgrade without a session is closed");

    start_server_with_fake_ws_handler();
    mock_auth_has_session = false;
    mock_set_request_header("Upgrade", "websocket");

    mock_simulate_http_request(HTTP_GET, FAKE_WS_URI);

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, fake_ws_handler_calls, "The handler must not run");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_httpd_sess_trigger_close_call_count, "The connection must be closed");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_httpd_resp_send_call_count, "101 has left already: no reply after it");

    mock_auth_has_session = true;
    mock_simulate_http_request(HTTP_GET, FAKE_WS_URI);
    TEST_ASSERT_EQUAL_INT(1, fake_ws_handler_calls);

    mock_auth_has_session = false;
    send_fake_ws_frame();
    TEST_ASSERT_EQUAL_INT_MESSAGE(2, fake_ws_handler_calls, "frames of an accepted WebSocket are not checked");
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_http_server_init_success);
    RUN_TEST(test_http_server_init_default_port_fallback);
    RUN_TEST(test_http_server_init_wifi_scan_failure);
    RUN_TEST(test_http_server_init_auth_failure);
    RUN_TEST(test_http_server_init_httpd_start_failure);
    RUN_TEST(test_http_server_config_parameters);
    RUN_TEST(test_http_server_uri_handlers_registration);
    RUN_TEST(test_http_server_port_edge_cases);
    RUN_TEST(test_http_server_multiple_init_calls);
    RUN_TEST(test_http_request_index_html);
    RUN_TEST(test_http_request_index_html_not_modified);
    RUN_TEST(test_http_request_index_css);
    RUN_TEST(test_http_request_index_js);
    RUN_TEST(test_http_request_favicon);
    RUN_TEST(test_http_request_font_roboto_latin);
    RUN_TEST(test_http_request_external_handlers);
    RUN_TEST(test_http_server_refuses_a_foreign_host);
    RUN_TEST(test_http_server_refuses_a_foreign_host_on_static_files);
    RUN_TEST(test_http_server_serves_its_own_names);
    RUN_TEST(test_http_server_serves_allowed_names);
    RUN_TEST(test_http_server_host_check_reads_the_names_again_only_after_they_change);
    RUN_TEST(test_http_server_replies_carry_the_browser_security_headers);
    RUN_TEST(test_http_server_refusals_carry_the_browser_security_headers);
    RUN_TEST(test_http_server_own_errors_carry_the_browser_security_headers);
    RUN_TEST(test_http_server_reads_the_names_again_after_a_failed_read);
    RUN_TEST(test_http_server_deinit_makes_the_sniffer_forget_the_server_first);
    RUN_TEST(test_http_server_refuses_an_overlong_host);
    RUN_TEST(test_http_server_passes_the_user_ctx_of_the_handler);
    RUN_TEST(test_http_server_closes_a_websocket_upgrade_with_a_foreign_host);
    RUN_TEST(test_http_server_passes_websocket_frames);
    RUN_TEST(test_http_server_refuses_a_change_from_another_site);
    RUN_TEST(test_http_server_refuses_a_change_from_a_page_without_a_site);
    RUN_TEST(test_http_server_takes_changes_from_its_own_pages_and_from_scripts);
    RUN_TEST(test_http_server_lets_another_site_send_reads);
    RUN_TEST(test_http_server_closes_a_websocket_upgrade_from_another_site);
    RUN_TEST(test_http_server_handlers_work_after_restarts);
    RUN_TEST(test_http_server_asks_every_route_but_the_public_ones_for_a_session);
    RUN_TEST(test_http_server_checks_the_host_before_the_session);
    RUN_TEST(test_http_server_closes_a_websocket_upgrade_without_a_session);

    return UNITY_END();
}
