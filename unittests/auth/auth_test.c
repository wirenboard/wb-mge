#include "unity.h"
#include "console_log.h"

#include "auth.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "login_limiter.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

// Symbols exported by the mocks
extern int mock_xSemaphoreCreateMutex_called;
void mock_freertos_semaphore_reset(void);

extern int mock_esp_reset_reason_called;
void mock_esp_system_reset(void);
void mock_esp_system_set_reset_reason(esp_reset_reason_t reason);

void mock_esp_random_reset(void);
void mock_esp_random_push(uint32_t value);

void mock_setting_items_reset(void);
void mock_setting_items_set_pass(const char *pass);
int mock_setting_items_pass_reads(void);
extern bool mock_setting_items_read_should_fail;

void mock_http_peer_reset(void);
void mock_http_peer_set_ipv4_client(uint8_t last_byte);

extern int mock_json_response_password_set;
extern int mock_json_response_retry_after;
extern const char *mock_json_response_error;

extern int mock_json_response_auth;
extern int mock_json_response_logout;
extern int mock_json_utils_send_error_called;
void mock_json_utils_reset(void);
void mock_json_utils_set_credentials(const char *login, const char *pass);

extern const char *mock_httpd_resp_set_hdr_last_value;
extern const char *mock_httpd_resp_set_status_last;
void mock_esp_http_server_reset(void);
void mock_esp_http_server_set_cookie(const char *value);

static httpd_req_t req;
static int hook_calls = 0;     // calls of the sessions-dropped hook

void setUp(void)
{
    mock_freertos_semaphore_reset();
    mock_esp_system_reset();
    mock_esp_random_reset();
    mock_setting_items_reset();
    mock_json_utils_reset();
    mock_esp_http_server_reset();
    mock_http_peer_reset();
    mock_esp_timer_reset();
    auth_reset_for_test();
    hook_calls = 0;

    memset(&req, 0, sizeof(req));
}

void tearDown(void)
{
}

#define SESSION_ID_HEX_LEN      32
#define COOKIE_PREFIX           "session_id="
#define COOKIE_ATTRIBUTES       "; HttpOnly; SameSite=Strict; Path=/"
#define MS_PER_HOUR             (60LL * 60 * 1000)
#define SESSION_LIFETIME_MS     (24 * MS_PER_HOUR)

// The session id a login handed out, as the browser keeps it.
typedef struct {
    char hex[SESSION_ID_HEX_LEN + 1];
} session_cookie_t;

// Log in with the mocked credentials and return the session id the handler put in the cookie.
static session_cookie_t login_and_get_session(void)
{
    session_cookie_t cookie = {0};

    mock_json_utils_reset();
    mock_esp_http_server_reset();
    mock_json_utils_set_credentials("admin", "wirenboard");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_json_response_auth, "the login must be accepted");
    TEST_ASSERT_NOT_NULL_MESSAGE(mock_httpd_resp_set_hdr_last_value, "a session cookie must be set");

    const char *header = mock_httpd_resp_set_hdr_last_value;
    TEST_ASSERT_EQUAL_INT(0, strncmp(header, COOKIE_PREFIX, strlen(COOKIE_PREFIX)));
    memcpy(cookie.hex, header + strlen(COOKIE_PREFIX), SESSION_ID_HEX_LEN);
    TEST_ASSERT_EQUAL_STRING(COOKIE_ATTRIBUTES, header + strlen(COOKIE_PREFIX) + SESSION_ID_HEX_LEN);
    return cookie;
}

// Point the next requests at a session, as the browser's Cookie header would. The mock keeps the
// pointer, so the cookie must outlive the requests.
static void use_session(const session_cookie_t *cookie)
{
    mock_esp_http_server_set_cookie(cookie->hex);
}

static bool session_is_valid(const session_cookie_t *cookie)
{
    use_session(cookie);
    return auth_middleware_check(&req);
}

// Send one login with wrong credentials and check it was refused as such.
static void fail_login(void)
{
    mock_json_utils_reset();
    mock_json_utils_set_credentials("admin", "not-the-password");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_json_response_auth, "the wrong password must be refused");
    TEST_ASSERT_EQUAL_STRING("Invalid login or password", mock_json_response_error);
}

// Send one login with the right credentials; returns the "auth" flag of the answer.
static int try_correct_login(void)
{
    mock_json_utils_reset();
    mock_esp_http_server_reset();
    mock_json_utils_set_credentials("admin", "wirenboard");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    return mock_json_response_auth;
}

static void advance_time_ms(uint64_t ms)
{
    mock_esp_timer_get_time_value += ms * 1000;
}

// ===================================================================
// auth_init() idempotency
// ===================================================================

