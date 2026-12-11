#include <stdbool.h>
#include "sniffer.h"          /* provides httpd_handle_t in __unittest_env__, before auth.h needs it */
#include "auth.h"

/* Stub implementation of auth_middleware_check for sniffer unit tests.
 * Always returns true so that HTTP handler logic under test is reachable. */
bool auth_middleware_check(httpd_req_t *req)
{
    (void)req;
    return true;
}

/* The hook sniffer_init() registers; tests call it the way auth does after a logout or after
 * dropping sessions. */
void (*mock_auth_sessions_dropped_hook)(void) = NULL;

void auth_set_sessions_dropped_hook(void (*hook)(void))
{
    mock_auth_sessions_dropped_hook = hook;
}

/* The session every request comes with, and whether the sessions asked about are alive. */
auth_session_id_t mock_auth_request_session_id = {0};
bool mock_auth_session_alive = true;
auth_session_id_t mock_auth_session_is_alive_last_id = {0};

void auth_request_session(httpd_req_t *req, auth_session_id_t *id)
{
    (void)req;
    *id = mock_auth_request_session_id;
}

bool auth_session_is_alive(const auth_session_id_t *id)
{
    mock_auth_session_is_alive_last_id = *id;
    return mock_auth_session_alive;
}
