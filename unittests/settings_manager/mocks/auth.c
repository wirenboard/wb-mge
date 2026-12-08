// Stub for auth middleware — HTTP handler tests are not the focus here.
#include "auth.h"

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