// http_server_init() calls auth_init() on EVERY web server start, and the web server is
// restarted at runtime on every web_port change (plus once per rollback attempt when the new
// port will not bind). auth_init() used to call xSemaphoreCreateMutex() unconditionally, so
// each of those restarts overwrote session_mutex and leaked the previous handle — with no
// auth_deinit() anywhere to free it. A device stuck retrying an impossible port move leaked a
// mutex per settings write, forever.
void test_auth_init_creates_the_session_mutex_once(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth_init - the session mutex is created exactly once");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_xSemaphoreCreateMutex_called,
        "the first auth_init() must create the session mutex");

    // Three more web server restarts (a web_port change, a failed move, a rollback).
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_xSemaphoreCreateMutex_called,
        "re-initializing auth must not create (and leak) another mutex");
}

// The session restore is a boot-time decision: it must not be re-run on a web server restart,
// where the live in-RAM buffer — not the reset reason — is the truth.
void test_auth_init_reads_the_reset_reason_only_on_the_first_call(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth_init - the reset reason is read once");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_esp_reset_reason_called,
        "only the first auth_init() may go down the boot path");
}

// Restarting the web server must not log anybody out: a web_port change (or any other setting
// that restarts the HTTP server) has to keep the operator's session alive, otherwise the very
// request that applied the setting is answered with a 401 on the new port.
void test_auth_init_keeps_the_sessions_across_an_http_server_restart(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth_init - sessions survive a web server restart");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();

    // The settings update task restarts the web server, which re-inits auth.
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&session),
        "the session opened before the restart must still be valid after it");
}

// ===================================================================
// Session lifecycle
// ===================================================================

void test_auth_login_with_wrong_password_is_rejected(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - wrong password opens no session");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    mock_json_utils_set_credentials("admin", "not-the-password");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_json_response_auth, "the login must be refused");
    TEST_ASSERT_NULL_MESSAGE(mock_httpd_resp_set_hdr_last_value, "no session cookie may be handed out");
}

void test_auth_login_rejects_a_body_over_the_size_limit(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a login body over the limit is refused unparsed");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    mock_json_utils_set_credentials("admin", "wirenboard");
    req.content_len = AUTH_LOGIN_MAX_BODY_LEN + 1;
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_json_utils_send_error_called, "an error response must be sent");
    TEST_ASSERT_EQUAL_INT_MESSAGE(-1, mock_json_response_auth, "the body must not be parsed into a login");
    TEST_ASSERT_NULL_MESSAGE(mock_httpd_resp_set_hdr_last_value, "no session cookie may be handed out");
}

void test_auth_login_accepts_a_body_at_the_size_limit(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a login body exactly at the limit is accepted");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    req.content_len = AUTH_LOGIN_MAX_BODY_LEN;
    (void)login_and_get_session();
    TEST_ASSERT_EQUAL_INT(0, mock_json_utils_send_error_called);
}

void test_auth_middleware_rejects_an_unknown_session(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - an unknown session id gets a 401");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    (void)login_and_get_session();

    mock_esp_http_server_set_cookie("deadbeefdeadbeefdeadbeefdeadbeef");    // never issued
    TEST_ASSERT_FALSE(auth_middleware_check(&req));
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_httpd_resp_set_status_last);
}

void test_auth_logout_invalidates_the_session(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - logout drops the session");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();

    use_session(&session);
    TEST_ASSERT_TRUE(auth_middleware_check(&req));

    TEST_ASSERT_EQUAL(ESP_OK, auth_logout_handler(&req));
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_logout);

    TEST_ASSERT_FALSE_MESSAGE(auth_middleware_check(&req),
        "the session id must stop working once it was logged out");
}

// ===================================================================
// Whether a password is set
// ===================================================================

void test_auth_login_reports_that_a_password_is_set(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a login with the password reports that one is set");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    (void)login_and_get_session();

    TEST_ASSERT_EQUAL_INT(1, mock_json_response_password_set);
}

void test_auth_failed_login_says_nothing_about_the_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a refused login does not report the password state");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    fail_login();
    TEST_ASSERT_EQUAL_INT(-1, mock_json_response_password_set);
}

void test_auth_session_check_reports_that_a_password_is_set(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - GET /session with a session reports a password");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();
    use_session(&session);

    mock_json_utils_reset();
    TEST_ASSERT_EQUAL(ESP_OK, auth_session_check_handler(&req));
    TEST_ASSERT_NULL_MESSAGE(mock_httpd_resp_set_status_last, "a live session is answered with 200");
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_password_set);
}

void test_auth_session_check_without_a_session_says_nothing(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - GET /session without a session is a bare 401");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    TEST_ASSERT_EQUAL(ESP_OK, auth_session_check_handler(&req));
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_httpd_resp_set_status_last);
    TEST_ASSERT_EQUAL_INT(-1, mock_json_response_password_set);
}

