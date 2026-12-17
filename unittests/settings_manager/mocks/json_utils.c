#include "json_utils.h"
#include "cJSON.h"
#include <string.h>

// The parsed body the next json_utils_receive_json() hands to the handler; taken over by it.
static cJSON *mock_next_request = NULL;

void mock_json_utils_set_request(cJSON *request)
{
    mock_next_request = request;
}

cJSON *json_utils_receive_json(httpd_req_t *req)
{
    (void)req;
    cJSON *request = mock_next_request;
    mock_next_request = NULL;
    return request;
}

// What the last response said: "error" and "retry_after" (-1 when absent).
static char mock_last_error[128];
static int mock_last_retry_after = -1;

const char *mock_json_utils_last_response_error(void)
{
    return mock_last_error;
}

int mock_json_utils_last_response_retry_after(void)
{
    return mock_last_retry_after;
}

void json_utils_send_response(httpd_req_t *req, cJSON *req_json, cJSON *resp_json)
{
    (void)req;
    mock_last_error[0] = '\0';
    mock_last_retry_after = -1;
    cJSON *error = resp_json ? cJSON_GetObjectItem(resp_json, "error") : NULL;
    if (cJSON_IsString(error)) {
        strncpy(mock_last_error, error->valuestring, sizeof(mock_last_error) - 1);
        mock_last_error[sizeof(mock_last_error) - 1] = '\0';
    }
    cJSON *retry_after = resp_json ? cJSON_GetObjectItem(resp_json, "retry_after") : NULL;
    if (cJSON_IsNumber(retry_after)) {
        mock_last_retry_after = retry_after->valueint;
    }
    if (req_json) {
        cJSON_Delete(req_json);
    }
    if (resp_json) {
        cJSON_Delete(resp_json);
    }
}

esp_err_t json_utils_send_error(httpd_req_t *req, const char *error_message)
{
    (void)req;
    (void)error_message;
    return ESP_OK;
}

void json_utils_cleanup(cJSON *req_json, cJSON *resp_json)
{
    if (req_json) {
        cJSON_Delete(req_json);
    }
    if (resp_json) {
        cJSON_Delete(resp_json);
    }
}
