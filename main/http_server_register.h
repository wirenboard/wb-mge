#pragma once

#include <esp_http_server.h>

// Registers a URI handler behind the checks every request of the web server goes through before
// its handler runs, in this order: the Host check (main/host_check.h, 421 for a name that is not the
// device's), the Origin check (403 for a request that changes something sent by a page of another
// site) and the session (401 without one, unless no password is set). A refused WebSocket upgrade
// is closed right after its handshake, which the server sends before any handler runs. Every reply
// but a WebSocket's carries the browser security headers (Content-Security-Policy,
// X-Frame-Options, X-Content-Type-Options, Referrer-Policy).
//
// Every handler of the web server must be registered through this function or the public one
// below, never with httpd_register_uri_handler() directly: it would be open to DNS rebinding, to
// requests from other sites and to anybody without a session (`make lint-c` refuses it). The
// handler is found through `uri` on every request, so `uri` must stay valid while the server runs:
// a static descriptor.
esp_err_t http_server_register_uri_handler(httpd_handle_t server, const httpd_uri_t *uri);

// The same without the session: for what has to work before a login, as the login itself and the
// files of the login page.
esp_err_t http_server_register_public_uri_handler(httpd_handle_t server, const httpd_uri_t *uri);