void test_auth_password_is_set_follows_the_stored_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - an empty stored password means none is set");
    LOG_MESSAGE();

    TEST_ASSERT_TRUE(auth_password_is_set());

    mock_setting_items_set_pass("");
    TEST_ASSERT_FALSE(auth_password_is_set());
}

// An NVS read error must not open the device: it cannot tell whether a password is set. The default
// setting_items_read() would give on that error is no password.
void test_auth_password_read_failure_keeps_the_device_closed(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a failed read counts as a password set");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");
    mock_setting_items_read_should_fail = true;

    TEST_ASSERT_TRUE(auth_password_is_set());
    TEST_ASSERT_FALSE_MESSAGE(auth_middleware_check(&req), "a request without a session must be refused");
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_httpd_resp_set_status_last);
}

// Every request asks whether a password is set, and a read of the settings storage is slow: the
// answer is kept until the password is written.
void test_auth_password_is_read_again_only_after_a_write(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the password is read once per write");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");
    int reads = mock_setting_items_pass_reads();

    TEST_ASSERT_FALSE(auth_password_is_set());
    TEST_ASSERT_TRUE(auth_middleware_check(&req));
    auth_session_id_t id = {0};
    TEST_ASSERT_TRUE(auth_session_is_alive(&id));
    TEST_ASSERT_EQUAL_INT_MESSAGE(reads + 1, mock_setting_items_pass_reads(), "one read for three questions");

    mock_setting_items_set_pass("wirenboard");
    TEST_ASSERT_TRUE_MESSAGE(auth_password_is_set(), "a write is seen at once");
    TEST_ASSERT_FALSE(auth_middleware_check(&req));
    TEST_ASSERT_EQUAL_INT(reads + 2, mock_setting_items_pass_reads());
}

// A failed read must not be kept: the next question reads again instead of keeping the device
// closed, or open, for good.
void test_auth_failed_password_read_is_not_kept(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a failed read is tried again");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");
    mock_setting_items_read_should_fail = true;
    TEST_ASSERT_TRUE(auth_password_is_set());

    mock_setting_items_read_should_fail = false;
    TEST_ASSERT_FALSE_MESSAGE(auth_password_is_set(), "the storage is read again, with no write in between");
}

// ===================================================================
// No password: the factory state
// ===================================================================

void test_auth_without_a_password_every_request_is_let_in(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - without a password no session is needed");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");

    TEST_ASSERT_TRUE_MESSAGE(auth_middleware_check(&req), "a request without a cookie is let in");
    mock_esp_http_server_set_cookie("deadbeefdeadbeefdeadbeefdeadbeef");    // never issued
    TEST_ASSERT_TRUE_MESSAGE(auth_middleware_check(&req), "so is one with an unknown session");
    TEST_ASSERT_NULL_MESSAGE(mock_httpd_resp_set_status_last, "no 401 is sent");
}

void test_auth_middleware_asks_for_a_session_once_a_password_is_set(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the first password closes the open device");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");
    TEST_ASSERT_TRUE(auth_middleware_check(&req));

    mock_setting_items_set_pass("wirenboard");
    TEST_ASSERT_FALSE(auth_middleware_check(&req));
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_httpd_resp_set_status_last);
}

// Scripts written for the admin/admin of earlier versions (the production test, OTA from make)
// log in first: their login must keep succeeding, whatever they send.
void test_auth_login_without_a_password_lets_anybody_in(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - without a password any login succeeds, no session");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");

    mock_json_utils_set_credentials("admin", "admin");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_auth);
    TEST_ASSERT_EQUAL_INT(0, mock_json_response_password_set);
    TEST_ASSERT_NULL_MESSAGE(mock_httpd_resp_set_hdr_last_value, "no session cookie is needed, none is set");

    mock_json_utils_reset();
    mock_json_utils_set_credentials("somebody", "anything");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_auth);
    TEST_ASSERT_EQUAL_INT(0, mock_json_response_password_set);

    mock_json_utils_reset();
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));    // no body at all: it is not read
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_auth);
    TEST_ASSERT_EQUAL_INT(0, mock_json_utils_send_error_called);
}

void test_auth_login_without_a_password_leaves_the_wait_alone(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the open login neither waits nor clears a client's wait");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    for (int i = 0; i < LOGIN_LIMITER_FREE_ATTEMPTS; i++) {
        fail_login();
    }
    TEST_ASSERT_EQUAL_INT(0, try_correct_login());

    mock_setting_items_set_pass("");
    mock_json_utils_reset();
    mock_json_utils_set_credentials("admin", "anything");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_auth);
    TEST_ASSERT_EQUAL_INT(-1, mock_json_response_retry_after);

    mock_setting_items_set_pass("wirenboard");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, try_correct_login(), "the client still waits once a password is set");
}

