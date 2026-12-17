/* auth mock for the info_handlers unit test: the symbols the translation unit's
 * neighbours reference. The session is checked before the handlers run, by the web
 * server, so nothing here decides what a handler does. */

#include "auth.h"

esp_err_t auth_init(void)                               { return ESP_OK; }
esp_err_t auth_login_handler(httpd_req_t *req)          { (void)req; return ESP_OK; }
esp_err_t auth_logout_handler(httpd_req_t *req)         { (void)req; return ESP_OK; }
esp_err_t auth_session_check_handler(httpd_req_t *req)  { (void)req; return ESP_OK; }
