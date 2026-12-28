#include "console_log.h"
#include "unity.h"
#include "esp_http_server.h"

#include <string.h>
#include <strings.h>

int mock_httpd_start_call_count = 0;
int mock_httpd_stop_call_count = 0;
int mock_wifi_scan_init_call_count = 0;
int mock_auth_init_call_count = 0;

esp_err_t mock_httpd_start_return_value = ESP_OK;
esp_err_t mock_httpd_stop_return_value = ESP_OK;
esp_err_t mock_wifi_scan_init_return_value = ESP_OK;
esp_err_t mock_auth_init_return_value = ESP_OK;
bool mock_auth_has_session = true;

httpd_config_t mock_captured_config = {0};
httpd_handle_t mock_server_handle = (httpd_handle_t)0x12345678;
httpd_handle_t mock_captured_httpd_stop_handle = NULL;

int mock_auth_login_handler_called = 0;
int mock_auth_session_check_handler_called = 0;
int mock_auth_logout_handler_called = 0;
int mock_ota_update_post_handler_called = 0;
int mock_info_get_handler_called = 0;
int mock_settings_get_handler_called = 0;
int mock_settings_post_handler_called = 0;
int mock_cmd_post_handler_called = 0;
int mock_wifi_scan_start_handler_called = 0;
int mock_wifi_scan_results_handler_called = 0;
int mock_ap_clients_get_handler_called = 0;
int mock_uptime_get_handler_called = 0;
int mock_wb_test_get_handler_called = 0;
int mock_wb_test_post_handler_called = 0;
int mock_hostname_get_handler_called = 0;

int mock_httpd_resp_set_type_call_count = 0;
int mock_httpd_resp_set_hdr_call_count = 0;
int mock_httpd_resp_send_call_count = 0;
char mock_last_content_type[128] = {0};
char mock_last_header_field[128] = {0};
char mock_last_header_value[128] = {0};
const char* mock_last_send_buf = NULL;
ssize_t mock_last_send_buf_len = 0;
httpd_req_t* mock_last_set_type_req = NULL;
httpd_req_t* mock_last_set_hdr_req = NULL;
httpd_req_t* mock_last_send_req = NULL;
httpd_req_t* mock_current_request = NULL;

char mock_header_fields[MOCK_MAX_HEADERS][128] = {{0}};
char mock_header_values[MOCK_MAX_HEADERS][256] = {{0}};
int  mock_header_count = 0;

char mock_last_status[64] = {0};

static char mock_request_header_fields[MOCK_MAX_REQUEST_HEADERS][64] = {0};
static char mock_request_header_values[MOCK_MAX_REQUEST_HEADERS][256] = {0};
char mock_last_send_body[1024] = {0};
int mock_httpd_sess_trigger_close_call_count = 0;

int mock_httpd_queue_work_call_count = 0;
esp_err_t mock_httpd_queue_work_return_value = ESP_OK;
httpd_handle_t mock_captured_queue_work_handle = NULL;
httpd_work_fn_t mock_captured_queue_work_fn = NULL;
void *mock_captured_queue_work_arg = NULL;

static httpd_req_t mock_request_object;

httpd_err_handler_func_t mock_err_handlers[HTTPD_ERR_CODE_MAX];
httpd_err_code_t mock_last_send_err_code = HTTPD_ERR_CODE_MAX;

mock_uri_registry_entry_t mock_uri_registry[MAX_URI_HANDLERS];
int mock_uri_registry_count = 0;