void test_auth_session_check_without_a_password_reports_none(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - GET /session without a password answers 200 and says so");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");

    TEST_ASSERT_EQUAL(ESP_OK, auth_session_check_handler(&req));
    TEST_ASSERT_NULL_MESSAGE(mock_httpd_resp_set_status_last, "no 401 without a cookie");
    TEST_ASSERT_EQUAL_INT(0, mock_json_response_password_set);
}

// The sniffer WebSocket is opened without a session then; it must not be closed for having none.
void test_auth_every_session_is_alive_without_a_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - without a password even no session is alive");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");
    auth_session_id_t id;
    auth_request_session(&req, &id);
    TEST_ASSERT_TRUE(auth_session_is_alive(&id));

    mock_setting_items_set_pass("wirenboard");
    TEST_ASSERT_FALSE_MESSAGE(auth_session_is_alive(&id), "the first password ends it");
}

void test_auth_no_session_is_alive_before_init_even_without_a_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - before auth_init() nothing is alive");
    LOG_MESSAGE();

    mock_setting_items_set_pass("");
    auth_session_id_t id = {0};
    TEST_ASSERT_FALSE(auth_session_is_alive(&id));
}

// ===================================================================
// A session for whoever sets the first password
// ===================================================================

void test_auth_open_session_sets_a_working_cookie(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - auth_open_session() hands out a session in a cookie");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_esp_random_push(0x03020100);
    mock_esp_random_push(0x07060504);
    mock_esp_random_push(0x0B0A0908);
    mock_esp_random_push(0x0F0E0D0C);

    char cookie_header[AUTH_COOKIE_HEADER_MAX_LEN];
    memset(cookie_header, 'x', sizeof(cookie_header));
    TEST_ASSERT_TRUE(auth_open_session(&req, cookie_header));

    TEST_ASSERT_NOT_NULL(memchr(cookie_header, '\0', sizeof(cookie_header)));
    TEST_ASSERT_EQUAL_STRING(COOKIE_PREFIX "000102030405060708090a0b0c0d0e0f" COOKIE_ATTRIBUTES, cookie_header);
    TEST_ASSERT_EQUAL_STRING(cookie_header, mock_httpd_resp_set_hdr_last_value);

    session_cookie_t session = {0};
    memcpy(session.hex, cookie_header + strlen(COOKIE_PREFIX), SESSION_ID_HEX_LEN);
    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&session), "the next request with the cookie is let in");
}

// ===================================================================
// Password guessing
// ===================================================================

void test_auth_login_locks_the_client_after_the_free_attempts(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - after the free attempts even the right password waits");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    for (int i = 0; i < LOGIN_LIMITER_FREE_ATTEMPTS; i++) {
        fail_login();
    }

    TEST_ASSERT_EQUAL_INT_MESSAGE(0, try_correct_login(), "a waiting client is refused whatever it sends");
    TEST_ASSERT_EQUAL_STRING("Too many failed login attempts", mock_json_response_error);
    TEST_ASSERT_EQUAL_INT(LOGIN_LIMITER_FIRST_LOCK_MS / 1000, mock_json_response_retry_after);
    TEST_ASSERT_NULL_MESSAGE(mock_httpd_resp_set_hdr_last_value, "no session cookie may be handed out");
}

void test_auth_login_works_again_once_the_wait_is_over(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the right password gets in after the wait");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    for (int i = 0; i < LOGIN_LIMITER_FREE_ATTEMPTS; i++) {
        fail_login();
    }

    advance_time_ms(LOGIN_LIMITER_FIRST_LOCK_MS);
    TEST_ASSERT_EQUAL_INT(1, try_correct_login());
    TEST_ASSERT_EQUAL_INT(-1, mock_json_response_retry_after);
}

void test_auth_login_wait_is_per_client(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a guessing client does not lock out another one");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_http_peer_set_ipv4_client(10);
    for (int i = 0; i < LOGIN_LIMITER_FREE_ATTEMPTS; i++) {
        fail_login();
    }
    TEST_ASSERT_EQUAL_INT(0, try_correct_login());

    mock_http_peer_set_ipv4_client(20);
    TEST_ASSERT_EQUAL_INT(1, try_correct_login());
}

void test_auth_malformed_logins_are_not_counted_as_guesses(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - requests without credentials do not lock the client");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    for (int i = 0; i < (LOGIN_LIMITER_FREE_ATTEMPTS * 2); i++) {
        mock_json_utils_reset();
        mock_json_utils_set_credentials("admin", NULL);
        TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
        TEST_ASSERT_EQUAL_STRING("No login or password in request", mock_json_response_error);
    }

    TEST_ASSERT_EQUAL_INT(1, try_correct_login());
}

