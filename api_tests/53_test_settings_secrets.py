"""Passwords in GET /settings and the confirmation of a credentials change.

GET /settings leaves out the web interface password and both Wi-Fi passwords, so a session or a
cached answer cannot hand them out. For the Wi-Fi ones it reports in wifi.sta_pass_set and
wifi.ap_pass_set whether one is set, and a POST /settings without the field leaves it as it is.
For the access point password it also reports where it comes from, in wifi.ap_pass_source: "efuse"
for the factory one from eFuse, "mac" for the one derived from the MAC on devices without it, "user"
for any other. The production test checks with it that a device uses the password from eFuse.

Changing the login or the password needs the current password in current_pass, unless the factory
password is still set. A wrong one counts as a failed login of the client, so the same wait as at
POST /auth slows down guessing through this request.

JSON answers carry Cache-Control: no-store, so browsers and proxies do not keep them.

A settings file saved by an older firmware holds every password in plain text. The web interface
loads it as it is but for the access point password, which is the other device's own, and adds the
current password; the device takes such a request whole.
"""

import json
import pathlib
import time

import pytest
import requests

from api_client import WBMGEAPI

NEW_PASSWORD = "operator12"
OTHER_PASSWORD = "operator34"
WRONG_PASSWORD = "not-the-password"
STA_PASSWORD = "station-pass-1"
AP_PASSWORD = "access-point-1"
FREE_ATTEMPTS = 5
WRONG_CURRENT_ERROR = "Current password is wrong"
LOCKED_ERROR = "Too many failed login attempts"
# Longest lock the tests below can run into; waited out before giving the client back.
LONGEST_LOCK_S = 4
# What "Download settings" of firmware 1.3.3 saved after the web password, the hostname and a Wi-Fi
# network had been set; the access point password in it is that device's own, derived from its MAC.
SETTINGS_FILE_1_3_3 = pathlib.Path(__file__).with_name("settings_file_1.3.3.json")


def _post_auth(api, password):
    """POST /auth from a client of its own, so the shared api session keeps its cookie."""
    resp = requests.post(f"{api.base_url}/auth",
                         json={"login": WBMGEAPI.DEFAULT_LOGIN, "pass": password}, timeout=10)
    assert resp.status_code == 200, f"POST /auth must answer 200, got {resp.status_code}: {resp.text}"
    return resp.json()


def _change_settings(api, data):
    resp = api.update_settings(data)
    assert resp.status_code == 200, f"POST /settings must answer 200, got {resp.status_code}: {resp.text}"
    return resp.json()


def _wait_out_and_log_in(api, password):
    """Leave the client unlocked: a successful login clears its record of failures."""
    deadline = time.monotonic() + LONGEST_LOCK_S + 3
    while True:
        data = _post_auth(api, password)
        if data.get("auth") is True:
            return
        assert data.get("error") == LOCKED_ERROR, f"cannot log in with the password set last: {data}"
        assert time.monotonic() < deadline, f"the client is still locked: {data}"
        time.sleep(data.get("retry_after", 1))


def _restore_factory_credentials(api, snapshot):
    """The factory password is too short to be set again, so the way back to it is the factory reset
    of the settings; every other setting is then put back from the snapshot."""
    resp = api.execute_command("set_default_settings")
    assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
    resp = api.update_settings(snapshot)
    assert resp.status_code == 200 and resp.json().get("success") is True, \
        f"cannot put the settings back: {resp.status_code} {resp.text}"


def test_get_settings_leaves_out_the_passwords(api):
    resp = api.get_settings()
    assert resp.status_code == 200
    settings = resp.json()
    assert "pass" not in settings
    assert "current_pass" not in settings

    if "wifi" in settings:
        wifi = settings["wifi"]
        assert "sta_pass" not in wifi
        assert isinstance(wifi.get("sta_pass_set"), bool), wifi
        assert "ap_pass" not in wifi
        assert isinstance(wifi.get("ap_pass_set"), bool), wifi
        assert wifi.get("ap_pass_source") in ("efuse", "mac", "user"), wifi


def test_json_answers_are_not_cached(api):
    for resp in (api.get_settings(), api.get_session(), api.get_info()):
        assert resp.status_code == 200, f"{resp.url}: {resp.status_code}"
        assert resp.headers.get("Cache-Control") == "no-store", \
            f"{resp.url} answers with Cache-Control {resp.headers.get('Cache-Control')!r}"


