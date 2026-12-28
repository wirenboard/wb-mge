#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>
#include "esp_err.h"

#define MESSAGE_BUFFER_SIZE                     300

#define HTTPD_MAX_URI_LEN                       100
// Mirror main/http_server.c (bumped 32 -> 40 for the per-port mode/send/cache handlers).
#define MAX_URI_HANDLERS                        40

#define STACK_SIZE                              (1024 * 6)
#define MAX_OPEN_SOCKETS                        12
#define WEB_PORT_DEFAULT                        80

typedef void* httpd_handle_t;
typedef void (*httpd_free_ctx_fn_t)(void *ctx);
typedef esp_err_t (*httpd_close_func_t)(httpd_handle_t hd, int sockfd);
typedef esp_err_t (*httpd_uri_match_func_t)(const char *reference_uri, const char *uri_to_match, size_t match_upto);
typedef int BaseType_t;
typedef esp_err_t (*httpd_open_func_t)(httpd_handle_t hd, int sockfd);

enum http_method
{
    HTTP_OPTIONS = 0,
    HTTP_GET,
    HTTP_HEAD,
    HTTP_POST,
    HTTP_PUT,
    HTTP_PATCH,
    HTTP_DELETE,
    HTTP_ANY
};

static inline const char* get_method_as_string(enum http_method method)
{
    switch (method) {
        case HTTP_OPTIONS: return "OPTIONS";
        case HTTP_GET:    return "GET";
        case HTTP_HEAD:   return "HEAD";
        case HTTP_POST:   return "POST";
        case HTTP_PUT:    return "PUT";
        case HTTP_PATCH:  return "PATCH";
        case HTTP_DELETE: return "DELETE";
        case HTTP_ANY:    return "ANY";
        default:         return "UNKNOWN";
    }
}

typedef struct httpd_req httpd_req_t;

typedef struct httpd_config {
    unsigned    task_priority;
    size_t      stack_size;
    BaseType_t  core_id;
    uint32_t    task_caps;
    uint16_t    server_port;
    uint16_t    ctrl_port;
    uint16_t    max_open_sockets;
    uint16_t    max_uri_handlers;
    uint16_t    max_resp_headers;
    uint16_t    backlog_conn;
    bool        lru_purge_enable;
    uint16_t    recv_wait_timeout;
    uint16_t    send_wait_timeout;
    void * global_user_ctx;
    httpd_free_ctx_fn_t global_user_ctx_free_fn;
    httpd_open_func_t open_fn;
    httpd_close_func_t close_fn;
    httpd_uri_match_func_t uri_match_fn;
    bool enable_so_linger;
    int linger_timeout;
} httpd_config_t;

typedef struct httpd_uri {
    const char *uri;
    enum http_method  method;
    esp_err_t (*handler)(httpd_req_t *r);
    void *user_ctx;
    bool is_websocket;
} httpd_uri_t;

struct httpd_req {
    httpd_handle_t handle;
    int method;
    char uri[HTTPD_MAX_URI_LEN];
    size_t content_len;
    void *aux;
    void *user_ctx;
};

/* recv_wait_timeout is deliberately NOT the value http_server.c assigns (HTTP_RECV_WAIT_TIMEOUT_S):
 * the test asserts that the server sets that field itself, and a default equal to it would let the
 * assertion pass even with the assignment deleted — which is exactly the regression that would move
 * the OTA stall limit derived from it. */
#define MOCK_HTTPD_UNSET_RECV_WAIT_TIMEOUT  99

#define HTTPD_DEFAULT_CONFIG() {                \
    .task_priority      = 5,                    \
    .stack_size         = STACK_SIZE,           \
    .core_id            = -1,                   \
    .server_port        = WEB_PORT_DEFAULT,     \
    .ctrl_port          = 32768,                \
    .max_open_sockets   = MAX_OPEN_SOCKETS,     \
    .max_uri_handlers   = MAX_URI_HANDLERS,     \
    .max_resp_headers   = 8,                    \
    .backlog_conn       = 5,                    \
    .lru_purge_enable   = false,                \
    .recv_wait_timeout  = MOCK_HTTPD_UNSET_RECV_WAIT_TIMEOUT,  \
    .send_wait_timeout  = 5,                    \
    .global_user_ctx = NULL,                    \
    .global_user_ctx_free_fn = NULL,            \
    .open_fn = NULL,                            \
    .close_fn = NULL,                           \
    .uri_match_fn = NULL                        \
}

extern int mock_httpd_stop_call_count;
extern esp_err_t mock_httpd_stop_return_value;
extern httpd_handle_t mock_captured_httpd_stop_handle;

extern int mock_httpd_start_call_count;
extern int mock_wifi_scan_init_call_count;
extern int mock_auth_init_call_count;
extern esp_err_t mock_httpd_start_return_value;
extern esp_err_t mock_wifi_scan_init_return_value;
extern esp_err_t mock_auth_init_return_value;
// Whether the request comes with a live session (or no password is set); without one the auth mock
// answers 401 as the real check does.
extern bool mock_auth_has_session;
extern httpd_config_t mock_captured_config;
extern httpd_handle_t mock_server_handle;

extern int mock_auth_login_handler_called;
extern int mock_auth_session_check_handler_called;
extern int mock_auth_logout_handler_called;
extern int mock_ota_update_post_handler_called;
extern int mock_info_get_handler_called;
extern int mock_settings_get_handler_called;
extern int mock_settings_post_handler_called;
extern int mock_cmd_post_handler_called;
extern int mock_wifi_scan_start_handler_called;
extern int mock_wifi_scan_results_handler_called;
extern int mock_ap_clients_get_handler_called;
extern int mock_uptime_get_handler_called;
extern int mock_wb_test_get_handler_called;
extern int mock_wb_test_post_handler_called;
extern int mock_hostname_get_handler_called;