void test_auth_successful_login_restores_the_free_attempts(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a successful login forgets the earlier failures");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    for (int i = 0; i < (LOGIN_LIMITER_FREE_ATTEMPTS - 1); i++) {
        fail_login();
    }
    TEST_ASSERT_EQUAL_INT(1, try_correct_login());

    for (int i = 0; i < (LOGIN_LIMITER_FREE_ATTEMPTS - 1); i++) {
        fail_login();
    }
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, try_correct_login(), "the earlier failures must not add up");
}

// ===================================================================
// Session ids, lifetime and dropping
// ===================================================================

static void count_hook_call(void)
{
    hook_calls++;
}

// Whoever keeps something open on a session (the sniffer WebSocket) learns this way when it ends.
void test_auth_session_of_a_request_lives_until_logout(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a kept session id is alive until the logout");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    auth_set_sessions_dropped_hook(count_hook_call);
    session_cookie_t session = login_and_get_session();
    session_cookie_t other = login_and_get_session();

    auth_session_id_t id;
    use_session(&session);
    auth_request_session(&req, &id);
    TEST_ASSERT_TRUE(auth_session_is_alive(&id));

    use_session(&other);
    TEST_ASSERT_EQUAL(ESP_OK, auth_logout_handler(&req));
    TEST_ASSERT_TRUE_MESSAGE(auth_session_is_alive(&id), "another session's logout leaves it be");
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, hook_calls, "whoever keeps a session must hear of a logout");

    use_session(&session);
    TEST_ASSERT_EQUAL(ESP_OK, auth_logout_handler(&req));
    TEST_ASSERT_FALSE(auth_session_is_alive(&id));
    TEST_ASSERT_EQUAL_INT(2, hook_calls);
}

void test_auth_session_of_a_request_ends_a_day_after_the_login(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a kept session id dies with the day");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();
    auth_session_id_t id;
    use_session(&session);
    auth_request_session(&req, &id);

    advance_time_ms(SESSION_LIFETIME_MS - 1);
    TEST_ASSERT_TRUE(auth_session_is_alive(&id));
    advance_time_ms(1);
    TEST_ASSERT_FALSE(auth_session_is_alive(&id));
}

void test_auth_request_without_a_session_has_none(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - no cookie, no session to keep");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    (void)login_and_get_session();
    auth_session_id_t id;
    mock_esp_http_server_set_cookie(NULL);
    auth_request_session(&req, &id);
    TEST_ASSERT_FALSE(auth_session_is_alive(&id));
}

void test_auth_session_cookie_carries_128_random_bits(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the session id is 16 random bytes in lowercase hex");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_esp_random_push(0x03020100);
    mock_esp_random_push(0x07060504);
    mock_esp_random_push(0x0B0A0908);
    mock_esp_random_push(0x0F0E0D0C);

    session_cookie_t session = login_and_get_session();
    TEST_ASSERT_EQUAL_STRING("000102030405060708090a0b0c0d0e0f", session.hex);
    TEST_ASSERT_TRUE(session_is_valid(&session));
}

void test_auth_middleware_rejects_malformed_session_cookies(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - only an exact id of 32 lowercase hex digits is looked up");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();

    session_cookie_t shorter = session;
    shorter.hex[SESSION_ID_HEX_LEN - 1] = '\0';
    TEST_ASSERT_FALSE_MESSAGE(session_is_valid(&shorter), "a prefix of a live id is no id");

    char longer[SESSION_ID_HEX_LEN + 2] = {0};
    snprintf(longer, sizeof(longer), "%s0", session.hex);
    mock_esp_http_server_set_cookie(longer);
    TEST_ASSERT_FALSE_MESSAGE(auth_middleware_check(&req), "a live id with a digit more is no id");

    session_cookie_t upper = session;
    for (int i = 0; i < SESSION_ID_HEX_LEN; i++) {
        upper.hex[i] = (char)toupper((unsigned char)upper.hex[i]);
    }
    if (strcmp(upper.hex, session.hex) != 0) {
        TEST_ASSERT_FALSE_MESSAGE(session_is_valid(&upper), "the id is compared as it was handed out");
    }

    mock_esp_http_server_set_cookie("00000000000000000000000000000000");
    TEST_ASSERT_FALSE_MESSAGE(auth_middleware_check(&req), "all zero marks a free slot, never a session");

    mock_esp_http_server_set_cookie("3141592653");
    TEST_ASSERT_FALSE_MESSAGE(auth_middleware_check(&req), "a number as the old firmware gave out");

    mock_esp_http_server_set_cookie("0001020304050607080g0a0b0c0d0e0f");
    TEST_ASSERT_FALSE(auth_middleware_check(&req));

    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&session), "the real id still works");
}