def test_station_password_is_reported_only_as_set(api):
    snapshot = api.get_settings().json()
    if "wifi" not in snapshot:
        pytest.skip("wifi group absent (wifi_perm_disable is set)")
    was_set = snapshot["wifi"]["sta_pass_set"]

    try:
        assert _change_settings(api, {"wifi": {"sta_pass": STA_PASSWORD}}).get("success") is True
        wifi = api.get_settings().json()["wifi"]
        assert "sta_pass" not in wifi
        assert wifi["sta_pass_set"] is True

        # The web interface sends the Wi-Fi form without the password the user did not retype.
        data = _change_settings(api, {"wifi": {"sta_ssid": wifi["sta_ssid"], "sta_auth": wifi["sta_auth"]}})
        assert data.get("success") is True, data
        assert api.get_settings().json()["wifi"]["sta_pass_set"] is True, "a missing field must change nothing"

        assert _change_settings(api, {"wifi": {"sta_pass": ""}}).get("success") is True
        assert api.get_settings().json()["wifi"]["sta_pass_set"] is False
    finally:
        restore = dict(snapshot)
        if not was_set:
            restore["wifi"] = dict(snapshot["wifi"], sta_pass="")
        api.update_settings(restore)


def test_access_point_password_is_reported_by_its_source(api):
    snapshot = api.get_settings().json()
    if "wifi" not in snapshot:
        pytest.skip("wifi group absent (wifi_perm_disable is set)")

    try:
        resp = api.execute_command("set_default_settings")
        assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
        factory = api.get_settings().json()["wifi"]
        # QEMU has nothing in eFuse, so its factory password is the one derived from the MAC.
        assert factory["ap_pass_source"] in ("efuse", "mac"), factory
        assert factory["ap_pass_set"] is True

        assert _change_settings(api, {"wifi": {"ap_pass": AP_PASSWORD}}).get("success") is True
        wifi = api.get_settings().json()["wifi"]
        assert "ap_pass" not in wifi
        assert wifi["ap_pass_set"] is True
        assert wifi["ap_pass_source"] == "user"

        # The web interface sends the access point form without the password the user did not retype.
        data = _change_settings(api, {"wifi": {"ap_ssid": wifi["ap_ssid"], "ap_auth": wifi["ap_auth"]}})
        assert data.get("success") is True, data
        assert api.get_settings().json()["wifi"]["ap_pass_source"] == "user", "a missing field must change nothing"

        assert _change_settings(api, {"wifi": {"ap_auth": "open", "ap_pass": ""}}).get("success") is True
        wifi = api.get_settings().json()["wifi"]
        assert wifi["ap_pass_set"] is False
        assert wifi["ap_pass_source"] == "user", "an open access point has no factory password"

        resp = api.execute_command("set_default_settings")
        assert resp.status_code == 200
        assert api.get_settings().json()["wifi"]["ap_pass_source"] == factory["ap_pass_source"], \
            "a factory reset brings the factory password back"
    finally:
        _restore_factory_credentials(api, snapshot)


def test_credentials_change_needs_the_current_password(api):
    snapshot = api.get_settings().json()
    password = WBMGEAPI.DEFAULT_PASSWORD
    try:
        data = _change_settings(api, {"pass": NEW_PASSWORD})
        assert data.get("success") is True, f"the factory password needs no confirmation: {data}"
        password = NEW_PASSWORD

        data = _change_settings(api, {"pass": OTHER_PASSWORD})
        assert data == {"success": False, "error": WRONG_CURRENT_ERROR}, data

        data = _change_settings(api, {"login": "operator", "current_pass": WRONG_PASSWORD})
        assert data == {"success": False, "error": WRONG_CURRENT_ERROR}, data
        assert api.get_settings().json().get("login") == WBMGEAPI.DEFAULT_LOGIN, "nothing may be written"
        assert _post_auth(api, NEW_PASSWORD).get("auth") is True, "the password must stay as it was"

        # Neither other settings nor the stored login resent with them need the password.
        data = _change_settings(api, {"login": WBMGEAPI.DEFAULT_LOGIN, "web_port": snapshot["web_port"]})
        assert data.get("success") is True, data

        data = _change_settings(api, {"pass": OTHER_PASSWORD, "current_pass": NEW_PASSWORD})
        assert data.get("success") is True, data
        password = OTHER_PASSWORD
        assert _post_auth(api, OTHER_PASSWORD).get("auth") is True
    finally:
        _wait_out_and_log_in(api, password)
        _restore_factory_credentials(api, snapshot)


