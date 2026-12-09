#include "unity.h"
#include "console_log.h"

#include "host_check.h"

#include <stdio.h>
#include <string.h>

#define HOSTNAME                "WB-MGE-1DB547"
#define ALLOWED_NAMES           "mge.lab.example, Mge-2.example,,  third.example"
#define REPLY_BUF_SIZE          (HOST_CHECK_MAX_ECHO_LEN + 16)

void setUp(void)
{
}

void tearDown(void)
{
}

static void assert_allowed(const char *host)
{
    char message[200];
    snprintf(message, sizeof(message), "Host \"%s\" must be served", host);
    TEST_ASSERT_TRUE_MESSAGE(host_check_is_allowed(host, HOSTNAME, ALLOWED_NAMES), message);
}

static void assert_refused(const char *host)
{
    char message[200];
    snprintf(message, sizeof(message), "Host \"%s\" must be refused", host);
    TEST_ASSERT_FALSE_MESSAGE(host_check_is_allowed(host, HOSTNAME, ALLOWED_NAMES), message);
}

void test_host_check_serves_a_request_without_host(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - no Host header");

    TEST_ASSERT_TRUE(host_check_is_allowed(NULL, HOSTNAME, ALLOWED_NAMES));
    TEST_ASSERT_TRUE(host_check_is_allowed("", HOSTNAME, ALLOWED_NAMES));
}

void test_host_check_serves_ipv4_addresses(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - IPv4 addresses");

    assert_allowed("10.42.0.157");
    assert_allowed("10.42.0.157:80");
    assert_allowed("192.168.5.1");
    assert_allowed("127.0.0.1:18080");
    assert_allowed("0.0.0.0");
    assert_allowed("255.255.255.255");
    assert_allowed("10.42.0.157.");
}

void test_host_check_refuses_names_that_only_look_like_ipv4(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - fake IPv4 addresses");

    assert_refused("1.2.3");
    assert_refused("1.2.3.4.5");
    assert_refused("256.1.1.1");
    assert_refused("1.2.3.1000");
    assert_refused("1..2.3");
    assert_refused("1.2.3.");
    assert_refused(".1.2.3");
    assert_refused("1.2.3.4.evil.example");
    assert_refused("10.42.0.157.evil.example");
    assert_refused("0x7f.1");
    assert_refused("127.1");
    assert_refused("2130706433");
}

void test_host_check_serves_ipv6_addresses(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - IPv6 addresses");

    assert_allowed("[::1]");
    assert_allowed("[::1]:8080");
    assert_allowed("[fe80::1]");
    assert_allowed("[FE80::A:b:C]");
    assert_allowed("[::ffff:192.168.5.1]");
}

void test_host_check_refuses_bad_brackets(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - malformed brackets");

    assert_refused("[]");
    assert_refused("[::1");
    assert_refused("[evil.example]");
    assert_refused("[12345]");
    assert_refused("[::1]x");
    assert_refused("[::1]:");
    assert_refused("[::1]:80a");
}

void test_host_check_serves_the_device_names(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - device names");

    assert_allowed("WB-MGE-1DB547");
    assert_allowed("wb-mge-1db547");
    assert_allowed("wb-mge-1db547:80");
    assert_allowed("wb-mge-1db547.local");
    assert_allowed("WB-MGE-1DB547.LOCAL");
    assert_allowed("wb-mge-1db547.local.");
    assert_allowed("wb-mge-1db547.local.:8080");
    assert_allowed("localhost");
    assert_allowed("LOCALHOST:21000");
    assert_allowed("localhost.");
}

void test_host_check_refuses_other_names(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - foreign names");

    assert_refused("evil.example");
    assert_refused("evil.example:80");
    assert_refused("wb-mge-1db547.evil.example");
    assert_refused("wb-mge-1db547.localx");
    assert_refused("xwb-mge-1db547");
    assert_refused("wb-mge-1db547x.local");
    assert_refused("wb-mge-1db54.local");
    assert_refused(".local");
    assert_refused("local");
    assert_refused("localhost.evil.example");
    assert_refused("evil.localhost");
    assert_refused(".");
    assert_refused(":80");
    assert_refused("evil.example:");
    assert_refused("evil.example:http");
    assert_refused("evil.example:80:80");
}

