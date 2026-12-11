#include "host_check.h"

#include <stdint.h>
#include <string.h>

#define HOST_CHECK_LOCALHOST            "localhost"
#define HOST_CHECK_MDNS_SUFFIX          ".local"
#define HOST_CHECK_NAME_SEPARATORS      ", "
#define HOST_CHECK_IPV4_OCTETS          4
#define HOST_CHECK_IPV4_OCTET_MAX       255
#define HOST_CHECK_IPV4_OCTET_DIGITS    3
#define HOST_CHECK_DECIMAL_BASE         10
#define HOST_CHECK_PRINTABLE_FIRST      0x20
#define HOST_CHECK_PRINTABLE_LAST       0x7E
#define HOST_CHECK_REPLACEMENT_CHAR     '?'
#define HOST_CHECK_SCHEME_SEPARATOR     "://"

// Name part of a Host header value: no brackets, no port, no trailing dot.
typedef struct {
    const char *start;
    size_t len;
    bool is_bracketed;
} host_check_name_t;

static bool host_check_split(const char *host, host_check_name_t *name);
static bool host_check_is_ipv4(const host_check_name_t *name);
static bool host_check_is_ipv6(const host_check_name_t *name);
static bool host_check_name_equals(const host_check_name_t *name, const char *other, size_t other_len);
static bool host_check_is_hostname_local(const host_check_name_t *name, const char *hostname);
static bool host_check_is_in_list(const host_check_name_t *name, const char *allowed_names);
static char host_check_to_lower(char c);
static bool host_check_is_digit(char c);
static bool host_check_is_hex_digit(char c);

bool host_check_is_allowed(const char *host, const char *hostname, const char *allowed_names)
{
    // Every browser sends Host, so a request without one cannot come from a rebound page.
    if ((host == NULL) || (host[0] == '\0')) {
        return true;
    }
    if (strlen(host) > HOST_CHECK_MAX_HOST_LEN) {
        return false;
    }

    host_check_name_t name;
    if (!host_check_split(host, &name)) {
        return false;
    }

    // A page served by an attacker's name cannot make the browser send an address instead, so
    // any address is safe to serve: it is how the device is reached over NAT or a tunnel too.
    if (name.is_bracketed) {
        return host_check_is_ipv6(&name);
    }
    if (host_check_is_ipv4(&name)) {
        return true;
    }

    if ((hostname != NULL) && (hostname[0] != '\0')) {
        if (host_check_name_equals(&name, hostname, strlen(hostname))) {
            return true;
        }
        if (host_check_is_hostname_local(&name, hostname)) {
            return true;
        }
    }
    if (host_check_name_equals(&name, HOST_CHECK_LOCALHOST, strlen(HOST_CHECK_LOCALHOST))) {
        return true;
    }
    return host_check_is_in_list(&name, allowed_names);
}

bool host_check_origin_is_allowed(const char *origin, const char *host)
{
    if ((origin == NULL) || (origin[0] == '\0')) {
        return true;
    }
    if ((host == NULL) || (strlen(host) > HOST_CHECK_MAX_HOST_LEN) || (strlen(origin) > HOST_CHECK_MAX_ORIGIN_LEN)) {
        return false;
    }

    // An origin is "scheme://name[:port]", without a path or user name; split() refuses those.
    const char *authority = strstr(origin, HOST_CHECK_SCHEME_SEPARATOR);
    if (authority == NULL) {
        return false;
    }
    authority += strlen(HOST_CHECK_SCHEME_SEPARATOR);

    host_check_name_t origin_name;
    host_check_name_t host_name;
    if (!host_check_split(authority, &origin_name) || !host_check_split(host, &host_name)) {
        return false;
    }
    if (origin_name.is_bracketed != host_name.is_bracketed) {
        return false;
    }
    return host_check_name_equals(&origin_name, host_name.start, host_name.len);
}

void host_check_name_for_reply(const char *host, char *out, size_t out_size)
{
    if ((out == NULL) || (out_size == 0)) {
        return;
    }
    out[0] = '\0';
    if (host == NULL) {
        return;
    }

    host_check_name_t name;
    if (!host_check_split(host, &name)) {
        name.start = host;
        name.len = strlen(host);
    }

    size_t len = name.len;
    if (len > HOST_CHECK_MAX_ECHO_LEN) {
        len = HOST_CHECK_MAX_ECHO_LEN;
    }
    if (len > (out_size - 1)) {
        len = out_size - 1;
    }

    for (size_t i = 0; i < len; i++) {
        uint8_t c = (uint8_t)name.start[i];
        if ((c < HOST_CHECK_PRINTABLE_FIRST) || (c > HOST_CHECK_PRINTABLE_LAST)) {
            out[i] = HOST_CHECK_REPLACEMENT_CHAR;
        } else {
            out[i] = (char)c;
        }
    }
    out[len] = '\0';
}