def test_wrong_current_password_counts_as_a_failed_login(api):
    snapshot = api.get_settings().json()
    password = WBMGEAPI.DEFAULT_PASSWORD
    try:
        assert _change_settings(api, {"pass": NEW_PASSWORD}).get("success") is True
        password = NEW_PASSWORD

        # Every POST /settings may wait up to 1 s behind the previous one, too long for the 1 s and
        # 2 s locks of the first failures. They are run up through POST /auth, waiting each lock out,
        # so the wrong current password is the seventh failure: if it counts, the client waits 4 s.
        for _ in range(FREE_ATTEMPTS):
            assert _post_auth(api, WRONG_PASSWORD).get("auth") is False
        time.sleep(1.1)
        assert _post_auth(api, WRONG_PASSWORD).get("auth") is False
        time.sleep(2.1)

        data = _change_settings(api, {"pass": OTHER_PASSWORD, "current_pass": WRONG_PASSWORD})
        assert data == {"success": False, "error": WRONG_CURRENT_ERROR}, data

        data = _change_settings(api, {"pass": OTHER_PASSWORD, "current_pass": NEW_PASSWORD})
        assert data.get("success") is False, "a waiting client is refused even with the right password"
        assert data.get("error") == LOCKED_ERROR, data
        assert 1 <= data.get("retry_after", 0) <= LONGEST_LOCK_S, data

        data = _post_auth(api, NEW_PASSWORD)
        assert data.get("auth") is False and data.get("error") == LOCKED_ERROR, \
            f"the failure in POST /settings must make the login wait too: {data}"

        time.sleep(data["retry_after"] + 0.2)
        data = _change_settings(api, {"pass": OTHER_PASSWORD, "current_pass": NEW_PASSWORD})
        assert data.get("success") is True, f"the right password gets through once the wait is over: {data}"
        password = OTHER_PASSWORD
    finally:
        _wait_out_and_log_in(api, password)
        _restore_factory_credentials(api, snapshot)


def test_settings_file_of_an_older_firmware_loads(api):
    snapshot = api.get_settings().json()
    password = WBMGEAPI.DEFAULT_PASSWORD
    try:
        assert _change_settings(api, {"pass": NEW_PASSWORD}).get("success") is True
        password = NEW_PASSWORD

        # What the web interface sends for this file: everything but the access point password,
        # with the current password typed by the user.
        body = json.loads(SETTINGS_FILE_1_3_3.read_text())
        del body["wifi"]["ap_pass"]
        body["current_pass"] = NEW_PASSWORD
        # QEMU has no radio to join the file's network with; the mode is not what is checked here.
        body["wifi"]["mode"] = snapshot["wifi"]["mode"]

        data = _change_settings(api, body)
        assert data.get("success") is True, data
        password = body["pass"]
        assert _post_auth(api, body["pass"]).get("auth") is True, "the file's web password must be set"

        loaded = api.get_settings().json()
        assert loaded["hostname"] == body["hostname"]
        assert loaded["wifi"]["sta_ssid"] == body["wifi"]["sta_ssid"]
        assert loaded["wifi"]["sta_pass_set"] is True, "the file's network key must be set"
        assert loaded["wifi"]["ap_pass_source"] == snapshot["wifi"]["ap_pass_source"], \
            "the access point password must stay this device's own"
        assert loaded["rs485_1"]["port_mode"] == body["rs485_1"]["port_mode"]
    finally:
        _wait_out_and_log_in(api, password)
        resp = api.execute_command("set_default_settings")
        assert resp.status_code == 200, f"set_default_settings failed: {resp.status_code} {resp.text}"
        assert api.auth().json().get("auth") is True, "the reset ends the session, log in again"
        resp = api.update_settings(snapshot)
        assert resp.status_code == 200 and resp.json().get("success") is True, resp.text