extern int mock_httpd_resp_set_type_call_count;
extern int mock_httpd_resp_set_hdr_call_count;
extern int mock_httpd_resp_send_call_count;
extern char mock_last_content_type[128];
extern char mock_last_header_field[128];
extern char mock_last_header_value[128];
extern const char* mock_last_send_buf;
extern ssize_t mock_last_send_buf_len;
extern httpd_req_t* mock_last_set_type_req;
extern httpd_req_t* mock_last_set_hdr_req;
extern httpd_req_t* mock_last_send_req;
extern httpd_req_t* mock_current_request;

// Records every header set on the response so multi-header handlers (e.g. the
// shell assets that set Content-Encoding + ETag + Cache-Control) can be asserted
// individually instead of only inspecting the last header written.
#define MOCK_MAX_HEADERS    16
extern char mock_header_fields[MOCK_MAX_HEADERS][128];
extern char mock_header_values[MOCK_MAX_HEADERS][256];
extern int  mock_header_count;

// Response status set via httpd_resp_set_status (defaults to "200 OK").
extern char mock_last_status[64];

// Request headers seen by httpd_req_get_hdr_value_str/_len, matched by name regardless of case.
// A NULL value removes the header; mock_httpd_reset() removes them all.
#define MOCK_MAX_REQUEST_HEADERS 4
void mock_set_request_header(const char *field, const char *value);

// Copy of the body of the last httpd_resp_send(): the buffer itself may be gone by the time a
// test looks at it.
extern char mock_last_send_body[1024];

extern int mock_httpd_sess_trigger_close_call_count;
size_t httpd_req_get_hdr_value_len(httpd_req_t *r, const char *field);
esp_err_t httpd_sess_trigger_close(httpd_handle_t handle, int sockfd);

typedef void (*httpd_work_fn_t)(void *arg);
// What the last httpd_queue_work() was given; it returns mock_httpd_queue_work_return_value.
extern int mock_httpd_queue_work_call_count;
extern esp_err_t mock_httpd_queue_work_return_value;
extern httpd_handle_t mock_captured_queue_work_handle;
extern httpd_work_fn_t mock_captured_queue_work_fn;
extern void *mock_captured_queue_work_arg;
esp_err_t httpd_queue_work(httpd_handle_t handle, httpd_work_fn_t work, void *arg);
int httpd_req_to_sockfd(httpd_req_t *r);

typedef struct {
    char uri[HTTPD_MAX_URI_LEN];
    enum http_method method;
    esp_err_t (*handler)(httpd_req_t *r);
    void *user_ctx;
    bool registered;
} mock_uri_registry_entry_t;

extern mock_uri_registry_entry_t mock_uri_registry[MAX_URI_HANDLERS];
extern int mock_uri_registry_count;

esp_err_t mock_simulate_http_request(enum http_method method, const char* uri);

void esp_http_server_init(void);
void mock_handlers_reset(void);

esp_err_t httpd_start(httpd_handle_t *handle, const httpd_config_t *config);
esp_err_t httpd_stop(httpd_handle_t handle);
esp_err_t httpd_register_uri_handler(httpd_handle_t handle, const httpd_uri_t *uri_handler);

esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *type);
esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *field, const char *value);
esp_err_t httpd_resp_send(httpd_req_t *r, const char *buf, ssize_t buf_len);
esp_err_t httpd_resp_set_status(httpd_req_t *r, const char *status);

// The errors httpd answers by itself, in the order of esp_http_server.h.
typedef enum {
    HTTPD_500_INTERNAL_SERVER_ERROR = 0,
    HTTPD_501_METHOD_NOT_IMPLEMENTED,
    HTTPD_505_VERSION_NOT_SUPPORTED,
    HTTPD_400_BAD_REQUEST,
    HTTPD_401_UNAUTHORIZED,
    HTTPD_403_FORBIDDEN,
    HTTPD_404_NOT_FOUND,
    HTTPD_405_METHOD_NOT_ALLOWED,
    HTTPD_408_REQ_TIMEOUT,
    HTTPD_411_LENGTH_REQUIRED,
    HTTPD_414_URI_TOO_LONG,
    HTTPD_431_REQ_HDR_FIELDS_TOO_LARGE,
    HTTPD_ERR_CODE_MAX
} httpd_err_code_t;

typedef esp_err_t (*httpd_err_handler_func_t)(httpd_req_t *req, httpd_err_code_t error);
esp_err_t httpd_register_err_handler(httpd_handle_t handle, httpd_err_code_t error, httpd_err_handler_func_t handler);
esp_err_t httpd_resp_send_err(httpd_req_t *req, httpd_err_code_t error, const char *msg);

extern httpd_err_handler_func_t mock_err_handlers[HTTPD_ERR_CODE_MAX];
// The code of the last httpd_resp_send_err(), HTTPD_ERR_CODE_MAX if there was none.
extern httpd_err_code_t mock_last_send_err_code;
// What httpd does when it meets one of its own errors before any handler runs: the registered
// error handler if there is one, else its default reply. Returns what httpd would act on:
// ESP_FAIL closes the connection.
esp_err_t mock_simulate_httpd_error(httpd_err_code_t error);
esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *r, const char *field, char *val, size_t val_size);
