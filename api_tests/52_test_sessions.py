"""Web interface sessions.

A session id is 128 random bits, written as 32 lowercase hex digits in the session_id cookie.
A session ends a day after its login, or after the software restart it survived (checked by the
host unit tests: QEMU cannot wait a day), on logout, when ten newer logins push it out, and when
the sessions are dropped:

- a change of the login or the password ends every session except the one that made it;
  resending the stored credentials, as the System page does with the login on every save, changes
  nothing;
- a factory reset of the settings ends every session, the caller's too. It also leaves the device
  without a password, when every request is let in, so the ended sessions show only once a
  password is set again.

The sniffer WebSocket checks the session only when it is opened, so the device closes it once that
session ends: a stolen or forgotten session must not keep watching the bus after the owner logged
out or changed the password. A session that runs out after a day is caught within 30 s (host unit
tests).
"""

import re
import time
from urllib.parse import urlparse

import requests
import websocket

from api_client import WBMGEAPI

NEW_PASSWORD = "operator12"
SESSION_ID_PATTERN = re.compile(r"^[0-9a-f]{32}$")


def _login(api, password=WBMGEAPI.DEFAULT_PASSWORD):
    """A second browser: its own login and its own session cookie."""
    session = requests.Session()
    resp = session.post(f"{api.base_url}/auth",
                        json={"login": WBMGEAPI.DEFAULT_LOGIN, "pass": password}, timeout=10)
    assert resp.status_code == 200 and resp.json().get("auth") is True, resp.text
    return session


def _session_status(api, session):
    return session.get(f"{api.base_url}/session", timeout=10).status_code


def _restore_suite_credentials(api, snapshot):
    """A factory reset leads back whatever password the test left; execute_command() then gives the
    device the suite's one again, and every other setting is put back from the snapshot."""
    resp = api.execute_command("set_default_settings")
    assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
    resp = api.update_settings(snapshot)
    assert resp.status_code == 200 and resp.json().get("success") is True, resp.text


def _open_sniffer_ws(api, session):
    parsed = urlparse(api.base_url)
    ws = websocket.WebSocket()
    ws.settimeout(60)
    cookies = "; ".join(f"{k}={v}" for k, v in session.cookies.items())
    ws.connect(f"ws://{parsed.hostname}:{parsed.port or 80}/sniffer/ws", cookie=cookies)
    return ws


def _closed_by_server(ws, timeout_s):
    """True once the server closes the WebSocket within timeout_s; packets on the way are skipped."""
    deadline = time.monotonic() + timeout_s
    while True:
        left = deadline - time.monotonic()
        if left <= 0:
            return False
        ws.settimeout(left)
        try:
            frame = ws.recv()
        except (websocket.WebSocketConnectionClosedException, ConnectionResetError, OSError):
            return True
        except websocket.WebSocketTimeoutException:
            return False
        if frame in ("", b""):
            return True                 # a close frame


def test_session_id_is_128_random_bits_in_hex(api):
    first = _login(api)
    second = _login(api)
    first_id = first.cookies.get("session_id")
    second_id = second.cookies.get("session_id")

    assert SESSION_ID_PATTERN.match(first_id or ""), f"unexpected session id: {first_id!r}"
    assert SESSION_ID_PATTERN.match(second_id or ""), f"unexpected session id: {second_id!r}"
    assert first_id != second_id


def test_cookies_other_than_a_live_id_are_refused(api):
    live_id = _login(api).cookies.get("session_id")
    for cookie in ("3141592653", live_id[:-1], live_id + "0", live_id.upper(), "0" * 32):
        if cookie == live_id:
            continue
        resp = requests.get(f"{api.base_url}/session", cookies={"session_id": cookie}, timeout=10)
        assert resp.status_code == 401, f"cookie {cookie!r} must not open a session"


def test_password_change_ends_every_other_session(api):
    snapshot = api.get_settings().json()
    other = _login(api)
    try:
        resp = api.update_settings({"pass": NEW_PASSWORD, "current_pass": WBMGEAPI.DEFAULT_PASSWORD})
        assert resp.status_code == 200 and resp.json().get("success") is True, resp.text

        assert _session_status(api, other) == 401, "the other session must end with the old password"
        assert api.get_session().status_code == 200, "the session that changed the password stays"
    finally:
        _restore_suite_credentials(api, snapshot)


def test_resending_the_stored_credentials_keeps_every_session(api):
    other = _login(api)

    resp = api.update_settings({"login": WBMGEAPI.DEFAULT_LOGIN, "pass": WBMGEAPI.DEFAULT_PASSWORD})
    assert resp.status_code == 200 and resp.json().get("success") is True, resp.text

    assert _session_status(api, other) == 200, "nothing changed, so nobody may be logged out"


def test_factory_reset_ends_every_session_including_the_callers(api):
    snapshot = api.get_settings().json()
    caller = _login(api)
    other = _login(api)
    try:
        resp = caller.post(f"{api.base_url}/cmd", json={"cmd": "set_default_settings"}, timeout=30)
        assert resp.status_code == 200, resp.text

        resp = requests.get(f"{api.base_url}/session", timeout=10)
        assert resp.status_code == 200 and resp.json() == {"password_set": False}, resp.text
        assert api.establish_password(), "cannot give the device the suite's password back"

        assert _session_status(api, caller) == 401, "the reset ends the session that asked for it"
        assert _session_status(api, other) == 401
    finally:
        assert api.establish_password()
        resp = api.update_settings(snapshot)
        assert resp.status_code == 200 and resp.json().get("success") is True, resp.text


def test_password_change_closes_the_sniffer_websocket(api):
    snapshot = api.get_settings().json()
    other = _login(api)
    ws = _open_sniffer_ws(api, other)
    try:
        assert not _closed_by_server(ws, 2), "the WebSocket must be open before the change"

        resp = api.update_settings({"pass": NEW_PASSWORD, "current_pass": WBMGEAPI.DEFAULT_PASSWORD})
        assert resp.status_code == 200 and resp.json().get("success") is True, resp.text

        assert _closed_by_server(ws, 15), "the WebSocket of a dropped session must be closed"
    finally:
        try:
            ws.close()
        except Exception:
            pass
        _restore_suite_credentials(api, snapshot)


def test_logout_closes_the_sniffer_websocket_of_that_session_only(api):
    mine = _login(api)
    other = _login(api)
    ws = _open_sniffer_ws(api, mine)
    try:
        assert not _closed_by_server(ws, 2), "the WebSocket must be open before the logout"

        resp = other.post(f"{api.base_url}/logout", timeout=10)
        assert resp.status_code == 200, resp.text
        assert not _closed_by_server(ws, 3), "another session's logout must leave it open"

        resp = mine.post(f"{api.base_url}/logout", timeout=10)
        assert resp.status_code == 200, resp.text
        assert _closed_by_server(ws, 15), "the WebSocket of a logged-out session must be closed"
    finally:
        try:
            ws.close()
        except Exception:
            pass
