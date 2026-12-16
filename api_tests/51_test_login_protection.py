"""Protection of the web interface login.

A device leaves the factory, and comes back from a reset of its settings, without a password.
Everything is open then: every request is let in without a session, POST /auth takes any login and
password without opening one, and POST /auth and GET /session say "password_set": false. The first
password needs no current one, and the request that sets it gets a session; from then on a request
without a session is refused. A password must be 8 to 31 printable characters and differ from the
login, so it cannot be removed over the API, nor set to admin, the factory password of earlier
versions.

Password guessing is slowed down per client: after five failed logins in a row the client waits
1 s before its next attempt, twice as long after every further failure, up to 60 s. While it
waits, POST /auth refuses even the right password, still with HTTP 200 and "auth": false, and says
in "retry_after" how many seconds are left.
"""

import time

import pytest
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


@pytest.fixture
def no_password(api):
    """The device as it leaves the factory: no password. The reset is sent with a request of its
    own, as execute_command() would give the device the suite's password back at once. Afterwards
    the device gets the suite's password and every other setting back."""
    snapshot = api.get_settings().json()
    resp = requests.post(f"{api.base_url}/cmd", json={"cmd": "set_default_settings"},
                         cookies=api.session.cookies, timeout=30)
    assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
    yield
    assert api.establish_password(), "cannot give the device the suite's password back"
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


def test_password_set_is_reported_at_login_and_in_the_session(api):
    data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD)
    assert data.get("auth") is True
    assert data.get("password_set") is True

    resp = api.get_session()
    assert resp.status_code == 200
    assert resp.json() == {"password_set": True}


def test_refused_login_says_nothing_about_the_password(api):
    data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WRONG_PASSWORD)
    assert data == {"error": WRONG_ERROR, "auth": False}
    _wait_out_and_log_in(api)


@pytest.mark.parametrize("password", ["", "short12", WBMGEAPI.LEGACY_PASSWORD])
def test_password_shorter_than_8_characters_is_refused(api, password):
    # The empty one would remove the password, admin is the factory one of earlier versions.
    resp = api.update_settings({"pass": password, "current_pass": WBMGEAPI.DEFAULT_PASSWORD})
    assert resp.status_code == 200
    body = resp.json()
    assert body.get("success") is False
    assert body.get("error") != "Current password is wrong", body
    assert api.get_session().json() == {"password_set": True}
    assert _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD).get("auth") is True


def test_password_equal_to_the_login_is_refused(api):
    resp = api.update_settings({"login": NEW_PASSWORD, "pass": NEW_PASSWORD,
                                "current_pass": WBMGEAPI.DEFAULT_PASSWORD})
    assert resp.status_code == 200
    body = resp.json()
    assert body.get("success") is False
    assert body.get("error") == PASS_EQUALS_LOGIN_ERROR
    assert api.get_settings().json().get("login") == WBMGEAPI.DEFAULT_LOGIN, "nothing may be written"
    assert api.get_session().json() == {"password_set": True}


def test_resending_the_stored_password_with_other_settings_is_accepted(api):
    # Clients written for older firmware resend the password with the rest of the settings, as the
    # System page then did with every save of its form; a password set before the current rules
    # (shorter than 8 characters, or admin) must not block the rest of the settings.
    snapshot = api.get_settings().json()
    resp = api.update_settings({
        "login": WBMGEAPI.DEFAULT_LOGIN,
        "pass": WBMGEAPI.DEFAULT_PASSWORD,
        "web_port": snapshot["web_port"],
    })
    assert resp.status_code == 200
    assert resp.json().get("success") is True, resp.text


def test_without_a_password_everything_is_open(api, no_password):
    plain = requests.Session()
    resp = plain.get(f"{api.base_url}/session", timeout=10)
    assert resp.status_code == 200 and resp.json() == {"password_set": False}, resp.text
    resp = plain.get(f"{api.base_url}/settings", timeout=30)
    assert resp.status_code == 200, f"GET /settings without a session: {resp.status_code}"

    # Scripts written for the admin/admin of earlier versions keep getting in, and so does anyone.
    for login, password in ((WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.LEGACY_PASSWORD), ("anyone", "anything")):
        resp = plain.post(f"{api.base_url}/auth", json={"login": login, "pass": password}, timeout=10)
        assert resp.status_code == 200
        assert resp.json() == {"auth": True, "password_set": False}, resp.text
        assert "Set-Cookie" not in resp.headers, "no session may be opened without a password"
    assert "session_id" not in plain.cookies


def test_without_a_password_a_bad_one_is_still_refused(api, no_password):
    plain = requests.Session()
    for body in ({"pass": "short12"}, {"login": NEW_PASSWORD, "pass": NEW_PASSWORD}):
        resp = plain.post(f"{api.base_url}/settings", json=body, timeout=30)
        assert resp.status_code == 200
        assert resp.json().get("success") is False, f"{body}: {resp.text}"
    resp = plain.get(f"{api.base_url}/session", timeout=10)
    assert resp.json() == {"password_set": False}, "nothing may be written"


def test_first_password_needs_no_current_one_and_logs_its_client_in(api, no_password):
    setter = requests.Session()
    resp = setter.post(f"{api.base_url}/settings",
                       json={"login": WBMGEAPI.DEFAULT_LOGIN, "pass": WBMGEAPI.DEFAULT_PASSWORD}, timeout=30)
    assert resp.status_code == 200 and resp.json().get("success") is True, resp.text
    assert "session_id" in setter.cookies, "the client that set the first password must get a session"

    resp = requests.get(f"{api.base_url}/settings", timeout=30)
    assert resp.status_code == 401, "with a password set a request without a session must be refused"
    resp = setter.get(f"{api.base_url}/session", timeout=10)
    assert resp.status_code == 200 and resp.json() == {"password_set": True}, resp.text

    assert _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WRONG_PASSWORD).get("auth") is False
    data = _post_auth(api, WBMGEAPI.DEFAULT_LOGIN, WBMGEAPI.DEFAULT_PASSWORD)
    assert data.get("auth") is True and data.get("password_set") is True, data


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
        assert "password_set" not in data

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
