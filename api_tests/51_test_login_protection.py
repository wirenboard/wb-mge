"""Protection of the web interface login.

Every device leaves the factory with the same password. The device reports that it is still in
place (password_change_required in POST /auth and GET /session) and the web interface then makes
the user set another one; the API itself keeps working with it, so scripts that log in with the
factory password are not broken. A new password must be 8 to 31 printable characters and differ
from the login, so the factory one cannot be set again.

Password guessing is slowed down per client: after five failed logins in a row the client waits
1 s before its next attempt, twice as long after every further failure, up to 60 s. While it
waits, POST /auth refuses even the right password, still with HTTP 200 and "auth": false, and says
in "retry_after" how many seconds are left.
"""

import time

import requests

from api_client import WBMGEAPI

FREE_ATTEMPTS = 5
WRONG_PASSWORD = "not-the-password"
NEW_PASSWORD = "operator12"
LOCKED_ERROR = "Too many failed login attempts"
WRONG_ERROR = "Invalid login or password"
PASS_EQUALS_LOGIN_ERROR = "Password must differ from the login"
# Longest lock the tests below can run into; waited out before giving the client back.
LONGEST_LOCK_S = 2


def _post_auth(api, login, password):
    """POST /auth from a client of its own, so the shared api session keeps its cookie."""
    resp = requests.post(f"{api.base_url}/auth", json={"login": login, "pass": password}, timeout=10)
    assert resp.status_code == 200, f"POST /auth must answer 200, got {resp.status_code}: {resp.text}"
    return resp.json()


def _restore_factory_credentials(api, snapshot):
    """The factory password is too short to be set again, so the way back to it is the factory reset
    of the settings; every other setting is then put back from the snapshot."""
    resp = api.execute_command("set_default_settings")
    assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
    resp = api.update_settings(snapshot)
    assert resp.status_code == 200 and resp.json().get("success") is True, \
        f"cannot put the settings back: {resp.status_code} {resp.text}"


def _wait_out_and_log_in(api):
    """Leave the client unlocked for the tests that follow: a successful login clears its record."""
    deadline = time.monotonic() + LONGEST_LOCK_S + 3
    while True:
        data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD)
        if data.get("auth") is True:
            return
        assert time.monotonic() < deadline, f"the client is still locked: {data}"
        time.sleep(data.get("retry_after", 1))


def test_factory_password_is_reported_at_login_and_in_the_session(api):
    data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD)
    assert data.get("auth") is True
    assert data.get("password_change_required") is True

    resp = api.get_session()
    assert resp.status_code == 200
    assert resp.json() == {"password_change_required": True}


def test_api_keeps_working_with_the_factory_password(api):
    # The requirement is the web interface's to enforce: scripts that log in with the factory
    # password (production test, OTA from make) must not lose the API.
    resp = api.get_settings()
    assert resp.status_code == 200


def test_refused_login_says_nothing_about_the_password(api):
    data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WRONG_PASSWORD)
    assert data == {"error": WRONG_ERROR, "auth": False}
    _wait_out_and_log_in(api)


def test_password_shorter_than_8_characters_is_refused(api):
    resp = api.update_settings({"pass": "short12"})
    assert resp.status_code == 200
    assert resp.json().get("success") is False
    assert api.get_session().json() == {"password_change_required": True}


def test_password_equal_to_the_login_is_refused(api):
    resp = api.update_settings({"login": NEW_PASSWORD, "pass": NEW_PASSWORD})
    assert resp.status_code == 200
    body = resp.json()
    assert body.get("success") is False
    assert body.get("error") == PASS_EQUALS_LOGIN_ERROR
    assert api.get_settings().json().get("login") == WBMGEAPI.DEFAULT_LOGIN, "nothing may be written"
    assert api.get_session().json() == {"password_change_required": True}


def test_resending_the_stored_password_with_other_settings_is_accepted(api):
    # Clients written for older firmware resend the password with the rest of the settings, as the
    # System page then did with every save of its form; the factory one is below the length rule
    # and repeats the login, and must still not block the rest of the settings.
    snapshot = api.get_settings().json()
    resp = api.update_settings({
        "login": WBMGEAPI.DEFAULT_LOGIN,
        "pass": WBMGEAPI.DEFAULT_PASSWORD,
        "web_port": snapshot["web_port"],
    })
    assert resp.status_code == 200
    assert resp.json().get("success") is True, resp.text


def test_new_password_clears_the_requirement_and_the_factory_one_cannot_come_back(api):
    snapshot = api.get_settings().json()
    try:
        resp = api.update_settings({"pass": NEW_PASSWORD})
        assert resp.status_code == 200 and resp.json().get("success") is True, resp.text

        resp = api.get_session()
        assert resp.json() == {"password_change_required": False}

        data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, NEW_PASSWORD)
        assert data.get("auth") is True
        assert data.get("password_change_required") is False

        resp = api.update_settings({"pass": WBMGEAPI.DEFAULT_PASSWORD, "current_pass": NEW_PASSWORD})
        assert resp.json().get("success") is False, "the factory password must not be settable again"
        assert resp.json().get("error") != "Current password is wrong", resp.text
    finally:
        _restore_factory_credentials(api, snapshot)

    assert api.get_session().json() == {"password_change_required": True}


def test_client_waits_after_five_failed_logins(api):
    try:
        for attempt in range(FREE_ATTEMPTS):
            data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WRONG_PASSWORD)
            assert data == {"error": WRONG_ERROR, "auth": False}, f"failure {attempt + 1}: {data}"

        # The fifth failure locks the client for 1 s. Waiting that out and failing once more makes
        # it 2 s, a window wide enough for the next request to land in even on a slow emulator.
        time.sleep(1.1)
        data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WRONG_PASSWORD)
        assert data == {"error": WRONG_ERROR, "auth": False}

        data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD)
        assert data.get("auth") is False, "a waiting client is refused even with the right password"
        assert data.get("error") == LOCKED_ERROR
        assert data.get("retry_after") in (1, 2), data
        assert "password_change_required" not in data

        time.sleep(data["retry_after"] + 0.2)
        data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD)
        assert data.get("auth") is True, "the right password gets in once the wait is over"
    finally:
        _wait_out_and_log_in(api)


def test_successful_login_restores_the_free_attempts(api):
    try:
        for _ in range(FREE_ATTEMPTS - 1):
            assert _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WRONG_PASSWORD).get("auth") is False
        assert _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD).get("auth") is True

        for _ in range(FREE_ATTEMPTS - 1):
            data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WRONG_PASSWORD)
            assert data.get("error") == WRONG_ERROR, f"the earlier failures must not add up: {data}"
        assert _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD).get("auth") is True
    finally:
        _wait_out_and_log_in(api)
