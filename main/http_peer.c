#include "http_peer.h"

#include <esp_log.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>

#define HTTP_PEER_IPV4_LEN              4
#define HTTP_PEER_IPV4_MAPPED_PREFIX_LEN (HTTP_PEER_ADDR_LEN - HTTP_PEER_IPV4_LEN)

static const char *TAG = "http_peer";

// ::ffff:0:0/96, the prefix of an IPv4-mapped IPv6 address.
static const uint8_t http_peer_ipv4_mapped_prefix[HTTP_PEER_IPV4_MAPPED_PREFIX_LEN] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff,
};

esp_err_t http_peer_get_addr(httpd_req_t *req, uint8_t addr[HTTP_PEER_ADDR_LEN])
{
    memset(addr, 0, HTTP_PEER_ADDR_LEN);

    int fd = httpd_req_to_sockfd(req);
    if (fd < 0) {
        ESP_LOGW(TAG, "No socket for the request");
        return ESP_FAIL;
    }

    struct sockaddr_storage peer = {0};
    socklen_t peer_len = sizeof(peer);
    if (getpeername(fd, (struct sockaddr *)&peer, &peer_len) != 0) {
        ESP_LOGW(TAG, "getpeername failed on socket %d", fd);
        return ESP_FAIL;
    }

    // With IPv6 enabled the web server listens on an IPv6 socket, and lwIP reports an IPv4 client
    // there as an IPv4-mapped address already; the AF_INET branch covers an IPv4-only build.
    if (peer.ss_family == AF_INET6) {
        const struct sockaddr_in6 *peer6 = (const struct sockaddr_in6 *)&peer;
        memcpy(addr, &peer6->sin6_addr, HTTP_PEER_ADDR_LEN);
        return ESP_OK;
    }
    if (peer.ss_family == AF_INET) {
        const struct sockaddr_in *peer4 = (const struct sockaddr_in *)&peer;
        memcpy(addr, http_peer_ipv4_mapped_prefix, HTTP_PEER_IPV4_MAPPED_PREFIX_LEN);
        memcpy(&addr[HTTP_PEER_IPV4_MAPPED_PREFIX_LEN], &peer4->sin_addr, HTTP_PEER_IPV4_LEN);
        return ESP_OK;
    }

    ESP_LOGW(TAG, "Unexpected address family %d", peer.ss_family);
    return ESP_FAIL;
}
