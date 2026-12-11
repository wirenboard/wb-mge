#pragma once

/* Minimal stub of esp_http_server.h for the json_utils unit tests: the request type and the few
 * response helpers json_utils.c calls. The mock records the response it was given. */

#include <stdbool.h>                    /* json_utils.c gets bool through this header chain */
#include <stddef.h>
#include <sys/types.h>
#include "esp_err.h"

typedef void *httpd_handle_t;

typedef struct httpd_req {
    httpd_handle_t handle;
    unsigned int   content_len;         /* size_t in IDF, 32 bits on the ESP32 like this */
} httpd_req_t;

int httpd_req_recv(httpd_req_t *req, char *buf, size_t buf_len);
esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type);
esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *field, const char *value);
esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *status);
esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *str);
