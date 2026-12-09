#include "esp_http_server.h"
#include <string.h>

#define MOCK_HDR_COUNT          4
#define MOCK_HDR_TEXT_LEN       64
#define MOCK_BODY_LEN           512

typedef struct {
    char field[MOCK_HDR_TEXT_LEN];
    char value[MOCK_HDR_TEXT_LEN];
} mock_hdr_t;

static mock_hdr_t mock_hdrs[MOCK_HDR_COUNT];
static int mock_hdr_count = 0;
static char mock_type[MOCK_HDR_TEXT_LEN];
static char mock_status[MOCK_HDR_TEXT_LEN];
static char mock_body[MOCK_BODY_LEN];
static const char *mock_request_body = NULL;
static size_t mock_request_offset = 0;

void mock_esp_http_server_reset(void)
{
    memset(mock_hdrs, 0, sizeof(mock_hdrs));
    mock_hdr_count = 0;
    mock_type[0] = '\0';
    mock_status[0] = '\0';
    mock_body[0] = '\0';
    mock_request_body = NULL;
    mock_request_offset = 0;
}

/* Value of the response header set under this name, NULL when none was. */
const char *mock_esp_http_server_header(const char *field)
{
    for (int i = 0; i < mock_hdr_count; i++) {
        if (strcmp(mock_hdrs[i].field, field) == 0) {
            return mock_hdrs[i].value;
        }
    }
    return NULL;
}

const char *mock_esp_http_server_type(void)
{
    return mock_type;
}

const char *mock_esp_http_server_status(void)
{
    return mock_status;
}

const char *mock_esp_http_server_body(void)
{
    return mock_body;
}

/* Body the next httpd_req_recv() calls hand out; NULL makes them fail. */
void mock_esp_http_server_set_request_body(const char *body)
{
    mock_request_body = body;
    mock_request_offset = 0;
}

int httpd_req_recv(httpd_req_t *req, char *buf, size_t buf_len)
{
    (void)req;
    if (mock_request_body == NULL) {
        return -1;
    }
    size_t left = strlen(mock_request_body) - mock_request_offset;
    size_t len = (left < buf_len) ? left : buf_len;
    memcpy(buf, mock_request_body + mock_request_offset, len);
    mock_request_offset += len;
    return (int)len;
}

esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type)
{
    (void)req;
    strncpy(mock_type, type, sizeof(mock_type) - 1);
    return ESP_OK;
}

esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *field, const char *value)
{
    (void)req;
    if (mock_hdr_count < MOCK_HDR_COUNT) {
        strncpy(mock_hdrs[mock_hdr_count].field, field, MOCK_HDR_TEXT_LEN - 1);
        strncpy(mock_hdrs[mock_hdr_count].value, value, MOCK_HDR_TEXT_LEN - 1);
        mock_hdr_count++;
    }
    return ESP_OK;
}

esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *status)
{
    (void)req;
    strncpy(mock_status, status, sizeof(mock_status) - 1);
    return ESP_OK;
}

esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *str)
{
    (void)req;
    strncpy(mock_body, str, sizeof(mock_body) - 1);
    return ESP_OK;
}