void esp_http_server_init(void)
{
    mock_httpd_start_call_count = 0;
    mock_httpd_stop_call_count = 0;
    mock_wifi_scan_init_call_count = 0;
    mock_auth_init_call_count = 0;

    mock_httpd_start_return_value = ESP_OK;
    mock_httpd_stop_return_value = ESP_OK;
    mock_wifi_scan_init_return_value = ESP_OK;
    mock_auth_init_return_value = ESP_OK;
    mock_auth_has_session = true;

    memset(&mock_captured_config, 0, sizeof(mock_captured_config));
    mock_captured_httpd_stop_handle = NULL;

    mock_httpd_resp_set_type_call_count = 0;
    mock_httpd_resp_set_hdr_call_count = 0;
    mock_httpd_resp_send_call_count = 0;
    memset(mock_last_content_type, 0, sizeof(mock_last_content_type));
    memset(mock_last_header_field, 0, sizeof(mock_last_header_field));
    memset(mock_last_header_value, 0, sizeof(mock_last_header_value));
    mock_last_send_buf = NULL;
    mock_last_send_buf_len = 0;
    mock_last_set_type_req = NULL;
    mock_last_set_hdr_req = NULL;
    mock_last_send_req = NULL;
    mock_current_request = NULL;

    memset(mock_header_fields, 0, sizeof(mock_header_fields));
    memset(mock_header_values, 0, sizeof(mock_header_values));
    mock_header_count = 0;

    strncpy(mock_last_status, "200 OK", sizeof(mock_last_status) - 1);
    mock_last_status[sizeof(mock_last_status) - 1] = '\0';

    memset(mock_request_header_fields, 0, sizeof(mock_request_header_fields));
    memset(mock_request_header_values, 0, sizeof(mock_request_header_values));
    memset(mock_last_send_body, 0, sizeof(mock_last_send_body));
    mock_httpd_sess_trigger_close_call_count = 0;

    mock_httpd_queue_work_call_count = 0;
    mock_httpd_queue_work_return_value = ESP_OK;
    mock_captured_queue_work_handle = NULL;
    mock_captured_queue_work_fn = NULL;
    mock_captured_queue_work_arg = NULL;

    memset(mock_uri_registry, 0, sizeof(mock_uri_registry));
    mock_uri_registry_count = 0;

    memset(mock_err_handlers, 0, sizeof(mock_err_handlers));
    mock_last_send_err_code = HTTPD_ERR_CODE_MAX;
}

void mock_handlers_reset(void)
{
    mock_auth_login_handler_called = 0;
    mock_auth_session_check_handler_called = 0;
    mock_auth_logout_handler_called = 0;
    mock_ota_update_post_handler_called = 0;
    mock_info_get_handler_called = 0;
    mock_settings_get_handler_called = 0;
    mock_settings_post_handler_called = 0;
    mock_cmd_post_handler_called = 0;
    mock_wifi_scan_start_handler_called = 0;
    mock_wifi_scan_results_handler_called = 0;
    mock_ap_clients_get_handler_called = 0;
    mock_uptime_get_handler_called = 0;
    mock_wb_test_get_handler_called = 0;
    mock_wb_test_post_handler_called = 0;
    mock_hostname_get_handler_called = 0;
}

esp_err_t httpd_start(httpd_handle_t *handle, const httpd_config_t *config)
{
    mock_httpd_start_call_count++;

    if (config) {
        mock_captured_config = *config;
    }

    if (mock_httpd_start_return_value == ESP_OK) {
        *handle = mock_server_handle;
    } else {
        *handle = NULL;
    }

    return mock_httpd_start_return_value;
}

esp_err_t httpd_stop(httpd_handle_t handle)
{
    mock_httpd_stop_call_count++;

    mock_captured_httpd_stop_handle = handle;

    return mock_httpd_stop_return_value;
}

esp_err_t httpd_register_uri_handler(httpd_handle_t handle, const httpd_uri_t *uri_handler)
{
    if (uri_handler) {
        if (mock_uri_registry_count < MAX_URI_HANDLERS) {
            mock_uri_registry_entry_t *entry = &mock_uri_registry[mock_uri_registry_count];
            strncpy(entry->uri, uri_handler->uri, sizeof(entry->uri) - 1);
            entry->uri[sizeof(entry->uri) - 1] = '\0';
            entry->method = uri_handler->method;
            entry->handler = uri_handler->handler;
            entry->user_ctx = uri_handler->user_ctx;
            entry->registered = true;

            char message[MESSAGE_BUFFER_SIZE];
            const char* method_name = get_method_as_string(entry->method);
            snprintf(message, sizeof(message), "Registered URI handler %s with method %s", entry->uri, method_name);
            LOG_INFO("%s", message);

            mock_uri_registry_count++;
        }
    }
    return ESP_OK;
}

esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type)
{
    mock_httpd_resp_set_type_call_count++;
    mock_last_set_type_req = req;
    if (type) {
        strncpy(mock_last_content_type, type, sizeof(mock_last_content_type) - 1);
    }
    return ESP_OK;
}

esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *field, const char *value)
{
    mock_httpd_resp_set_hdr_call_count++;
    mock_last_set_hdr_req = req;
    if (field) {
        strncpy(mock_last_header_field, field, sizeof(mock_last_header_field) - 1);
    }
    if (value) {
        strncpy(mock_last_header_value, value, sizeof(mock_last_header_value) - 1);
    }
    // Also record into the per-header arrays so tests can assert each header set
    // by handlers that write more than one (e.g. Content-Encoding + ETag + Cache-Control).
    if (mock_header_count < MOCK_MAX_HEADERS) {
        if (field) {
            strncpy(mock_header_fields[mock_header_count], field, sizeof(mock_header_fields[0]) - 1);
        }
        if (value) {
            strncpy(mock_header_values[mock_header_count], value, sizeof(mock_header_values[0]) - 1);
        }
        mock_header_count++;
    }
    return ESP_OK;
}

esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *status)
{
    (void)req;
    if (status) {
        strncpy(mock_last_status, status, sizeof(mock_last_status) - 1);
        mock_last_status[sizeof(mock_last_status) - 1] = '\0';
    }
    return ESP_OK;
}

static int mock_find_request_header(const char *field)
{
    for (int i = 0; i < MOCK_MAX_REQUEST_HEADERS; i++) {
        if ((mock_request_header_fields[i][0] != '\0') && (strcasecmp(mock_request_header_fields[i], field) == 0)) {
            return i;
        }
    }
    return -1;
}

esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *req, const char *field, char *val, size_t val_size)
{
    (void)req;
    int i = mock_find_request_header(field);
    if ((i < 0) || (val == NULL) || (val_size == 0)) {
        return ESP_FAIL;  // header absent
    }
    strncpy(val, mock_request_header_values[i], val_size - 1);
    val[val_size - 1] = '\0';
    return ESP_OK;
}

size_t httpd_req_get_hdr_value_len(httpd_req_t *req, const char *field)
{
    (void)req;
    int i = mock_find_request_header(field);
    if (i < 0) {
        return 0;
    }
    return strlen(mock_request_header_values[i]);
}