void test_host_check_serves_allowed_names(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - allowed names");

    assert_allowed("mge.lab.example");
    assert_allowed("MGE.LAB.EXAMPLE.");
    assert_allowed("mge-2.example:8080");
    assert_allowed("third.example");

    assert_refused("lab.example");
    assert_refused("mge.lab.example.evil");
    assert_refused("mge-3.example");
    assert_refused("third");
}

void test_host_check_without_hostname_or_list(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - nothing configured");

    TEST_ASSERT_TRUE(host_check_is_allowed("10.0.2.15", NULL, NULL));
    TEST_ASSERT_TRUE(host_check_is_allowed("localhost", "", ""));
    TEST_ASSERT_FALSE(host_check_is_allowed("evil.example", NULL, NULL));
    TEST_ASSERT_FALSE(host_check_is_allowed(".local", "", ""));
    TEST_ASSERT_FALSE(host_check_is_allowed("evil.example", HOSTNAME, ", ,"));
}

void test_host_check_refuses_an_overlong_host(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_is_allowed() - overlong Host");

    char host[HOST_CHECK_MAX_HOST_LEN + 2];
    memset(host, '1', sizeof(host) - 1);
    host[sizeof(host) - 1] = '\0';
    memcpy(host, "127.0.0.1:", strlen("127.0.0.1:"));

    TEST_ASSERT_FALSE(host_check_is_allowed(host, HOSTNAME, ALLOWED_NAMES));
}

