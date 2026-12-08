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

// Authentication middleware check. Returns true if the request is authenticated. A session ends
// a day after its login, on logout, when ten newer logins push it out, or when it is dropped below.
bool auth_middleware_check(httpd_req_t *req);

// Called after sessions were dropped, outside the module's lock: whatever was opened by a session
// that may be gone (the sniffer WebSocket) is closed there.
typedef void (*auth_sessions_dropped_hook_t)(void);

void auth_set_sessions_dropped_hook(auth_sessions_dropped_hook_t hook);

// Ends every session: the settings were reset to the factory ones.
void auth_drop_all_sessions(void);

// Ends every session except the one the request comes with: the login or the password was
// changed in that request, so whoever else held a session no longer knows them.
void auth_drop_other_sessions(httpd_req_t *req);

#ifdef __unittest_env__
// Drop every session and un-initialise the module, so each test starts from a cold boot.
void auth_reset_for_test(void);

// Lose what a restart loses (the sessions in RAM, the initialisation) and keep what it keeps (the
// copy in RTC memory); the reset reason the next auth_init() reads decides what is restored.
void auth_simulate_restart_for_test(void);
#endif /* __unittest_env__ */
