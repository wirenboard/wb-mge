#include "http_peer.h"
#include <string.h>

/* Address http_peer_get_addr() reports for the next requests; all zero until a test sets one. */
static uint8_t mock_peer_addr[HTTP_PEER_ADDR_LEN];

void mock_http_peer_reset(void)
{
    memset(mock_peer_addr, 0, sizeof(mock_peer_addr));
}

/* Make the next requests come from ::ffff:192.168.0.<last_byte>. */
void mock_http_peer_set_ipv4_client(uint8_t last_byte)
{
    static const uint8_t prefix[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 192, 168, 0};

    memcpy(mock_peer_addr, prefix, sizeof(prefix));
    mock_peer_addr[HTTP_PEER_ADDR_LEN - 1] = last_byte;
}

esp_err_t http_peer_get_addr(httpd_req_t *req, uint8_t addr[HTTP_PEER_ADDR_LEN])
{
    (void)req;
    memcpy(addr, mock_peer_addr, HTTP_PEER_ADDR_LEN);
    return ESP_OK;
}
