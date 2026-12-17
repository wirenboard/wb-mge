#include "unity.h"
#include "console_log.h"

#include "http_peer.h"

#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>

#define TEST_SOCKFD             5
#define TEST_FILL_BYTE          0xAA

// The login limiter keeps one count per client by this address: a wrong or a constant address
// would make every client share one count, and anybody's wrong guesses would lock the owner out.

static int mock_sockfd = TEST_SOCKFD;
static int mock_getpeername_result = 0;
static int mock_getpeername_fd = -1;
static int mock_getpeername_called = 0;
static struct sockaddr_storage mock_peer;

int httpd_req_to_sockfd(httpd_req_t *req)
{
    (void)req;
    return mock_sockfd;
}

int getpeername(int s, struct sockaddr *name, socklen_t *namelen)
{
    mock_getpeername_called++;
    mock_getpeername_fd = s;
    if (mock_getpeername_result != 0) {
        return mock_getpeername_result;
    }
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(sizeof(mock_peer), *namelen);
    memcpy(name, &mock_peer, sizeof(mock_peer));
    *namelen = sizeof(mock_peer);
    return 0;
}

static void set_ipv4_peer(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
    struct sockaddr_in *peer4 = (struct sockaddr_in *)&mock_peer;
    memset(&mock_peer, 0, sizeof(mock_peer));
    peer4->sin_family = AF_INET;
    uint8_t bytes[4] = {a, b, c, d};
    memcpy(&peer4->sin_addr, bytes, sizeof(bytes));
}

static void set_ipv6_peer(const uint8_t addr[HTTP_PEER_ADDR_LEN])
{
    struct sockaddr_in6 *peer6 = (struct sockaddr_in6 *)&mock_peer;
    memset(&mock_peer, 0, sizeof(mock_peer));
    peer6->sin6_family = AF_INET6;
    memcpy(&peer6->sin6_addr, addr, HTTP_PEER_ADDR_LEN);
}

static esp_err_t get_addr(uint8_t addr[HTTP_PEER_ADDR_LEN])
{
    httpd_req_t req = {0};
    memset(addr, TEST_FILL_BYTE, HTTP_PEER_ADDR_LEN);
    return http_peer_get_addr(&req, addr);
}

static void assert_all_zero(const uint8_t addr[HTTP_PEER_ADDR_LEN])
{
    static const uint8_t zero[HTTP_PEER_ADDR_LEN] = {0};
    TEST_ASSERT_EQUAL_UINT8_ARRAY_MESSAGE(zero, addr, HTTP_PEER_ADDR_LEN, "a failure must leave the zero address");
}

void setUp(void)
{
    mock_sockfd = TEST_SOCKFD;
    mock_getpeername_result = 0;
    mock_getpeername_fd = -1;
    mock_getpeername_called = 0;
    memset(&mock_peer, 0, sizeof(mock_peer));
}

void tearDown(void)
{
}

void test_http_peer_copies_an_ipv6_peer_as_it_is(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test http_peer - an IPv6 client is its own address");

    static const uint8_t expected[HTTP_PEER_ADDR_LEN] = {
        0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x01,
    };
    set_ipv6_peer(expected);
    uint8_t addr[HTTP_PEER_ADDR_LEN];

    TEST_ASSERT_EQUAL(ESP_OK, get_addr(addr));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, addr, HTTP_PEER_ADDR_LEN);
    TEST_ASSERT_EQUAL_MESSAGE(TEST_SOCKFD, mock_getpeername_fd, "the socket of the request is asked");
}

void test_http_peer_maps_an_ipv4_peer_into_ipv6(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test http_peer - an IPv4 client becomes ::ffff:a.b.c.d");

    static const uint8_t expected[HTTP_PEER_ADDR_LEN] = {
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 10, 0, 2, 2,
    };
    set_ipv4_peer(10, 0, 2, 2);
    uint8_t addr[HTTP_PEER_ADDR_LEN];

    TEST_ASSERT_EQUAL(ESP_OK, get_addr(addr));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, addr, HTTP_PEER_ADDR_LEN);
}

void test_http_peer_tells_two_clients_apart(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test http_peer - two clients get two addresses");

    uint8_t first[HTTP_PEER_ADDR_LEN];
    uint8_t second[HTTP_PEER_ADDR_LEN];
    set_ipv4_peer(192, 168, 0, 10);
    TEST_ASSERT_EQUAL(ESP_OK, get_addr(first));
    set_ipv4_peer(192, 168, 0, 20);
    TEST_ASSERT_EQUAL(ESP_OK, get_addr(second));

    TEST_ASSERT_NOT_EQUAL(0, memcmp(first, second, HTTP_PEER_ADDR_LEN));
}

void test_http_peer_fails_without_a_socket(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test http_peer - no socket for the request");

    mock_sockfd = -1;
    uint8_t addr[HTTP_PEER_ADDR_LEN];

    TEST_ASSERT_EQUAL(ESP_FAIL, get_addr(addr));
    assert_all_zero(addr);
    TEST_ASSERT_EQUAL_MESSAGE(0, mock_getpeername_called, "there is no socket to ask");
}

void test_http_peer_fails_when_getpeername_fails(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test http_peer - getpeername() fails");

    set_ipv4_peer(10, 0, 2, 2);
    mock_getpeername_result = -1;
    uint8_t addr[HTTP_PEER_ADDR_LEN];

    TEST_ASSERT_EQUAL(ESP_FAIL, get_addr(addr));
    assert_all_zero(addr);
}

void test_http_peer_fails_on_an_unknown_address_family(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test http_peer - an address family other than IPv4 and IPv6");

    set_ipv4_peer(10, 0, 2, 2);
    mock_peer.ss_family = 1;                // AF_UNIX
    uint8_t addr[HTTP_PEER_ADDR_LEN];

    TEST_ASSERT_EQUAL(ESP_FAIL, get_addr(addr));
    assert_all_zero(addr);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_http_peer_copies_an_ipv6_peer_as_it_is);
    RUN_TEST(test_http_peer_maps_an_ipv4_peer_into_ipv6);
    RUN_TEST(test_http_peer_tells_two_clients_apart);
    RUN_TEST(test_http_peer_fails_without_a_socket);
    RUN_TEST(test_http_peer_fails_when_getpeername_fails);
    RUN_TEST(test_http_peer_fails_on_an_unknown_address_family);

    return UNITY_END();
}