void test_host_check_name_for_reply_drops_the_port_and_dot(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_name_for_reply() - name only");

    char out[REPLY_BUF_SIZE];

    host_check_name_for_reply("evil.example:8080", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("evil.example", out);

    host_check_name_for_reply("Evil.Example.", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("Evil.Example", out);

    host_check_name_for_reply("[fe80::1]:80", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("fe80::1", out);
}

void test_host_check_name_for_reply_shows_only_printable_ascii(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_name_for_reply() - printable ASCII");

    char out[REPLY_BUF_SIZE];

    host_check_name_for_reply("evil\xff" "name\x01.example", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("evil?name?.example", out);

    host_check_name_for_reply("evil.example:http", out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("evil.example:http", out);
}

void test_host_check_name_for_reply_is_cut(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test host_check_name_for_reply() - length limits");

    char host[HOST_CHECK_MAX_ECHO_LEN * 2];
    memset(host, 'a', sizeof(host) - 1);
    host[sizeof(host) - 1] = '\0';

    char out[REPLY_BUF_SIZE];
    host_check_name_for_reply(host, out, sizeof(out));
    TEST_ASSERT_EQUAL_size_t(HOST_CHECK_MAX_ECHO_LEN, strlen(out));

    char small[8];
    host_check_name_for_reply(host, small, sizeof(small));
    TEST_ASSERT_EQUAL_STRING("aaaaaaa", small);

    host_check_name_for_reply(NULL, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("", out);
}

static void assert_origin_allowed(const char *origin, const char *host)
{
    char message[300];
    snprintf(message, sizeof(message), "Origin \"%s\" with Host \"%s\" must be let through", origin, host);
    TEST_ASSERT_TRUE_MESSAGE(host_check_origin_is_allowed(origin, host), message);
}

static void assert_origin_refused(const char *origin, const char *host)
{
    char message[300];
    snprintf(message, sizeof(message), "Origin \"%s\" with Host \"%s\" must be refused", origin, host);
    TEST_ASSERT_FALSE_MESSAGE(host_check_origin_is_allowed(origin, host), message);
}

void test_origin_check_lets_through_a_request_without_origin(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - scripts send no Origin");

    TEST_ASSERT_TRUE(host_check_origin_is_allowed(NULL, "10.42.0.157"));
    TEST_ASSERT_TRUE(host_check_origin_is_allowed("", "10.42.0.157"));
    TEST_ASSERT_TRUE(host_check_origin_is_allowed(NULL, NULL));
}

void test_origin_check_lets_through_the_device_own_pages(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - the page and the request name the same host");

    assert_origin_allowed("http://10.42.0.157", "10.42.0.157");
    assert_origin_allowed("http://10.42.0.157:8080", "10.42.0.157:8080");
    assert_origin_allowed("http://127.0.0.1:18080", "127.0.0.1:18080");
    assert_origin_allowed("http://WB-MGE-1DB547.local", "wb-mge-1db547.local.");
    assert_origin_allowed("http://[fe80::1]:8080", "[FE80::1]:8080");
    assert_origin_allowed("http://mge.lab.example", "mge.lab.example");
}

// A proxy in front of the device may serve it over HTTPS and on another port.
void test_origin_check_ignores_the_scheme_and_the_ports(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - scheme and ports are not compared");

    assert_origin_allowed("https://mge.lab.example", "mge.lab.example");
    assert_origin_allowed("https://mge.lab.example:8443", "mge.lab.example:80");
    assert_origin_allowed("http://localhost:5173", "localhost:21000");
}

void test_origin_check_refuses_other_sites(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - a page of another site is refused");

    assert_origin_refused("http://evil.example", "10.42.0.157");
    assert_origin_refused("http://10.42.0.1", "10.42.0.157");
    assert_origin_refused("http://10.42.0.157.evil.example", "10.42.0.157");
    assert_origin_refused("http://evil.example", "evil.example.wb-mge-1db547");
    assert_origin_refused("http://[fe80::2]", "[fe80::1]");
}

void test_origin_check_refuses_what_is_not_an_origin(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - null and malformed values are refused");

    assert_origin_refused("null", "10.42.0.157");
    assert_origin_refused("10.42.0.157", "10.42.0.157");
    assert_origin_refused("http://", "10.42.0.157");
    assert_origin_refused("http://user@10.42.0.157", "10.42.0.157");
    assert_origin_refused("http://10.42.0.157/path", "10.42.0.157");
    assert_origin_refused("http://10.42.0.157:port", "10.42.0.157");
    assert_origin_refused("http://[fe80::1", "[fe80::1]");
}

void test_origin_check_refuses_an_origin_without_host(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - every browser sends Host with Origin");

    assert_origin_refused("http://10.42.0.157", NULL);
    assert_origin_refused("http://10.42.0.157", "");
}

void test_origin_check_refuses_overlong_values(void)
{
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test Origin check - overlong values are refused as they are");

    char name[HOST_CHECK_MAX_ORIGIN_LEN + 2];
    memset(name, 'a', sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    char origin[sizeof(name) + 8];
    snprintf(origin, sizeof(origin), "http://%s", name);
    TEST_ASSERT_FALSE(host_check_origin_is_allowed(origin, name));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_host_check_serves_a_request_without_host);
    RUN_TEST(test_host_check_serves_ipv4_addresses);
    RUN_TEST(test_host_check_refuses_names_that_only_look_like_ipv4);
    RUN_TEST(test_host_check_serves_ipv6_addresses);
    RUN_TEST(test_host_check_refuses_bad_brackets);
    RUN_TEST(test_host_check_serves_the_device_names);
    RUN_TEST(test_host_check_refuses_other_names);
    RUN_TEST(test_host_check_serves_allowed_names);
    RUN_TEST(test_host_check_without_hostname_or_list);
    RUN_TEST(test_host_check_refuses_an_overlong_host);
    RUN_TEST(test_host_check_name_for_reply_drops_the_port_and_dot);
    RUN_TEST(test_host_check_name_for_reply_shows_only_printable_ascii);
    RUN_TEST(test_host_check_name_for_reply_is_cut);
    RUN_TEST(test_origin_check_lets_through_a_request_without_origin);
    RUN_TEST(test_origin_check_lets_through_the_device_own_pages);
    RUN_TEST(test_origin_check_ignores_the_scheme_and_the_ports);
    RUN_TEST(test_origin_check_refuses_other_sites);
    RUN_TEST(test_origin_check_refuses_what_is_not_an_origin);
    RUN_TEST(test_origin_check_refuses_an_origin_without_host);
    RUN_TEST(test_origin_check_refuses_overlong_values);

    return UNITY_END();
}
