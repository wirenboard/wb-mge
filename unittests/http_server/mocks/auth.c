#include "auth.h"
#include <string.h>

esp_err_t auth_init(void)
{
    mock_auth_init_call_count++;
    return mock_auth_init_return_value;
}

esp_err_t auth_login_handler(httpd_req_t *req)
{
    mock_auth_login_handler_called = 1;
    return ESP_OK;
}

esp_err_t auth_logout_handler(httpd_req_t *req)
{
    mock_auth_logout_handler_called = 1;
    return ESP_OK;
}

esp_err_t auth_session_check_handler(httpd_req_t *req)
{
    mock_auth_session_check_handler_called = 1;
    return ESP_OK;
}

bool auth_middleware_check(httpd_req_t *req)
{
    if (mock_auth_has_session) {
        return true;
    }
    httpd_resp_set_status(req, "401 Unauthorized");
    httpd_resp_send(req, NULL, 0);
    return false;
}

void auth_request_session(httpd_req_t *req, auth_session_id_t *id)
{
    (void)req;
    memset(id, 0, sizeof(*id));
}

bool auth_session_is_alive(const auth_session_id_t *id)
{
    (void)id;
    return mock_auth_has_session;
}