// Separates the name from the port: "name", "name:port", "[v6]" or "[v6]:port". The port must be
// decimal digits; one trailing dot of a name ("host.local.") is dropped.
static bool host_check_split(const char *host, host_check_name_t *name)
{
    const char *rest = NULL;

    if (host[0] == '[') {
        const char *close = strchr(host, ']');
        if (close == NULL) {
            return false;
        }
        name->start = host + 1;
        name->len = (size_t)(close - name->start);
        name->is_bracketed = true;
        rest = close + 1;
    } else {
        const char *colon = strchr(host, ':');
        name->start = host;
        name->is_bracketed = false;
        if (colon == NULL) {
            name->len = strlen(host);
            rest = host + name->len;
        } else {
            name->len = (size_t)(colon - host);
            rest = colon;
        }
    }

    if (rest[0] != '\0') {
        if (rest[0] != ':') {
            return false;
        }
        rest++;
        if (rest[0] == '\0') {
            return false;
        }
        for (; rest[0] != '\0'; rest++) {
            if (!host_check_is_digit(rest[0])) {
                return false;
            }
        }
    }

    if ((!name->is_bracketed) && (name->len > 0) && (name->start[name->len - 1] == '.')) {
        name->len--;
    }
    return (name->len > 0);
}

// Strict dotted quad: four decimal octets of up to three digits, each at most 255.
static bool host_check_is_ipv4(const host_check_name_t *name)
{
    size_t octets = 0;
    size_t i = 0;

    while (i < name->len) {
        unsigned value = 0;
        size_t digits = 0;
        while ((i < name->len) && host_check_is_digit(name->start[i])) {
            value = (value * HOST_CHECK_DECIMAL_BASE) + (unsigned)(name->start[i] - '0');
            digits++;
            i++;
            if (digits > HOST_CHECK_IPV4_OCTET_DIGITS) {
                return false;
            }
        }
        if ((digits == 0) || (value > HOST_CHECK_IPV4_OCTET_MAX)) {
            return false;
        }
        octets++;
        if (i == name->len) {
            break;
        }
        if ((name->start[i] != '.') || (octets == HOST_CHECK_IPV4_OCTETS)) {
            return false;
        }
        i++;
        if (i == name->len) {
            return false;
        }
    }
    return (octets == HOST_CHECK_IPV4_OCTETS);
}

// Brackets are only ever an IPv6 literal for a browser, so the characters are checked, not the
// exact address syntax: hex digits, colons and the dots of an embedded IPv4 address.
static bool host_check_is_ipv6(const host_check_name_t *name)
{
    bool has_colon = false;

    for (size_t i = 0; i < name->len; i++) {
        char c = name->start[i];
        if (c == ':') {
            has_colon = true;
            continue;
        }
        if ((c == '.') || host_check_is_hex_digit(c)) {
            continue;
        }
        return false;
    }
    return has_colon;
}

static bool host_check_name_equals(const host_check_name_t *name, const char *other, size_t other_len)
{
    if ((other_len > 0) && (other[other_len - 1] == '.')) {
        other_len--;
    }
    if ((other_len == 0) || (name->len != other_len)) {
        return false;
    }
    for (size_t i = 0; i < other_len; i++) {
        if (host_check_to_lower(name->start[i]) != host_check_to_lower(other[i])) {
            return false;
        }
    }
    return true;
}

static bool host_check_is_hostname_local(const host_check_name_t *name, const char *hostname)
{
    size_t hostname_len = strlen(hostname);
    size_t suffix_len = strlen(HOST_CHECK_MDNS_SUFFIX);

    if (name->len != (hostname_len + suffix_len)) {
        return false;
    }

    host_check_name_t head = { .start = name->start, .len = hostname_len, .is_bracketed = false };
    host_check_name_t tail = { .start = name->start + hostname_len, .len = suffix_len, .is_bracketed = false };
    return (host_check_name_equals(&head, hostname, hostname_len) &&
            host_check_name_equals(&tail, HOST_CHECK_MDNS_SUFFIX, suffix_len));
}

static bool host_check_is_in_list(const host_check_name_t *name, const char *allowed_names)
{
    if (allowed_names == NULL) {
        return false;
    }

    const char *item = allowed_names;
    while (item[0] != '\0') {
        size_t item_len = strcspn(item, HOST_CHECK_NAME_SEPARATORS);
        if (host_check_name_equals(name, item, item_len)) {
            return true;
        }
        item += item_len;
        item += strspn(item, HOST_CHECK_NAME_SEPARATORS);
    }
    return false;
}

static char host_check_to_lower(char c)
{
    if ((c >= 'A') && (c <= 'Z')) {
        return (char)(c - 'A' + 'a');
    }
    return c;
}

static bool host_check_is_digit(char c)
{
    return ((c >= '0') && (c <= '9'));
}

static bool host_check_is_hex_digit(char c)
{
    if (host_check_is_digit(c)) {
        return true;
    }
    char lower = host_check_to_lower(c);
    return ((lower >= 'a') && (lower <= 'f'));
}
