#pragma once

/* Minimal stub of esp_http_server.h for the http_peer unit tests: the request and the one call
 * http_peer.c makes on it. */

typedef void *httpd_handle_t;

typedef struct httpd_req {
    httpd_handle_t handle;
} httpd_req_t;

int httpd_req_to_sockfd(httpd_req_t *req);