void test_auth_session_ends_a_day_after_the_login(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a session lives one day, used or not");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();

    advance_time_ms(SESSION_LIFETIME_MS - 1);
    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&session), "still within the day, and in use all along");

    advance_time_ms(1);
    TEST_ASSERT_FALSE_MESSAGE(session_is_valid(&session), "a day after the login the session is over");
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_httpd_resp_set_status_last);

    advance_time_ms(1);
    TEST_ASSERT_FALSE(session_is_valid(&session));
}

// Ten sessions live at once, and an eleventh login replaces the oldest one. A logout in between
// moves the others in the table; the oldest must still be the one to go, not whatever sits where
// the next login used to be written.
void test_auth_new_login_replaces_the_oldest_session(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - beyond ten sessions the oldest one goes");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t sessions[11];
    for (int i = 0; i < 11; i++) {
        sessions[i] = login_and_get_session();
        advance_time_ms(1000);
    }
    TEST_ASSERT_FALSE_MESSAGE(session_is_valid(&sessions[0]), "the eleventh login replaces the first");

    use_session(&sessions[5]);
    TEST_ASSERT_EQUAL(ESP_OK, auth_logout_handler(&req));
    session_cookie_t into_the_free_slot = login_and_get_session();
    advance_time_ms(1000);
    session_cookie_t newest = login_and_get_session();

    TEST_ASSERT_FALSE_MESSAGE(session_is_valid(&sessions[1]), "the oldest session left must go");
    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&sessions[10]), "a newer session must stay");
    for (int i = 2; i < 10; i++) {
        if (i != 5) {
            TEST_ASSERT_TRUE(session_is_valid(&sessions[i]));
        }
    }
    TEST_ASSERT_TRUE(session_is_valid(&into_the_free_slot));
    TEST_ASSERT_TRUE(session_is_valid(&newest));
}

// A software restart keeps the ids but not their creation times: the order of the logins must
// survive it, or the first login after the restart could push out the newest session, as the one
// that started the restart.
void test_auth_new_login_after_a_restart_still_replaces_the_oldest_session(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - after a restart the oldest session still goes first");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t sessions[11];
    for (int i = 0; i < 11; i++) {
        sessions[i] = login_and_get_session();
        advance_time_ms(1000);
    }

    auth_simulate_restart_for_test();
    mock_esp_system_set_reset_reason(ESP_RST_SW);
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t after_restart = login_and_get_session();

    TEST_ASSERT_FALSE_MESSAGE(session_is_valid(&sessions[1]), "the oldest session left must go");
    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&sessions[10]), "the newest one before the restart must stay");
    for (int i = 2; i < 10; i++) {
        TEST_ASSERT_TRUE(session_is_valid(&sessions[i]));
    }
    TEST_ASSERT_TRUE(session_is_valid(&after_restart));
}

void test_auth_drop_other_sessions_keeps_only_the_callers(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a credentials change ends every other session");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    auth_set_sessions_dropped_hook(count_hook_call);
    session_cookie_t first = login_and_get_session();
    session_cookie_t caller = login_and_get_session();
    session_cookie_t third = login_and_get_session();

    use_session(&caller);
    auth_drop_other_sessions(&req);

    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&caller), "the session that changed the credentials stays");
    TEST_ASSERT_FALSE(session_is_valid(&first));
    TEST_ASSERT_FALSE(session_is_valid(&third));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, hook_calls, "the sniffer must hear that sessions were dropped");
}

void test_auth_drop_all_sessions_ends_every_session(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a factory reset ends every session, the caller's too");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    auth_set_sessions_dropped_hook(count_hook_call);
    session_cookie_t first = login_and_get_session();
    session_cookie_t caller = login_and_get_session();

    use_session(&caller);
    auth_drop_all_sessions();

    TEST_ASSERT_FALSE(session_is_valid(&caller));
    TEST_ASSERT_FALSE(session_is_valid(&first));
    TEST_ASSERT_EQUAL_INT(1, hook_calls);

    session_cookie_t again = login_and_get_session();
    TEST_ASSERT_TRUE_MESSAGE(session_is_valid(&again), "logging in again works");
}

void test_auth_drop_all_sessions_before_init_is_harmless(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the Config button may reset before the web server is up");
    LOG_MESSAGE();

    auth_drop_all_sessions();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();
    TEST_ASSERT_TRUE(session_is_valid(&session));
}

void test_auth_sessions_survive_a_software_restart(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a reboot command or an update keeps the sessions");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();

    auth_simulate_restart_for_test();
    mock_esp_system_set_reset_reason(ESP_RST_SW);
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    TEST_ASSERT_TRUE(session_is_valid(&session));
}

void test_auth_sessions_from_before_a_power_loss_never_come_back(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a power-up clears the copy a later reboot would restore");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();

    auth_simulate_restart_for_test();
    mock_esp_system_set_reset_reason(ESP_RST_POWERON);
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    TEST_ASSERT_FALSE(session_is_valid(&session));

    // A reboot command right after the power-up, before anybody logged in again.
    auth_simulate_restart_for_test();
    mock_esp_system_set_reset_reason(ESP_RST_SW);
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    TEST_ASSERT_FALSE(session_is_valid(&session));
}

