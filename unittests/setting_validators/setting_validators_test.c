#include "unity.h"
#include "console_log.h"

#include "setting_validators.h"
#include "setting_items.h"

#include "esp_efuse.h"
#include "esp_mac.h"

#include <stdio.h>
#include <string.h>

#define TEST_BUFFER_SIZE                    300

// Storage backend for the settings table: every read misses, which makes
// setting_items_read() fall back to the EFFECTIVE default — the dynamically generated
// one for hostname/ap_ssid/ap_pass. Writes are accepted so init still succeeds.
static bool stub_has_key(const char *key)
{
    (void)key;
    return false;
}

static esp_err_t stub_write_str(const char *key, const char *value)
{
    (void)key;
    (void)value;
    return ESP_OK;
}

static esp_err_t stub_read_str(const char *key, char *value)
{
    (void)key;
    (void)value;
    return ESP_ERR_NOT_FOUND;
}

static const setting_storage_iface_t stub_storage = {
    .has_key = stub_has_key,
    .write_str = stub_write_str,
    .read_str = stub_read_str,
    .erase_key = NULL,
};

void setUp(void)
{

}

void tearDown(void)
{

}

// Test validate_hostname function
void test_validate_hostname(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_hostname function");
    LOG_MESSAGE();

    // Valid hostnames
    TEST_ASSERT_TRUE_MESSAGE(validate_hostname("WB-MGE"), "Simple hostname should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_hostname("device123"), "Alphanumeric hostname should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_hostname("test-device-01"), "Hostname with hyphens should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_hostname("A"), "Single character hostname should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_hostname("1234567890123456789012345678901"), "31-character hostname should be valid");

    // Invalid hostnames
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname(NULL), "NULL hostname should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname(""), "Empty hostname should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname("12345678901234567890123456789012"), "32-character hostname should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname("host.name"), "Hostname with dots should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname("host_name"), "Hostname with underscores should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname("host name"), "Hostname with spaces should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname("host@name"), "Hostname with special characters should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_hostname("host{name"), "Hostname with brace character should be invalid");
}

void test_validate_allowed_hosts(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_allowed_hosts function");
    LOG_MESSAGE();

    TEST_ASSERT_TRUE_MESSAGE(validate_allowed_hosts(""), "No extra names should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_allowed_hosts("mge.lab.example"), "A DNS name should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_allowed_hosts("mge"), "A single label should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_allowed_hosts("mge.lab.example, Mge-2.example"),
                             "Names separated by a comma and a space should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_allowed_hosts(" a.example,b.example  c-1.example ,"),
                             "Commas and spaces in any mix should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_allowed_hosts("10.0.0.1"), "Digits-only labels should be valid");

    char longest[SETTING_ITEM_MAX_STR_LEN];
    memset(longest, 'a', sizeof(longest) - 1);
    longest[sizeof(longest) - 1] = '\0';
    longest[31] = '.';
    TEST_ASSERT_TRUE_MESSAGE(validate_allowed_hosts(longest), "63 characters should be valid");

    char too_long[SETTING_ITEM_MAX_STR_LEN + 1];
    memset(too_long, 'a', sizeof(too_long) - 1);
    too_long[sizeof(too_long) - 1] = '\0';
    too_long[31] = '.';
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts(too_long), "64 characters should be invalid");

    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts(NULL), "NULL should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("bad name!"), "Punctuation should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("mge..example"), "An empty label should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts(".mge.example"), "A leading dot should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("mge.example."), "A trailing dot should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("-mge.example"), "A label starting with a hyphen should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("mge-.example"), "A label ending with a hyphen should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("mge_1.example"), "An underscore should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("http://mge.example"), "A URL should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("mge.example:8080"), "A port should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("[::1]"), "An IPv6 address should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_allowed_hosts("mge.example;other.example"), "A semicolon should be invalid");
}

// Test validate_ssid function
void test_validate_ssid(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_ssid function");
    LOG_MESSAGE();

    // Valid SSIDs
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid("WB-MGE"), "Simple SSID should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid("wifi123"), "Alphanumeric SSID should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid("test-wifi-01"), "SSID with hyphens should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid("1234567890123456789012345678901"), "31-character SSID should be valid");

    // Invalid SSIDs
    TEST_ASSERT_FALSE_MESSAGE(validate_ssid(NULL), "NULL SSID should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ssid(""), "Empty SSID should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ssid("12345678901234567890123456789012"), "32-character SSID should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ssid("wifi\tssid"), "SSID with tab should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ssid("wifi\x7Fssid"), "SSID with extended ASCII should be invalid");
}

// Test validate_ssid printable-range boundary characters (0x20 space, 0x7E '~')
void test_validate_ssid_printable_range_boundaries(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_ssid - inclusive printable-range boundaries 0x20 and 0x7E");
    LOG_MESSAGE();

    // Inclusive lower bound: space (0x20) is the lowest allowed printable char
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid("my ssid"), "SSID with space (0x20) must be valid (inclusive lower bound)");
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid(" "), "Single space (0x20) must be valid (inclusive lower bound)");

    // Inclusive upper bound: tilde (0x7E) is the highest allowed printable char
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid("wifi~ssid"), "SSID with tilde (0x7E) must be valid (inclusive upper bound)");
    TEST_ASSERT_TRUE_MESSAGE(validate_ssid("~"), "Single tilde (0x7E) must be valid (inclusive upper bound)");

    // Just outside the bounds must be rejected
    TEST_ASSERT_FALSE_MESSAGE(validate_ssid("wifi\x1Fssid"), "SSID with 0x1F (just below space) must be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ssid("wifi\x7Fssid"), "SSID with 0x7F (just above tilde) must be invalid");
}