void mock_set_request_header(const char *field, const char *value)
{
    int i = mock_find_request_header(field);
    if (i < 0) {
        for (int j = 0; (i < 0) && (j < MOCK_MAX_REQUEST_HEADERS); j++) {
            if (mock_request_header_fields[j][0] == '\0') {
                i = j;
            }
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(i >= 0, "Too many mock request headers");
    if (value == NULL) {
        memset(mock_request_header_fields[i], 0, sizeof(mock_request_header_fields[i]));
        memset(mock_request_header_values[i], 0, sizeof(mock_request_header_values[i]));
        return;
    }
    strncpy(mock_request_header_fields[i], field, sizeof(mock_request_header_fields[i]) - 1);
    strncpy(mock_request_header_values[i], value, sizeof(mock_request_header_values[i]) - 1);
}

esp_err_t httpd_sess_trigger_close(httpd_handle_t handle, int sockfd)
{
    (void)handle;
    (void)sockfd;
    mock_httpd_sess_trigger_close_call_count++;
    return ESP_OK;
}

esp_err_t httpd_queue_work(httpd_handle_t handle, httpd_work_fn_t work, void *arg)
{
    mock_httpd_queue_work_call_count++;
    mock_captured_queue_work_handle = handle;
    mock_captured_queue_work_fn = work;
    mock_captured_queue_work_arg = arg;
    return mock_httpd_queue_work_return_value;
}

int httpd_req_to_sockfd(httpd_req_t *req)
{
    (void)req;
    return 42;
}

esp_err_t httpd_resp_send(httpd_req_t *req, const char *buf, ssize_t buf_len)
{
    mock_httpd_resp_send_call_count++;
    mock_last_send_req = req;
    mock_last_send_buf = buf;
    mock_last_send_buf_len = buf_len;
    memset(mock_last_send_body, 0, sizeof(mock_last_send_body));
    if ((buf != NULL) && (buf_len > 0)) {
        size_t copy_len = (size_t)buf_len;
        if (copy_len >= sizeof(mock_last_send_body)) {
            copy_len = sizeof(mock_last_send_body) - 1;
        }
        memcpy(mock_last_send_body, buf, copy_len);
    }

    return ESP_OK;
}

static httpd_req_t mock_create_request(const char* uri, enum http_method method)
{
    httpd_req_t req = {0};
    req.handle = mock_server_handle;
    req.method = method;
    strncpy(req.uri, uri, sizeof(req.uri) - 1);
    req.uri[sizeof(req.uri) - 1] = '\0';
    req.content_len = 0;
    req.aux = NULL;
    req.user_ctx = NULL;
    return req;
}

esp_err_t mock_simulate_http_request(enum http_method method, const char* uri)
{
    char method_message[MESSAGE_BUFFER_SIZE];
    const char* method_name = get_method_as_string(method);
    snprintf(method_message, sizeof(method_message), "Invalid method: %s", method_name);
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(HTTP_ANY, method, method_message);

    char uri_message[MESSAGE_BUFFER_SIZE];
    snprintf(uri_message, sizeof(uri_message), "Invalid URI: %s", uri);
    TEST_ASSERT_NOT_NULL_MESSAGE(uri, uri_message);

    for (int i = 0; i < mock_uri_registry_count; i++) {
        mock_uri_registry_entry_t *entry = &mock_uri_registry[i];

        if (entry->registered) {
            if (entry->method == method) {
                if (strcmp(entry->uri, uri) == 0) {

                    mock_request_object = mock_create_request(uri, method);
                    mock_request_object.user_ctx = entry->user_ctx;
                    mock_current_request = &mock_request_object;

                    esp_err_t result = entry->handler(&mock_request_object);
                    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, result, "Handler returned error");

                    return ESP_OK;
                }
            }
        }
    }

    char handler_message[MESSAGE_BUFFER_SIZE];
    snprintf(handler_message, sizeof(handler_message), "No handler found for URI %s with method %s", uri, method_name);
    TEST_FAIL_MESSAGE(handler_message);
}

esp_err_t httpd_register_err_handler(httpd_handle_t handle, httpd_err_code_t error, httpd_err_handler_func_t handler)
{
    (void)handle;
    if ((error < 0) || (error >= HTTPD_ERR_CODE_MAX)) {
        return ESP_ERR_INVALID_ARG;
    }
    mock_err_handlers[error] = handler;
    return ESP_OK;
}

esp_err_t httpd_resp_send_err(httpd_req_t *req, httpd_err_code_t error, const char *msg)
{
    const char *status = "500 Internal Server Error";
    switch (error) {
        case HTTPD_400_BAD_REQUEST:
            status = "400 Bad Request";
            break;
        case HTTPD_404_NOT_FOUND:
            status = "404 Not Found";
            break;
        case HTTPD_405_METHOD_NOT_ALLOWED:
            status = "405 Method Not Allowed";
            break;
        default:
            break;
    }
    mock_last_send_err_code = error;
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/html");
    const char *body = status;
    if (msg != NULL) {
        body = msg;
    }
    return httpd_resp_send(req, body, (ssize_t)strlen(body));
}

esp_err_t mock_simulate_httpd_error(httpd_err_code_t error)
{
    mock_request_object = mock_create_request("/no-such-page", HTTP_GET);
    mock_current_request = &mock_request_object;
    if (mock_err_handlers[error] != NULL) {
        esp_err_t ret = mock_err_handlers[error](&mock_request_object, error);
        if (error == HTTPD_500_INTERNAL_SERVER_ERROR) {
            ret = ESP_FAIL;
        }
        return ret;
    }
    httpd_resp_send_err(&mock_request_object, error, NULL);
    return ESP_FAIL;
}
