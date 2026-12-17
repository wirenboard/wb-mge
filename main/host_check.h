#pragma once

#include <stdbool.h>
#include <stddef.h>

// The web server answers only to names of the device itself. A page whose name an attacker
// re-points at the device's address (DNS rebinding) is same-origin with the device for the
// browser, but the browser still sends that page's name in the Host header, so checking Host
// keeps such a page away from the API.

// Longest Host header value worth parsing; a longer one is refused as it is.
#define HOST_CHECK_MAX_HOST_LEN         128

// Longest refused name repeated back in the reply that tells the user what to do.
#define HOST_CHECK_MAX_ECHO_LEN         64

// What separates the names of the allowed_hosts setting: the check and the setting's validator
// must split it the same way.
#define HOST_CHECK_NAME_SEPARATORS      ", "

// True when a request with this Host header value may be served: no value (NULL or empty), an
// IPv4 address, an IPv6 address in brackets, the device hostname, <hostname>.local, localhost, or
// one of allowed_names (separated by commas and/or spaces). The port, one trailing dot and the
// letter case are ignored. hostname and allowed_names may be NULL.
bool host_check_is_allowed(const char *host, const char *hostname, const char *allowed_names);

// Longest Origin header value worth parsing: a scheme and "://" before the longest Host.
#define HOST_CHECK_MAX_ORIGIN_LEN       (HOST_CHECK_MAX_HOST_LEN + 16)

// A page of another site can still send requests to the device by its real name or address: the
// browser does not let it read the answers, but a request that changes something does its work
// all the same. The browser names the page's site in the Origin header of such a request.
//
// True when a request with this Origin header value may change something: no value (NULL or
// empty), as clients other than browsers send none, or an origin whose name is the one the
// request is addressed to in Host. The scheme and the ports are not compared: the device serves
// plain HTTP, and a proxy in front of it may serve HTTPS on another port. "null", which browsers
// send for pages without a site of their own, and a missing Host are refused.
bool host_check_origin_is_allowed(const char *origin, const char *host);

// Writes the name part of a Host value (without the port and a trailing dot) for a reply: at most
// HOST_CHECK_MAX_ECHO_LEN characters, every byte outside printable ASCII replaced by '?'.
void host_check_name_for_reply(const char *host, char *out, size_t out_size);
