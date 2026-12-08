#include "unity.h"
#include "console_log.h"

#include "auth.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "login_limiter.h"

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

void mock_http_peer_reset(void);
void mock_http_peer_set_ipv4_client(uint8_t last_byte);

extern int mock_json_response_password_change_required;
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

    memset(&req, 0, sizeof(req));
}

void tearDown(void)
{
}

// Log in with the mocked credentials and return the session id the handler put in the cookie.
static uint32_t login_and_get_session_id(uint32_t random_value)
{
    mock_esp_random_push(random_value);
    mock_json_utils_set_credentials("admin", "wirenboard");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_json_response_auth, "the login must be accepted");
    TEST_ASSERT_NOT_NULL_MESSAGE(mock_httpd_resp_set_hdr_last_value, "a session cookie must be set");
    return random_value;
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
    mock_esp_random_push(0x1234ABCD);
    mock_json_utils_set_credentials("admin", "wirenboard");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));
    return mock_json_response_auth;
}

static void advance_time_ms(uint64_t ms)
{
    mock_esp_timer_get_time_value += ms * 1000;
}

// Point the next request at a session id, as the browser's Cookie header would.
static void set_session_cookie(uint32_t session_id)
{
    static char cookie[32];
    snprintf(cookie, sizeof(cookie), "%u", (unsigned)session_id);
    mock_esp_http_server_set_cookie(cookie);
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
    uint32_t session_id = login_and_get_session_id(0x1234ABCD);

    // The settings update task restarts the web server, which re-inits auth.
    TEST_ASSERT_EQUAL(ESP_OK, auth_init());

    set_session_cookie(session_id);
    TEST_ASSERT_TRUE_MESSAGE(auth_middleware_check(&req),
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
    login_and_get_session_id(0x1234ABCD);
    TEST_ASSERT_EQUAL_INT(0, mock_json_utils_send_error_called);
}

void test_auth_middleware_rejects_an_unknown_session(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - an unknown session id gets a 401");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    login_and_get_session_id(0x1234ABCD);

    set_session_cookie(0xDEADBEEF);     // never issued
    TEST_ASSERT_FALSE(auth_middleware_check(&req));
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_httpd_resp_set_status_last);
}

void test_auth_logout_invalidates_the_session(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - logout drops the session");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    uint32_t session_id = login_and_get_session_id(0x1234ABCD);

    set_session_cookie(session_id);
    TEST_ASSERT_TRUE(auth_middleware_check(&req));

    TEST_ASSERT_EQUAL(ESP_OK, auth_logout_handler(&req));
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_logout);

    TEST_ASSERT_FALSE_MESSAGE(auth_middleware_check(&req),
        "the session id must stop working once it was logged out");
}

// ===================================================================
// Factory password
// ===================================================================

void test_auth_login_with_the_factory_password_asks_for_a_new_one(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - the factory password is reported");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("admin");

    mock_esp_random_push(0x1234ABCD);
    mock_json_utils_set_credentials("admin", "admin");
    TEST_ASSERT_EQUAL(ESP_OK, auth_login_handler(&req));

    TEST_ASSERT_EQUAL_INT_MESSAGE(1, mock_json_response_auth, "the factory password still logs in");
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_password_change_required);
}

void test_auth_login_with_a_changed_password_asks_for_nothing(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a changed password is not reported");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    login_and_get_session_id(0x1234ABCD);

    TEST_ASSERT_EQUAL_INT(0, mock_json_response_password_change_required);
}

void test_auth_failed_login_says_nothing_about_the_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - a refused login does not tell whether the password is the factory one");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("admin");

    fail_login();
    TEST_ASSERT_EQUAL_INT(-1, mock_json_response_password_change_required);
}

void test_auth_session_check_reports_the_factory_password(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - GET /session reports the factory password");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    set_session_cookie(login_and_get_session_id(0x1234ABCD));

    mock_json_utils_reset();
    TEST_ASSERT_EQUAL(ESP_OK, auth_session_check_handler(&req));
    TEST_ASSERT_EQUAL_INT(0, mock_json_response_password_change_required);

    mock_setting_items_set_pass("admin");
    mock_json_utils_reset();
    TEST_ASSERT_EQUAL(ESP_OK, auth_session_check_handler(&req));
    TEST_ASSERT_EQUAL_INT(1, mock_json_response_password_change_required);
}

void test_auth_session_check_without_a_session_says_nothing(void)
{
    LOG_MESSAGE();
    LOG_COLORED_MESSAGE(CONS_COLOR_LIGHT_BLUE, "Test auth - GET /session without a session is a bare 401");
    LOG_MESSAGE();

    TEST_ASSERT_EQUAL(ESP_OK, auth_init());
    mock_setting_items_set_pass("admin");

    TEST_ASSERT_EQUAL(ESP_OK, auth_session_check_handler(&req));
    TEST_ASSERT_EQUAL_STRING("401 Unauthorized", mock_httpd_resp_set_status_last);
    TEST_ASSERT_EQUAL_INT(-1, mock_json_response_password_change_required);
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

    RUN_TEST(test_auth_login_with_the_factory_password_asks_for_a_new_one);
    RUN_TEST(test_auth_login_with_a_changed_password_asks_for_nothing);
    RUN_TEST(test_auth_failed_login_says_nothing_about_the_password);
    RUN_TEST(test_auth_session_check_reports_the_factory_password);
    RUN_TEST(test_auth_session_check_without_a_session_says_nothing);

    RUN_TEST(test_auth_login_locks_the_client_after_the_free_attempts);
    RUN_TEST(test_auth_login_works_again_once_the_wait_is_over);
    RUN_TEST(test_auth_login_wait_is_per_client);
    RUN_TEST(test_auth_malformed_logins_are_not_counted_as_guesses);
    RUN_TEST(test_auth_successful_login_restores_the_free_attempts);

    return UNITY_END();
}
