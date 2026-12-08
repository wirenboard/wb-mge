#pragma once

#include <esp_http_server.h>
#include <esp_err.h>
#include <stdbool.h>

// Largest POST /auth body accepted. Login and password are at most 31 characters each
// (setting_validators.c), so even with every quote and backslash escaped the request stays near
// 115 bytes; the margin covers whitespace. Anything larger is refused before it is parsed.
#define AUTH_LOGIN_MAX_BODY_LEN     256

esp_err_t auth_init(void);

// HTTP handler for authentication/login endpoint
esp_err_t auth_login_handler(httpd_req_t *req);

// HTTP handler for logout endpoint
esp_err_t auth_logout_handler(httpd_req_t *req);

// HTTP handler for session check endpoint
esp_err_t auth_session_check_handler(httpd_req_t *req);

// Authentication middleware check. Returns true if the request is authenticated.
bool auth_middleware_check(httpd_req_t *req);

#ifdef __unittest_env__
// Drop every session and un-initialise the module, so each test starts from a cold boot.
void auth_reset_for_test(void);
#endif /* __unittest_env__ */