// Test validate_sta_ssid function
void test_validate_sta_ssid(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_sta_ssid function");
    LOG_MESSAGE();

    // The empty string is the factory default for sta_ssid ("no station network
    // configured"), so it must be accepted or the device rejects its own defaults
    TEST_ASSERT_TRUE_MESSAGE(validate_sta_ssid(""), "Empty station SSID should be valid (no station network configured)");

    // Non-empty values follow exactly the same rules as the AP SSID
    TEST_ASSERT_TRUE_MESSAGE(validate_sta_ssid("Station-SSID"), "Simple station SSID should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_sta_ssid("1234567890123456789012345678901"), "31-character station SSID should be valid");

    TEST_ASSERT_FALSE_MESSAGE(validate_sta_ssid(NULL), "NULL station SSID should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_sta_ssid("12345678901234567890123456789012"), "32-character station SSID should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_sta_ssid("wifi\x19ssid"), "Station SSID with control character (0x19) should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_sta_ssid("wifi\x7Fssid"), "Station SSID with character above 0x7E should be invalid");
}

// Test validate_port function
void test_validate_port(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_port function");
    LOG_MESSAGE();

    // Valid ports
    TEST_ASSERT_TRUE_MESSAGE(validate_port("1"), "Port 1 should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_port("80"), "Port 80 should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_port("443"), "Port 443 should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_port("8080"), "Port 8080 should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_port("65535"), "Port 65535 should be valid");

    // Invalid ports
    TEST_ASSERT_FALSE_MESSAGE(validate_port(NULL), "NULL port should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port(""), "Empty port should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port("0"), "Port 0 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port("65536"), "Port 65536 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port("-1"), "Negative port should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port("abc"), "Non-numeric port should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port("80.5"), "Decimal port should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port("80a"), "Port with letters should be invalid");
}

// Test validate_baudrate function
void test_validate_baudrate(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_baudrate function");
    LOG_MESSAGE();

    // Valid baudrates
    TEST_ASSERT_TRUE_MESSAGE(validate_baudrate("1200"), "Baudrate 1200 should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_baudrate("9600"), "Baudrate 9600 should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_baudrate("115200"), "Baudrate 115200 should be valid");

    // Invalid baudrates
    TEST_ASSERT_FALSE_MESSAGE(validate_baudrate(NULL), "NULL baudrate should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_baudrate(""), "Empty baudrate should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_baudrate("1199"), "Baudrate 1199 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_baudrate("115201"), "Baudrate 115201 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_baudrate("0"), "Baudrate 0 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_baudrate("abc"), "Non-numeric baudrate should be invalid");
}

// Test validate_stopbits function
void test_validate_stopbits(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_stopbits function");
    LOG_MESSAGE();

    // Valid stopbits
    TEST_ASSERT_TRUE_MESSAGE(validate_stopbits("1"), "Stopbits '1' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_stopbits("1.5"), "Stopbits '1.5' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_stopbits("2"), "Stopbits '2' should be valid");

    // Invalid stopbits
    TEST_ASSERT_FALSE_MESSAGE(validate_stopbits(NULL), "NULL stopbits should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_stopbits(""), "Empty stopbits should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_stopbits("0"), "Stopbits '0' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_stopbits("3"), "Stopbits '3' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_stopbits("1.0"), "Stopbits '1.0' should be invalid");
}

// Test validate_parity function
void test_validate_parity(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_parity function");
    LOG_MESSAGE();

    // Valid parity
    TEST_ASSERT_TRUE_MESSAGE(validate_parity("none"), "Parity 'none' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_parity("even"), "Parity 'even' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_parity("odd"), "Parity 'odd' should be valid");

    // Invalid parity
    TEST_ASSERT_FALSE_MESSAGE(validate_parity(NULL), "NULL parity should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_parity(""), "Empty parity should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_parity("mark"), "Parity 'mark' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_parity("space"), "Parity 'space' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_parity("NONE"), "Uppercase parity should be invalid");
}

// Test validate_databits function
void test_validate_databits(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_databits function");
    LOG_MESSAGE();

    // Valid databits
    TEST_ASSERT_TRUE_MESSAGE(validate_databits("5"), "Databits '5' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_databits("6"), "Databits '6' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_databits("7"), "Databits '7' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_databits("8"), "Databits '8' should be valid");

    // Invalid databits
    TEST_ASSERT_FALSE_MESSAGE(validate_databits(NULL), "NULL databits should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_databits(""), "Empty databits should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_databits("4"), "Databits '4' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_databits("9"), "Databits '9' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_databits("0"), "Databits '0' should be invalid");
}

// Test validate_ip function
void test_validate_ip(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_ip function");
    LOG_MESSAGE();

    // Valid IP addresses
    TEST_ASSERT_TRUE_MESSAGE(validate_ip("192.168.1.1"), "Standard IP should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_ip("0.0.0.0"), "Zero IP should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_ip("255.255.255.255"), "Max IP should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_ip("10.0.0.1"), "Private IP should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_ip("172.16.0.1"), "Private IP range should be valid");

    // Invalid IP addresses
    TEST_ASSERT_FALSE_MESSAGE(validate_ip(NULL), "NULL IP should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip(""), "Empty IP should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("-1.1.1.1"), "IP with negative first octet should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("256.1.1.1"), "IP with octet > 255 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("1.-1.1.1"), "IP with negative second octet should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("1.256.1.1"), "IP with second octet > 255 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("1.1.-1.1"), "IP with negative third octet should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("1.1.256.1"), "IP with third octet > 255 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("1.1.1.-1"), "IP with negative fourth octet should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("1.1.1.256"), "IP with fourth octet > 255 should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("192.168.abc.1"), "IP with non-numeric octet should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("192.168.1.1 "), "IP with trailing space should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("192.168.1"), "Incomplete IP should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_ip("192.168.1.1.1"), "IP with extra octet should be invalid");
}

// Test validate_wifi_mode function
void test_validate_wifi_mode(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_wifi_mode function");
    LOG_MESSAGE();

    // Valid WiFi modes
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_mode("ap"), "WiFi mode 'ap' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_mode("sta"), "WiFi mode 'sta' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_mode("apsta"), "WiFi mode 'apsta' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_mode("none"), "WiFi mode 'none' should be valid");

    // Invalid WiFi modes
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_mode(NULL), "NULL WiFi mode should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_mode(""), "Empty WiFi mode should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_mode("client"), "WiFi mode 'client' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_mode("AP"), "Uppercase WiFi mode should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_mode("station"), "WiFi mode 'station' should be invalid");
}

// Test validate_wifi_auth function
void test_validate_wifi_auth(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_wifi_auth function");
    LOG_MESSAGE();

    // Valid WiFi auth modes
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_auth("open"), "WiFi auth 'open' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_auth("wpa2_psk"), "WiFi auth 'wpa2_psk' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_auth("wpa3_psk"), "WiFi auth 'wpa3_psk' should be valid");

    // Invalid WiFi auth modes
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_auth(NULL), "NULL WiFi auth should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_auth(""), "Empty WiFi auth should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_auth("wep"), "WiFi auth 'wep' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_auth("wpa"), "WiFi auth 'wpa' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_auth("OPEN"), "Uppercase WiFi auth should be invalid");
}

// Test validate_bridge_mode function
void test_validate_bridge_mode(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_bridge_mode function");
    LOG_MESSAGE();

    // Valid bridge modes
    TEST_ASSERT_TRUE_MESSAGE(validate_bridge_mode("server"), "Bridge mode 'server' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_bridge_mode("client"), "Bridge mode 'client' should be valid");

    // Invalid bridge modes
    TEST_ASSERT_FALSE_MESSAGE(validate_bridge_mode(NULL), "NULL bridge mode should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bridge_mode(""), "Empty bridge mode should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bridge_mode("tcp_server"), "Bridge mode 'tcp_server' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bridge_mode("tcp_client"), "Bridge mode 'tcp_client' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bridge_mode("SERVER"), "Uppercase bridge mode should be invalid");
}

// Test validate_port_mode function
void test_validate_port_mode(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_port_mode function");
    LOG_MESSAGE();

    // Valid port modes
    TEST_ASSERT_TRUE_MESSAGE(validate_port_mode("disabled"), "Port mode 'disabled' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_port_mode("tcp_bridge"), "Port mode 'tcp_bridge' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_port_mode("passive"), "Port mode 'passive' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_port_mode("repeater"), "Port mode 'repeater' should be valid");

    // Invalid port modes
    TEST_ASSERT_FALSE_MESSAGE(validate_port_mode(NULL), "NULL port mode should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port_mode(""), "Empty port mode should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port_mode("bogus"), "Port mode 'bogus' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_port_mode("server"), "Bridge role 'server' should not be a valid port mode");
    TEST_ASSERT_FALSE_MESSAGE(validate_port_mode("TCP_BRIDGE"), "Uppercase port mode should be invalid");
}

// Test validate_update_channel function
void test_validate_update_channel(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_update_channel function");
    LOG_MESSAGE();

    // Valid update channels
    TEST_ASSERT_TRUE_MESSAGE(validate_update_channel("stable"), "Update channel 'stable' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_update_channel("testing"), "Update channel 'testing' should be valid");

    // Invalid update channels
    TEST_ASSERT_FALSE_MESSAGE(validate_update_channel(NULL), "NULL update channel should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_update_channel(""), "Empty update channel should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_update_channel("unstable"),
                              "Update channel 'unstable' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_update_channel("Stable"),
                              "Uppercase update channel should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_update_channel("stable "),
                              "Update channel with a trailing space should be invalid");

    // A value longer than the setting string buffer must not be accepted
    char too_long[SETTING_ITEM_MAX_STR_LEN + 10];
    memset(too_long, 'a', sizeof(too_long) - 1);
    too_long[sizeof(too_long) - 1] = '\0';
    TEST_ASSERT_FALSE_MESSAGE(validate_update_channel(too_long),
                              "Update channel longer than SETTING_ITEM_MAX_STR_LEN should be invalid");
}

// Test validate_bool function
void test_validate_bool(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_bool function");
    LOG_MESSAGE();

    // Valid boolean values
    TEST_ASSERT_TRUE_MESSAGE(validate_bool("true"), "Boolean 'true' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_bool("false"), "Boolean 'false' should be valid");

    // Invalid boolean values
    TEST_ASSERT_FALSE_MESSAGE(validate_bool(NULL), "NULL boolean should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bool(""), "Empty boolean should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bool("TRUE"), "Uppercase boolean should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bool("FALSE"), "Uppercase boolean should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bool("1"), "Numeric boolean should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bool("0"), "Numeric boolean should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bool("yes"), "Alternative boolean should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_bool("no"), "Alternative boolean should be invalid");
}

// Test validate_login function
void test_validate_login(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_login function");
    LOG_MESSAGE();

    // Valid logins
    TEST_ASSERT_TRUE_MESSAGE(validate_login("admin"), "Login 'admin' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_login("user123"), "Alphanumeric login should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_login("test_user"), "Login with underscore should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_login("test-user"), "Login with hyphen should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_login("A"), "Single character login should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_login("1234567890123456789012345678901"), "31-character login should be valid");

    // Invalid logins
    TEST_ASSERT_FALSE_MESSAGE(validate_login(NULL), "NULL login should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_login(""), "Empty login should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_login("12345678901234567890123456789012"), "32-character login should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_login("user name"), "Login with space should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_login("user@domain"), "Login with special characters should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_login("user.name"), "Login with dot should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_login("user|name"), "Login with pipe should be invalid");
}

// Test validate_timeout function
void test_validate_timeout(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_timeout function");
    LOG_MESSAGE();

    // NULL and empty string are invalid
    TEST_ASSERT_FALSE_MESSAGE(validate_timeout(NULL), "NULL timeout should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_timeout(""), "Empty timeout should be invalid");

    // 0 = disable timeout — valid
    TEST_ASSERT_TRUE_MESSAGE(validate_timeout("0"), "Timeout '0' (disable) should be valid");

    // Valid range 1..65535
    TEST_ASSERT_TRUE_MESSAGE(validate_timeout("1"), "Timeout '1' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_timeout("100"), "Timeout '100' should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_timeout("65535"), "Timeout '65535' should be valid");

    // Out-of-range
    TEST_ASSERT_FALSE_MESSAGE(validate_timeout("65536"), "Timeout '65536' should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_timeout("-1"), "Negative timeout should be invalid");

    // Non-numeric
    TEST_ASSERT_FALSE_MESSAGE(validate_timeout("abc"), "Non-numeric timeout should be invalid");
}

// Test validate_password function
void test_validate_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_password function");
    LOG_MESSAGE();

    // Valid passwords
    TEST_ASSERT_TRUE_MESSAGE(validate_password("Password123!"), "Complex password should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_password("12345678"), "8-character password should be valid (inclusive lower length bound)");
    TEST_ASSERT_TRUE_MESSAGE(validate_password("        "), "8 spaces (0x20 lower printable bound) should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_password("~~~~~~~~"), "8 tildes (0x7E upper printable bound) should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_password("1234567890123456789012345678901"), "31-character password should be valid");

    // Invalid passwords
    TEST_ASSERT_FALSE_MESSAGE(validate_password(NULL), "NULL password should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_password(""), "Empty password should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_password("admin"), "admin, the old factory password, cannot be set again");
    TEST_ASSERT_FALSE_MESSAGE(validate_password("1234567"), "7-character password should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_password("12345678901234567890123456789012"), "32-character password should be invalid");

    // Test non-printable ASCII characters (coverage for ASCII range check)
    char invalid_password_with_tab[] = "pass\tword";  // Tab character (ASCII 9)
    TEST_ASSERT_FALSE_MESSAGE(validate_password(invalid_password_with_tab), "Password with tab character should be invalid");

    char invalid_password_with_newline[] = "pass\nword";  // Newline character (ASCII 10)
    TEST_ASSERT_FALSE_MESSAGE(validate_password(invalid_password_with_newline), "Password with newline character should be invalid");

    char invalid_password_with_del[] = "password\x7F";  // DEL character (ASCII 127)
    TEST_ASSERT_FALSE_MESSAGE(validate_password(invalid_password_with_del), "Password with DEL character should be invalid");

    char invalid_password_with_null[] = "pass\x1Fword";  // Unit Separator character (ASCII 31)
    TEST_ASSERT_FALSE_MESSAGE(validate_password(invalid_password_with_null), "Password with control character should be invalid");
}

// Test validate_wifi_password function (sta_pass / ap_pass)
void test_validate_wifi_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test validate_wifi_password function");
    LOG_MESSAGE();

    // Valid Wi-Fi passphrases
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_password(""), "Empty Wi-Fi password (open network) should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_password("12345678"), "8-character Wi-Fi password should be valid (inclusive lower length bound)");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_password("pass with space"), "Wi-Fi password with space should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_password("P@ssw0rd!~"), "Wi-Fi password with special chars and tilde (0x7E upper bound) should be valid");
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_password("        "), "8 spaces (0x20 lower printable bound) should be valid");

    // Exactly 63 printable chars is the maximum WPA2 passphrase length (valid)
    char wifi_pass_63[64];
    memset(wifi_pass_63, 'A', 63);
    wifi_pass_63[63] = '\0';
    TEST_ASSERT_TRUE_MESSAGE(validate_wifi_password(wifi_pass_63), "63-character Wi-Fi password should be valid (inclusive upper length bound)");

    // Invalid Wi-Fi passphrases
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_password(NULL), "NULL Wi-Fi password should be invalid");
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_password("1234567"), "7-character (non-empty, too short) Wi-Fi password should be invalid");

    // 64 printable chars exceeds the maximum length (invalid)
    char wifi_pass_64[65];
    memset(wifi_pass_64, 'A', 64);
    wifi_pass_64[64] = '\0';
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_password(wifi_pass_64), "64-character Wi-Fi password should be invalid");

    // Non-printable characters within an otherwise valid-length password
    char wifi_pass_with_tab[] = "pass\twords";  // Tab character (ASCII 9)
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_password(wifi_pass_with_tab), "Wi-Fi password with tab character should be invalid");

    char wifi_pass_with_us[] = "pass\x1Fwords";  // Unit Separator character (ASCII 31)
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_password(wifi_pass_with_us), "Wi-Fi password with control character (0x1F) should be invalid");

    char wifi_pass_with_del[] = "password\x7F";  // DEL character (ASCII 127)
    TEST_ASSERT_FALSE_MESSAGE(validate_wifi_password(wifi_pass_with_del), "Wi-Fi password with DEL character (0x7F) should be invalid");
}

// Table-wide invariant: every entry of the settings table must be accepted by the real
// validator bound to it. A key whose own default its own validator rejects is unusable
// over the settings API — the device writes the value on first boot, exports it via
// GET /settings and then refuses the very same document on POST /settings, and because
// validation is all-or-nothing that kills the whole import. sta_ssid was exactly that
// case: an empty DEFAULT_STA_SSID bound to the AP-strict validate_ssid.
//
// The one deliberate exception is the web interface password: its factory value, empty, means no
// password, and a set password must not be removable over the API, so its validator refuses it.
// Re-importing the device's own export still works: the export carries no password, and POST
// /settings does not validate a password equal to the stored one (settings_manager).
//
// This lives in the setting_validators suite rather than next to the table because the
// setting_items suite links mock validators that accept almost anything, so the same
// loop there would prove nothing.
void test_setting_defaults_pass_their_validators(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test that every settings default is accepted by its own validator");
    LOG_MESSAGE();

    // Pin the inputs of the generated defaults instead of inheriting whatever the shared
    // mocks happen to initialise themselves to. Both generators derive from the MAC (the
    // eFuse is reset to "no factory Wi-Fi password", which is the documented MAC-fallback
    // path), and both cache their result on first use — so this must run before the first
    // read below. Should esp_read_mac() ever start failing by default, the generators
    // would quietly return the literal table defaults and the second half of this test
    // would stop covering anything.
    mock_esp_efuse_reset();
    mock_esp_mac_reset();

    TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, setting_items_init_with_storage(&stub_storage),
                                  "Initialising the settings table should succeed");

    size_t count = setting_items_get_count();
    TEST_ASSERT_GREATER_THAN_MESSAGE(0, count, "Settings table should not be empty");

    for (size_t i = 0; i < count; i++) {
        const char *key = setting_items_get_key_at(i);
        TEST_ASSERT_NOT_NULL_MESSAGE(key, "Key should not be NULL");

        char log_message[TEST_BUFFER_SIZE];

        // The literal default stored in the table
        const char *table_default = setting_items_get_default_value(key);
        TEST_ASSERT_NOT_NULL_MESSAGE(table_default, "Default value should not be NULL");

        if (strncmp(key, KEY_PASS, SETTING_ITEM_MAX_STR_LEN) == 0) {
            TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_ERR_INVALID_ARG, setting_items_validate(key, table_default),
                                          "No password must not be settable: a set one cannot be removed");
            continue;
        }
        snprintf(log_message, sizeof(log_message),
                 "Table default '%s' of setting '%s' is rejected by its own validator", table_default, key);
        TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, setting_items_validate(key, table_default), log_message);

        // The value the device actually writes on first boot and then exports — for
        // hostname, ap_ssid and ap_pass that is generated at runtime, not the literal above
        char effective_default[SETTING_ITEM_MAX_STR_LEN] = {0};
        TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, setting_items_read(key, effective_default),
                                      "Reading the effective default should succeed");
        snprintf(log_message, sizeof(log_message),
                 "Effective default '%s' of setting '%s' is rejected by its own validator", effective_default, key);
        TEST_ASSERT_EQUAL_INT_MESSAGE(ESP_OK, setting_items_validate(key, effective_default), log_message);

        // Guard the check above against degrading into a copy of the one before it: a
        // generator that falls back (esp_read_mac() failing is how that happens today)
        // returns exactly the table default, and the generated path would then go
        // untested without a single test failing. This catches hostname and ap_ssid today;
        // for ap_pass the fallback is the literal "wirenboard" rather than the empty table
        // default, so that branch is a forward guard for the day either side changes.
        if ((strncmp(key, KEY_HOSTNAME, SETTING_ITEM_MAX_STR_LEN) == 0) ||
            (strncmp(key, KEY_AP_SSID, SETTING_ITEM_MAX_STR_LEN) == 0) ||
            (strncmp(key, KEY_AP_PASS, SETTING_ITEM_MAX_STR_LEN) == 0)) {
            snprintf(log_message, sizeof(log_message),
                     "Setting '%s' must get a generated default, but it fell back to the table default '%s'",
                     key, table_default);
            TEST_ASSERT_TRUE_MESSAGE(strncmp(effective_default, table_default, SETTING_ITEM_MAX_STR_LEN) != 0,
                                     log_message);
        }
    }
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_validate_hostname);
    RUN_TEST(test_validate_allowed_hosts);
    RUN_TEST(test_validate_ssid);
    RUN_TEST(test_validate_ssid_printable_range_boundaries);
    RUN_TEST(test_validate_sta_ssid);
    RUN_TEST(test_validate_port);
    RUN_TEST(test_validate_baudrate);
    RUN_TEST(test_validate_stopbits);
    RUN_TEST(test_validate_parity);
    RUN_TEST(test_validate_databits);
    RUN_TEST(test_validate_ip);
    RUN_TEST(test_validate_wifi_mode);
    RUN_TEST(test_validate_wifi_auth);
    RUN_TEST(test_validate_bridge_mode);
    RUN_TEST(test_validate_port_mode);
    RUN_TEST(test_validate_update_channel);
    RUN_TEST(test_validate_bool);
    RUN_TEST(test_validate_login);
    RUN_TEST(test_validate_password);
    RUN_TEST(test_validate_wifi_password);
    RUN_TEST(test_validate_timeout);

    RUN_TEST(test_setting_defaults_pass_their_validators);

    return UNITY_END();
}
