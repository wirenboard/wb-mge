#pragma once

#include <esp_err.h>
#include <esp_http_server.h>
#include <stdint.h>

#define HTTP_PEER_ADDR_LEN              16

// Writes the address of the client that sent the request as 16 bytes of an IPv6 address; an IPv4
// client is written as the IPv4-mapped address ::ffff:a.b.c.d. On failure the buffer is zeroed.
esp_err_t http_peer_get_addr(httpd_req_t *req, uint8_t addr[HTTP_PEER_ADDR_LEN]);
