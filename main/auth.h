#pragma once

#include <esp_http_server.h>
#include <esp_err.h>
#include <stdbool.h>
#include <stdint.h>

// Largest POST /auth body accepted. Login and password are at most 31 characters each
// (setting_validators.c), so even with every quote and backslash escaped the request stays near
// 115 bytes; the margin covers whitespace. Anything larger is refused before it is parsed.
#define AUTH_LOGIN_MAX_BODY_LEN     256

#define AUTH_SESSION_ID_LEN         16          // 128 random bits

// Room for the Set-Cookie value auth_open_session() writes.
#define AUTH_COOKIE_HEADER_MAX_LEN  96

// A session id. All zero marks no session: a generated id is never all zero.
typedef struct {
    uint8_t bytes[AUTH_SESSION_ID_LEN];
} auth_session_id_t;

esp_err_t auth_init(void);

// False while the web interface has no password: the factory state, which a reset by the Config
// button brings back. Everything is open then, as if every request came with a session, until the
// first password is set; a password cannot be removed again over the API.
bool auth_password_is_set(void);

// HTTP handler for authentication/login endpoint
esp_err_t auth_login_handler(httpd_req_t *req);

// HTTP handler for logout endpoint
esp_err_t auth_logout_handler(httpd_req_t *req);

// HTTP handler for session check endpoint
esp_err_t auth_session_check_handler(httpd_req_t *req);

// The error of a login refused while the client waits after too many failures; POST /settings
// refuses a credentials change with the same one.
#define AUTH_ERROR_TOO_MANY_ATTEMPTS    "Too many failed login attempts"

// Authentication middleware check. Returns true if the request is authenticated, and for every
// request while no password is set; otherwise answers it with 401 and returns false. The web server
// runs it before every handler registered with http_server_register_uri_handler(), but for a
// WebSocket upgrade: that one is checked with auth_session_is_alive() and closed without a reply,
// and the frames of an open WebSocket are not checked again. A session ends a day after its login
// (or after the software restart it survived), on logout, when ten newer logins push it out, or
// when it is dropped below.
bool auth_middleware_check(httpd_req_t *req);

typedef enum {
    AUTH_CURRENT_PASS_OK,
    AUTH_CURRENT_PASS_WRONG,
    AUTH_CURRENT_PASS_WAIT,
} auth_current_pass_result_t;

// Checks the current password a request that changes the login or the password has to carry
// (current_pass may be NULL: not sent). Not needed while no password is set. A wrong password, or none,
// counts as a failed login of the client, and a client that has to wait is refused whatever it sends,
// *wait_seconds then saying for how long.
auth_current_pass_result_t auth_check_current_password(httpd_req_t *req, const char *current_pass,
                                                       uint32_t *wait_seconds);

// How many seconds the client of the request still has to wait after its failed logins; 0 while no
// password is set. For a request that only resends the stored login or password: its answer, too,
// tells whether the value is the stored one.
uint32_t auth_client_wait_seconds(httpd_req_t *req);

// The session the request comes with, all zero when it carries none: for whoever keeps something
// open on it (the sniffer WebSocket) and has to learn later whether it has ended.
void auth_request_session(httpd_req_t *req, auth_session_id_t *id);

// Whether the session has not ended: by a logout, a day after its login, pushed out by newer logins
// or dropped below. While no password is set every session is alive, even none.
bool auth_session_is_alive(const auth_session_id_t *id);

// Opens a session for the client of the request and sets its cookie in the response; cookie_header
// (AUTH_COOKIE_HEADER_MAX_LEN bytes) must outlive the response. For the request that sets the first
// password: its client would otherwise be locked out by the next request. False when the cookie
// could not be set.
bool auth_open_session(httpd_req_t *req, char *cookie_header);

// Called after a logout and after sessions were dropped, outside the module's lock: whatever was
// opened by a session that may be gone (the sniffer WebSocket) is closed there. A session that ends
// by itself, a day after its login, calls nothing: auth_session_is_alive() is the way to learn of it.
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
