#pragma once

#include <esp_http_server.h>

// Registers a URI handler behind the Host check (main/host_check.h): a request whose Host is not a
// name of the device gets 421 before the handler runs, and a WebSocket upgrade is closed right
// after its handshake. Every handler of the web server must be registered through this function,
// never with httpd_register_uri_handler() directly, or it is open to DNS rebinding.
esp_err_t http_server_register_uri_handler(httpd_handle_t server, const httpd_uri_t *uri);