void test_auth_dropped_sessions_stay_dropped_after_a_software_restart(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a reboot after a factory reset brings no session back");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();
    auth_drop_all_sessions();

    auth_simulate_restart_for_test();
    mock_esp_system_set_reset_reason(ESP_RST_SW);
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    TEST_ASSERT_FALSE(session_is_valid(&session));
}

void test_auth_restored_session_lives_a_day_from_the_restart(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the clock starts again at a reboot, and so does the day");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    session_cookie_t session = login_and_get_session();
    advance_time_ms(SESSION_LIFETIME_MS - MS_PER_HOUR);

    auth_simulate_restart_for_test();
    mock_esp_timer_reset();
    mock_esp_system_set_reset_reason(ESP_RST_SW);
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    advance_time_ms(SESSION_LIFETIME_MS - 1);
    TEST_ASSERT_TRUE(session_is_valid(&session));
    advance_time_ms(1);
    TEST_ASSERT_FALSE(session_is_valid(&session));
}

// ===================================================================
// Current password for a credentials change
// ===================================================================

static auth_current_pass_result_t check_current(const char *current_pass, uint32_t *wait_seconds)
{
    return auth_check_current_password(&req, current_pass, wait_seconds);
}

void test_auth_current_password_is_not_needed_without_a_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - without a password there is none to confirm");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("");
    uint32_t wait = 0;

    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_OK, check_current(NULL, &wait));
    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_OK, check_current("anything", &wait));
    TEST_ASSERT_EQUAL_UINT32(0, wait);
}

void test_auth_admin_is_an_ordinary_password_now(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - admin kept from an earlier version is a plain password");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("admin");
    uint32_t wait = 0;

    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_WRONG, check_current(NULL, &wait));
    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_OK, check_current("admin", &wait));

    mock_json_utils_reset();
    mock_json_utils_set_credentials("admin", "admin");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_auth);
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_password_set);
    TEST_ASSERT_NOT_NULL_MESSAGE(mock_httpd_resp_set_hdr_last_value, "a real login opens a session");
}

void test_auth_current_password_must_match(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the right current password confirms, others do not");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    uint32_t wait = 0;

    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_OK, check_current("wirenboard", &wait));
    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_WRONG, check_current("guess", &wait));
    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_WRONG, check_current("", &wait));
    TEST_ASSERT_EQUAL_MESSAGE(AUTH_CURRENT_PASS_WRONG, check_current(NULL, &wait), "not sent is not confirmed");
}

// A change of the credentials refused for want of the current password tells its client that the
// login or password it carries is not the stored one: without the count a session could guess the
// password that way at full speed.
void test_auth_missing_current_password_counts_as_a_guess(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a change without the current password is a guess");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    uint32_t wait = 0;
    for (int i = 0; i < LOGIN_LIMITER_FREE_ATTEMPTS; i++) {
        TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_WRONG, check_current(NULL, &wait));
    }

    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_WAIT, check_current("wirenboard", &wait));
    TEST_ASSERT_EQUAL_UINT32(LOGIN_LIMITER_FIRST_LOCK_MS / 1000, wait);
}

void test_auth_client_wait_follows_the_failed_logins(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the wait of a client after failed logins");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    TEST_ASSERT_EQUAL_UINT32(0, auth_client_wait_seconds(&req));
    for (int i = 0; i < LOGIN_LIMITER_FREE_ATTEMPTS; i++) {
        fail_login();
    }
    TEST_ASSERT_EQUAL_UINT32(LOGIN_LIMITER_FIRST_LOCK_MS / 1000, auth_client_wait_seconds(&req));

    mock_setting_items_set_pass("");
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, auth_client_wait_seconds(&req), "without a password nobody waits");
}

void test_auth_wrong_current_passwords_share_the_login_count(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a stolen session cannot guess the password faster than a login");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    uint32_t wait = 0;
    for (int i = 0; i < (LOGIN_LIMITER_FREE_ATTEMPTS - 1); i++) {
        fail_login();
    }
    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_WRONG, check_current("guess", &wait));

    TEST_ASSERT_EQUAL_MESSAGE(AUTH_CURRENT_PASS_WAIT, check_current("wirenboard", &wait),
                              "a waiting client is refused even with the right password");
    TEST_ASSERT_EQUAL_UINT32(LOGIN_LIMITER_FIRST_LOCK_MS / 1000, wait);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, try_correct_login(), "the login waits as well");

    advance_time_ms(LOGIN_LIMITER_FIRST_LOCK_MS);
    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_OK, check_current("wirenboard", &wait));
    TEST_ASSERT_EQUAL_UINT32(0, wait);
}

