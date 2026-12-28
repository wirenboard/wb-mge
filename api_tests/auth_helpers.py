"""Helpers of the tests of the web interface login: logins from a client of their own, waiting out
the lock after failed ones, and giving the device the suite's password back.

The lock is counted in the device's time, which in an emulator runs slower than the host's, so it is
waited out on the device's clock: the seconds a refused login says are left, then GET /uptime."""

import requests

from api_client import WBMGEAPI

LOCKED_ERROR = "Too many failed login attempts"
WRONG_ERROR = "Invalid login or password"
# The fifth failed login locks the client for this many seconds of the device's time, each next failure for twice as
# long as the one before. A login during the lock is refused before its password is read and counts for nothing.
FIRST_LOCK_S = 1


def post_auth(api, password, login=WBMGEAPI.DEFAULT_LOGIN):
    """POST /auth from a client of its own, so the shared api session keeps its cookie."""
    resp = requests.post(f"{api.base_url}/auth", json={"login": login, "pass": password}, timeout=10)
    assert resp.status_code == 200, f"POST /auth must answer 200, got {resp.status_code}: {resp.text}"
    return resp.json()


def wait_out_and_log_in(api, password, longest_lock_s):
    """Leave the client unlocked for the tests that follow: a successful login clears its record of
    failures. A refusal on the way must be the lock, not the password, and no longer than the
    longest lock the test can run into; after waiting it out the login gets in."""
    data = post_auth(api, password)
    if data.get("auth") is True:
        return
    assert data.get("error") == LOCKED_ERROR, f"cannot log in with the password set last: {data}"
    assert data.get("retry_after", 0) <= longest_lock_s, f"the client is locked for longer than expected: {data}"
    api.wait_device_seconds(data["retry_after"])
    data = post_auth(api, password)
    assert data.get("auth") is True, f"the client is still locked: {data}"


def restore_suite_credentials(api, snapshot):
    """A factory reset leads back whatever password the test left; execute_command() then gives the
    device the suite's one again, and every other setting is put back from the snapshot."""
    resp = api.execute_command("set_default_settings")
    assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
    resp = api.update_settings(snapshot)
    assert resp.status_code == 200 and resp.json().get("success") is True, \
        f"cannot put the settings back: {resp.status_code} {resp.text}"
