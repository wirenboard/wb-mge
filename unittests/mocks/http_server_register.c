#include "http_server_register.h"

// Suites of the modules that register handlers test those handlers directly, so they are
// registered as they are, without the Host check of main/http_server.c.
esp_err_t http_server_register_uri_handler(httpd_handle_t server, const httpd_uri_t *uri)
{
    return httpd_register_uri_handler(server, uri);
}