// A failed read of the storage gives setting_items_read() the default, and the default password is
// none: neither a login nor the current password may be checked against that.
void test_auth_password_read_failure_lets_no_empty_password_in(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - an unreadable password is not taken for none");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_read_should_fail = true;

    mock_json_utils_reset();
    mock_json_utils_set_credentials("admin", "");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, mock_json_response_auth, "the empty password must be refused");

    uint32_t wait = 0;
    TEST_ASSERT_EQUAL(AUTH_CURRENT_PASS_WRONG, check_current("", &wait));
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_auth_init_creates_the_session_mutex_once);
    RUN_TEST(test_auth_init_reads_the_reset_reason_only_on_the_first_call);
    RUN_TEST(test_auth_init_keeps_the_sessions_across_an_http_server_restart);

    RUN_TEST(test_auth_login_with_wrong_password_is_rejected);
    RUN_TEST(test_auth_login_rejects_a_body_over_the_size_limit);
    RUN_TEST(test_auth_login_accepts_a_body_at_the_size_limit);
    RUN_TEST(test_auth_middleware_rejects_an_unknown_session);
    RUN_TEST(test_auth_logout_invalidates_the_session);
    RUN_TEST(test_auth_session_of_a_request_lives_until_logout);
    RUN_TEST(test_auth_session_of_a_request_ends_a_day_after_the_login);
    RUN_TEST(test_auth_request_without_a_session_has_none);

    RUN_TEST(test_auth_login_reports_that_a_password_is_set);
    RUN_TEST(test_auth_failed_login_says_nothing_about_the_password);
    RUN_TEST(test_auth_session_check_reports_that_a_password_is_set);
    RUN_TEST(test_auth_session_check_without_a_session_says_nothing);
    RUN_TEST(test_auth_password_is_set_follows_the_stored_password);
    RUN_TEST(test_auth_password_read_failure_keeps_the_device_closed);
    RUN_TEST(test_auth_password_is_read_again_only_after_a_write);
    RUN_TEST(test_auth_failed_password_read_is_not_kept);

    RUN_TEST(test_auth_without_a_password_every_request_is_let_in);
    RUN_TEST(test_auth_middleware_asks_for_a_session_once_a_password_is_set);
    RUN_TEST(test_auth_login_without_a_password_lets_anybody_in);
    RUN_TEST(test_auth_login_without_a_password_leaves_the_wait_alone);
    RUN_TEST(test_auth_session_check_without_a_password_reports_none);
    RUN_TEST(test_auth_every_session_is_alive_without_a_password);
    RUN_TEST(test_auth_no_session_is_alive_before_init_even_without_a_password);
    RUN_TEST(test_auth_open_session_sets_a_working_cookie);

    RUN_TEST(test_auth_login_locks_the_client_after_the_free_attempts);
    RUN_TEST(test_auth_login_works_again_once_the_wait_is_over);
    RUN_TEST(test_auth_login_wait_is_per_client);
    RUN_TEST(test_auth_malformed_logins_are_not_counted_as_guesses);
    RUN_TEST(test_auth_successful_login_restores_the_free_attempts);

    RUN_TEST(test_auth_session_cookie_carries_128_random_bits);
    RUN_TEST(test_auth_middleware_rejects_malformed_session_cookies);
    RUN_TEST(test_auth_session_ends_a_day_after_the_login);
    RUN_TEST(test_auth_new_login_replaces_the_oldest_session);
    RUN_TEST(test_auth_new_login_after_a_restart_still_replaces_the_oldest_session);
    RUN_TEST(test_auth_drop_other_sessions_keeps_only_the_callers);
    RUN_TEST(test_auth_drop_all_sessions_ends_every_session);
    RUN_TEST(test_auth_drop_all_sessions_before_init_is_harmless);
    RUN_TEST(test_auth_sessions_survive_a_software_restart);
    RUN_TEST(test_auth_sessions_from_before_a_power_loss_never_come_back);
    RUN_TEST(test_auth_dropped_sessions_stay_dropped_after_a_software_restart);
    RUN_TEST(test_auth_restored_session_lives_a_day_from_the_restart);

    RUN_TEST(test_auth_current_password_is_not_needed_without_a_password);
    RUN_TEST(test_auth_admin_is_an_ordinary_password_now);
    RUN_TEST(test_auth_current_password_must_match);
    RUN_TEST(test_auth_missing_current_password_counts_as_a_guess);
    RUN_TEST(test_auth_client_wait_follows_the_failed_logins);
    RUN_TEST(test_auth_wrong_current_passwords_share_the_login_count);
    RUN_TEST(test_auth_password_read_failure_lets_no_empty_password_in);

    return UNITY_END();
}
