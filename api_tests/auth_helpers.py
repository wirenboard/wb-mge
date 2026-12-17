"""Helpers of the tests of the web interface login: logins from a client of their own, waiting out
the lock after failed ones, and giving the device the suite's password back."""

import time

import requests

from api_client import WBMGEAPI

LOCKED_ERROR = "Too many failed login attempts"


def post_auth(api, password, login=WBMGEAPI.DEFAULT_LOGIN):
    """POST /auth from a client of its own, so the shared api session keeps its cookie."""
    resp = requests.post(f"{api.base_url}/auth", json={"login": login, "pass": password}, timeout=10)
    assert resp.status_code == 200, f"POST /auth must answer 200, got {resp.status_code}: {resp.text}"
    return resp.json()


def wait_out_and_log_in(api, password, longest_lock_s):
    """Leave the client unlocked for the tests that follow: a successful login clears its record of
    failures. A refusal on the way must be the lock, not the password."""
    deadline = time.monotonic() + longest_lock_s + 3
    while True:
        data = post_auth(api, password)
        if data.get("auth") is True:
            return
        assert data.get("error") == LOCKED_ERROR, f"cannot log in with the password set last: {data}"
        assert time.monotonic() < deadline, f"the client is still locked: {data}"
        time.sleep(data.get("retry_after", 1))


def restore_suite_credentials(api, snapshot):
    """A factory reset leads back whatever password the test left; execute_command() then gives the
    device the suite's one again, and every other setting is put back from the snapshot."""
    resp = api.execute_command("set_default_settings")
    assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
    resp = api.update_settings(snapshot)
    assert resp.status_code == 200 and resp.json().get("success") is True, \
        f"cannot put the settings back: {resp.status_code} {resp.text}"
