// Stub for auth middleware — HTTP handler tests are not the focus here.
#include "auth.h"
#include <string.h>

bool auth_middleware_check(httpd_req_t *req)
{
    (void)req;
    return true;
}

esp_err_t auth_init(void)
{
    return ESP_OK;
}

esp_err_t auth_login_handler(httpd_req_t *req)
{
    (void)req;
    return ESP_OK;
}

esp_err_t auth_logout_handler(httpd_req_t *req)
{
    (void)req;
    return ESP_OK;
}

esp_err_t auth_session_check_handler(httpd_req_t *req)
{
    (void)req;
    return ESP_OK;
}

// Counts the drops settings_post_handler() asks for after a credentials change.
int mock_auth_drop_other_sessions_called = 0;

void auth_drop_other_sessions(httpd_req_t *req)
{
    (void)req;
    mock_auth_drop_other_sessions_called++;
}

// What auth_check_current_password() answers, and what it was asked.
auth_current_pass_result_t mock_auth_check_current_password_result = AUTH_CURRENT_PASS_OK;
uint32_t mock_auth_check_current_password_wait = 0;
int mock_auth_check_current_password_called = 0;
char mock_auth_check_current_password_last[64];
bool mock_auth_check_current_password_last_was_null = false;

auth_current_pass_result_t auth_check_current_password(httpd_req_t *req, const char *current_pass,
                                                       uint32_t *wait_seconds)
{
    (void)req;
    mock_auth_check_current_password_called++;
    mock_auth_check_current_password_last_was_null = (current_pass == NULL);
    mock_auth_check_current_password_last[0] = '\0';
    if (current_pass != NULL) {
        strncpy(mock_auth_check_current_password_last, current_pass,
                sizeof(mock_auth_check_current_password_last) - 1);
    }
    *wait_seconds = mock_auth_check_current_password_wait;
    return mock_auth_check_current_password_result;
}
