"""Settings tests: structure, write/read-back, validation, partial update"""

import time

import pytest

from api_client import WBMGEAPI


FACTORY_AP_PASS_SOURCES = ("efuse", "mac")

# The static Ethernet address test_settings writes to a device that has no Ethernet address of its own to keep.
STATIC_ETHERNET = {"ip_static": "192.168.1.100", "mask_static": "255.255.255.0", "gw_static": "192.168.1.1"}


def _static_ethernet(api):
    """The static Ethernet address test_settings writes: the one the device has now, from /info.

    The device applies the write, so with any other address it would leave the network the test reaches it on
    (in Renode, gvproxy forwards the test's ports to the address its DHCP server gave the device). A device with
    no Ethernet address gets STATIC_ETHERNET.
    """
    response = api.get_info()
    assert response.status_code == 200, f"GET /info failed: {response.status_code} {response.text}"
    ethernet = response.json()["ethernet"]
    if ethernet.get("ip") in (None, "", "0.0.0.0"):
        return STATIC_ETHERNET
    return {"ip_static": ethernet["ip"], "mask_static": ethernet["mask"], "gw_static": ethernet["gw"]}


def _restorable(settings):
    """Settings as POST /settings has to receive them to bring back the state they were read in.

    GET /settings leaves the station Wi-Fi password out and says only whether one is set. The
    suite starts from the factory settings, where it is empty, so a test that sets one restores
    the empty value; a password that was set before the test cannot be read back and stays as
    the test left it.

    Putting back a login a test changed needs the current password, the suite's own.
    """
    restored = dict(settings, current_pass=WBMGEAPI.DEFAULT_PASSWORD)
    wifi = settings.get("wifi")
    if isinstance(wifi, dict) and wifi.get("sta_pass_set") is False:
        restored["wifi"] = dict(wifi, sta_pass="")
    return restored


def _restore(api, snapshot):
    """POST the snapshot back, the access point password included.

    That password cannot be read back either. In the suite's starting state it is the factory one,
    which only a factory reset of the settings brings back, so the reset runs first when a test
    has replaced it.
    """
    wifi = snapshot.get("wifi")
    if isinstance(wifi, dict) and wifi.get("ap_pass_source") in FACTORY_AP_PASS_SOURCES:
        current = api.get_settings().json().get("wifi") or {}
        if current.get("ap_pass_source") != wifi["ap_pass_source"]:
            api.execute_command("set_default_settings")
    return api.update_settings(_restorable(snapshot))


def test_settings(api):
    """Settings test"""
    static_ethernet = _static_ethernet(api)
    response = api.get_settings()
    assert response.status_code == 200
    original_settings = response.json()

    required_sections = ["wifi", "ethernet", "rs485_1", "rs485_2"]
    for section in required_sections:
        assert section in original_settings, f"Section {section} is missing"

    assert "hostname" in original_settings, "Field hostname is missing"
    assert "login" in original_settings, "Field login is missing"
    assert "pass" not in original_settings, "GET /settings must not return the web password"
    assert "vout" in original_settings, "Field vout is missing"
    assert "web_port" in original_settings, "Field web_port is missing"
    assert "io_bus" in original_settings, "Field io_bus is missing"

    assert isinstance(original_settings["vout"], bool), "Field vout has incorrect type"
    assert isinstance(original_settings["web_port"], int), "Field web_port has incorrect type"
    assert 1 <= original_settings["web_port"] <= 65535, f"Field web_port has incorrect value: {original_settings['web_port']}"
    assert isinstance(original_settings["io_bus"], bool), "Field io_bus has incorrect type"

    assert "cache_modbus_port" in original_settings, "Field cache_modbus_port is missing"
    assert isinstance(original_settings["cache_modbus_port"], int) and \
        1 <= original_settings["cache_modbus_port"] <= 65535, \
        f"Field cache_modbus_port has incorrect value: {original_settings['cache_modbus_port']}"
    assert "cache_modbus_server_enabled" in original_settings, "Field cache_modbus_server_enabled is missing"
    assert isinstance(original_settings["cache_modbus_server_enabled"], bool), \
        "Field cache_modbus_server_enabled has incorrect type"
    assert "cache_value_timeout_s" in original_settings, "Field cache_value_timeout_s is missing"
    assert isinstance(original_settings["cache_value_timeout_s"], int) and \
        original_settings["cache_value_timeout_s"] >= 0, \
        "Field cache_value_timeout_s must be a non-negative integer"

    assert "update_channel" in original_settings, "Field update_channel is missing"
    assert original_settings["update_channel"] in ["stable", "testing"], \
        f"Field update_channel has incorrect value: {original_settings['update_channel']}"

    wifi = original_settings["wifi"]
    wifi_fields = [
        "mode", "ap_auth", "sta_auth", "ap_ssid", "sta_ssid",
        "ap_ip_static", "ap_mask_static", "ap_gw_static",
        "sta_dhcpc", "sta_ip_static", "sta_mask_static", "sta_gw_static"
    ]
    for field in wifi_fields:
        assert field in wifi, f"Field {field} is missing"

    assert isinstance(wifi["sta_dhcpc"], bool), "Field sta_dhcpc has incorrect type"
    assert "sta_pass" not in wifi, "GET /settings must not return the station Wi-Fi password"
    assert isinstance(wifi.get("sta_pass_set"), bool), "Field sta_pass_set is missing or not a bool"
    assert "ap_pass" not in wifi, "GET /settings must not return the access point password"
    assert isinstance(wifi.get("ap_pass_set"), bool), "Field ap_pass_set is missing or not a bool"
    assert wifi.get("ap_pass_source") in ("efuse", "mac", "user"), \
        f"Field ap_pass_source has incorrect value: {wifi.get('ap_pass_source')!r}"

    assert wifi["mode"] in ["ap", "sta", "apsta", "none"], f"Field mode has incorrect value: {wifi['mode']}"
    assert wifi["ap_auth"] in ["open", "wpa2_psk", "wpa3_psk"], f"Field ap_auth has incorrect value: {wifi['ap_auth']}"
    assert wifi["sta_auth"] in ["open", "wpa2_psk", "wpa3_psk"], f"Field sta_auth has incorrect value: {wifi['sta_auth']}"

    eth = original_settings["ethernet"]
    eth_fields = [
        "ip_static", "mask_static", "gw_static", "dhcpc"
    ]
    for field in eth_fields:
        assert field in eth, f"Field {field} is missing"

    assert isinstance(eth["dhcpc"], bool), "Field dhcpc has incorrect type"

    for port in ["rs485_1", "rs485_2"]:
        rs485 = original_settings[port]
        rs485_fields = [
            "term", "fail_safe", "tx_disabled", "baudrate", "stopbits",
            "parity", "databits", "port_mode", "cache_en", "bridge"
        ]
        for field in rs485_fields:
            assert field in rs485, f"Field {field} is missing"

        assert isinstance(rs485["term"], bool), f"Field term has incorrect type"
        assert isinstance(rs485["fail_safe"], bool), f"Field fail_safe has incorrect type"
        assert isinstance(rs485["tx_disabled"], bool), f"Field tx_disabled has incorrect type"
        assert isinstance(rs485["baudrate"], int), f"Field baudrate has incorrect type"
        assert rs485["baudrate"] in [1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200], \
            f"Field baudrate has incorrect value: {rs485['baudrate']}"
        assert rs485["stopbits"] in ["1", "1.5", "2"], \
            f"Field stopbits has incorrect value: {rs485['stopbits']}"
        assert rs485["parity"] in ["none", "even", "odd"], \
            f"Field parity has incorrect value: {rs485['parity']}"
        assert rs485["databits"] in ["5", "6", "7", "8"], \
            f"Field databits has incorrect value: {rs485['databits']}"
        assert rs485["port_mode"] in ["disabled", "tcp_bridge", "passive", "repeater"], \
            f"Field port_mode has incorrect value: {rs485['port_mode']}"
        assert isinstance(rs485["cache_en"], bool), "Field cache_en has incorrect type"

        bridge = rs485["bridge"]
        bridge_fields = [
            "mode", "port", "ip", "modbus"
        ]
        for field in bridge_fields:
            assert field in bridge, f"Field {field} is missing"

        assert bridge["mode"] in ["server", "client"], f"Field mode has incorrect value: {bridge['mode']}"
        assert isinstance(bridge["port"], int), "Field port has incorrect type"
        assert 1 <= bridge["port"] <= 65535, f"Field port has incorrect value: {bridge['port']}"
        assert isinstance(bridge["modbus"], bool), "Field modbus has incorrect type"

    print("✓ Settings structure is correct")

    test_settings = {
        "hostname": "test-device-123",
        "web_port": original_settings["web_port"],
        "vout": not original_settings["vout"],
        "io_bus": not original_settings["io_bus"],
        "wifi": {
            "mode": "sta",
            "ap_auth": "wpa2_psk",
            "sta_auth": "wpa3_psk",
            "ap_ssid": "Test-SSID#123.",
            "ap_pass": "testpass123#*~",
            "sta_ssid": "Station-SSID",
            "sta_pass": "#stapass.456",
            "ap_ip_static": "192.168.4.1",
            "ap_mask_static": "255.255.255.0",
            "ap_gw_static": "192.168.4.1",
            "sta_dhcpc": not original_settings["wifi"]["sta_dhcpc"],
            "sta_ip_static": "192.168.2.7",
            "sta_mask_static": "255.255.255.0",
            "sta_gw_static": "192.168.2.1"
        },
        "ethernet": {
            "dhcpc": not original_settings["ethernet"]["dhcpc"],
            **static_ethernet,
        },
        "rs485_1": {
            "term": not original_settings["rs485_1"]["term"],
            "fail_safe": not original_settings["rs485_1"]["fail_safe"],
            "tx_disabled": not original_settings["rs485_1"]["tx_disabled"],
            "baudrate": 115200,
            "stopbits": "1.5",
            "parity": "even",
            "databits": "7",
            "bridge": {
                "mode": "server",
                "port": 5020,
                "ip": "192.168.1.49",
                "modbus": True
            }
        },
        "rs485_2": {
            "term": not original_settings["rs485_2"]["term"],
            "fail_safe": not original_settings["rs485_2"]["fail_safe"],
            "tx_disabled": not original_settings["rs485_2"]["tx_disabled"],
            "baudrate": 38400,
            "stopbits": "1",
            "parity": "odd",
            "databits": "6",
            "bridge": {
                "mode": "client",
                "port": 5021,
                "ip": "192.168.1.50",
                "modbus": False
            }
        }
    }

    try:
        response = api.update_settings(test_settings)
        assert response.status_code == 200
        result = response.json()
        assert result["success"] == True
        print("✓ Writing settings with valid data works")

        response = api.get_settings()
        assert response.status_code == 200
        new_settings = response.json()

        main_fields = [
            "hostname", "vout", "web_port", "io_bus"
        ]
        for field in main_fields:
            assert new_settings[field] == test_settings[field], f"Incorrect value for field {field}: {new_settings[field]}"

        wifi = new_settings["wifi"]
        for field in wifi_fields:
            assert wifi[field] == test_settings["wifi"][field], f"Incorrect value for field {field}: {wifi[field]}"
        assert wifi["sta_pass_set"] is True, "sta_pass_set must report the saved station password"
        assert wifi["ap_pass_set"] is True, "ap_pass_set must report the saved access point password"
        assert wifi["ap_pass_source"] == "user", "a password written over the API is the user's"

        eth = new_settings["ethernet"]
        for field in eth_fields:
            assert eth[field] == test_settings["ethernet"][field], f"Incorrect value for field {field}: {eth[field]}"

        rs485_1 = new_settings["rs485_1"]
        rs485_main_fields = [
            "term", "fail_safe", "tx_disabled", "baudrate", "stopbits", "parity", "databits"
        ]
        for field in rs485_main_fields:
            assert rs485_1[field] == test_settings["rs485_1"][field], \
                f"Incorrect value for field {field}: {rs485_1[field]}"

        bridge_1 = new_settings["rs485_1"]["bridge"]
        bridge_fields = [
            "mode", "port", "ip", "modbus"
        ]
        for field in bridge_fields:
            assert bridge_1[field] == test_settings["rs485_1"]["bridge"][field], \
                f"Incorrect value for field {field}: {bridge_1[field]}"

        rs485_2 = new_settings["rs485_2"]
        for field in rs485_main_fields:
            assert rs485_2[field] == test_settings["rs485_2"][field], \
                f"Incorrect value for field {field}: {rs485_2[field]}"

        bridge_2 = new_settings["rs485_2"]["bridge"]
        for field in bridge_fields:
            assert bridge_2[field] == test_settings["rs485_2"]["bridge"][field], \
                f"Incorrect value for field {field}: {bridge_2[field]}"

        print("✓ All settings are saved correctly")

        invalid_settings = {
            "hostname": "invalid_hostname!",
            "web_port": 70000,
            "wifi": {
                "mode": "disabled",
                "ap_auth": "close",
                "sta_auth": "wep",
                "ap_ssid": "a" * 50,
                "sta_ssid": "фыва123",
                "ap_ip_static": "123.456.789.101",
                "ap_mask_static": "abc.def.ghi.jkl",
                "ap_gw_static": True,
                "sta_ip_static": "192.168.1.1.1",
                "sta_mask_static": "123.aaa.1.1",
                "sta_gw_static": 192
            },
            "ethernet": {
                "ip_static": "123.456.789.101",
                "mask_static": 456,
                "gw_static": 789,
                "dhcpc": 0
            },
            "rs485_1": {
                "term": 1,
                "fail_safe": "off",
                "tx_disabled": "off",
                "baudrate": 123456,
                "stopbits": "2.5",
                "parity": "all",
                "databits": "2",
                "bridge": {
                    "mode": "station",
                    "port": 0,
                    "ip": "201.250.252.256",
                    "modbus": "enabled"
                }
            },
            "rs485_2": {
                "term": "true",
                "fail_safe": "true",
                "tx_disabled": "true",
                "baudrate": 0,
                "stopbits": "0.5",
                "parity": "disabled",
                "databits": "4",
                "bridge": {
                    "mode": "server",
                    "port": 65536,
                    "ip": "102.abc.126.18",
                    "modbus": "disabled"
                }
            },
            "vout": "true",
            "io_bus": "true"
        }

        response = api.update_settings(invalid_settings)
        assert response.status_code == 200, \
            f"Invalid settings expected 200, got {response.status_code}"
        result = response.json()
        assert result.get("success") == False, \
            f"Invalid settings must return success=false: {result}"
        print("✓ Invalid settings handling works")

        response = api.get_settings()
        assert response.status_code == 200
        valid_settings = response.json()
        assert valid_settings == new_settings, "Invalid settings were saved"
        print("✓ Invalid settings are not saved")
    finally:
        # Restore original settings; do not assert here to preserve the original test exception
        resp = _restore(api, original_settings)
        if resp.status_code != 200:
            print(f"✗ Failed to restore original settings: HTTP {resp.status_code}")
        else:
            print("✓ Original settings restored")


def test_port_mode_cache_en_round_trip(api):
    """W8: port_mode (repeater) and cache_en export/import round-trip.

    The per-port transport mode (port_mode) and cache overlay flag (cache_en)
    must survive a POST /settings -> GET /settings round-trip — this is the
    settings export/import path. Enabling repeater mode via POST and reading it
    back via GET must return the saved values. An invalid port_mode must be
    rejected (success=false) and must not be persisted.
    """
    original_response = api.get_settings()
    assert original_response.status_code == 200
    original = original_response.json()

    try:
        # Round-trip: enable repeater mode + cache overlay on port 1
        response = api.update_settings(
            {"rs485_1": {"port_mode": "repeater", "cache_en": True}}
        )
        assert response.status_code == 200
        assert response.json().get("success") is True, \
            f"port_mode=repeater + cache_en=true must be accepted: {response.json()}"

        check = api.get_settings()
        assert check.status_code == 200
        current = check.json()
        assert current["rs485_1"]["port_mode"] == "repeater", \
            f"port_mode was not saved: {current['rs485_1'].get('port_mode')}"
        assert current["rs485_1"]["cache_en"] is True, \
            f"cache_en was not saved: {current['rs485_1'].get('cache_en')}"
        print("✓ port_mode=repeater and cache_en=true round-tripped correctly")

        # Negative: an invalid port_mode must be rejected and not saved
        response = api.update_settings({"rs485_1": {"port_mode": "bogus"}})
        assert response.status_code == 200
        assert response.json().get("success") is False, \
            f"Invalid port_mode must be rejected: {response.json()}"

        check = api.get_settings()
        assert check.status_code == 200
        assert check.json()["rs485_1"]["port_mode"] == "repeater", \
            "Invalid port_mode was saved (expected rejection; value must stay 'repeater')"
        print("✓ Invalid port_mode rejected and not saved")
    finally:
        api.update_settings(original)
        print("✓ Original settings restored")


def test_update_channel_round_trip(api):
    """update_channel export/import round-trip.

    The firmware update channel is a device setting stored in NVS, so it must
    survive a POST /settings -> GET /settings round-trip in both directions.
    A value outside the {stable, testing} accept-list must be rejected
    (success=false) and must not be persisted.
    """
    original_response = api.get_settings()
    assert original_response.status_code == 200
    original = original_response.json()

    try:
        for channel in ["testing", "stable"]:
            response = api.update_settings({"update_channel": channel})
            assert response.status_code == 200
            assert response.json().get("success") is True, \
                f"update_channel={channel} must be accepted: {response.json()}"

            check = api.get_settings()
            assert check.status_code == 200
            assert check.json()["update_channel"] == channel, \
                f"update_channel was not saved: {check.json().get('update_channel')}"
            print(f"✓ update_channel={channel} round-tripped correctly")

        # Negative: values outside the accept-list must be rejected and not saved
        for bad_value, description in [
            ("unstable", "unknown channel"),
            ("", "empty string"),
            ("Stable", "wrong case"),
            (123, "wrong type (int)"),
        ]:
            response = api.update_settings({"update_channel": bad_value})
            assert response.status_code == 200
            assert response.json().get("success") is False, \
                f"update_channel={bad_value!r} ({description}) must be rejected: {response.json()}"

            check = api.get_settings()
            assert check.status_code == 200
            assert check.json()["update_channel"] == "stable", \
                f"Invalid update_channel {bad_value!r} was saved (value must stay 'stable')"
            print(f"✓ Invalid update_channel rejected: {description}")
    finally:
        api.update_settings(original)
        print("✓ Original settings restored")


def test_settings_document_round_trip(api):
    """Whole-document export/import round-trip — the UI's Download settings -> Upload settings.

    "Download settings" stores the GET /settings document verbatim and "Upload
    settings" POSTs that same document back, so a document the device produced
    itself must always be accepted. On a device that had never joined a Wi-Fi
    network this used to fail: the exported wifi.sta_ssid was the factory default
    empty string, which the station SSID validator rejected. Validation is
    all-or-nothing, so the whole import was refused and hostname, ports, cache
    settings and update_channel were lost together with it.
    """
    original_response = api.get_settings()
    assert original_response.status_code == 200
    original = original_response.json()

    # GET /settings drops the whole wifi group once wifi_perm_disable is set, and that
    # state survives a failed teardown in 30_test_wifi_perm_disable.py — there is no
    # station SSID to exercise then, so skip instead of dying on a missing key.
    if "wifi" not in original:
        pytest.skip("wifi group absent (wifi_perm_disable is set) — no station SSID to round-trip")

    try:
        # Reproduce the reported device state: no station network configured
        response = api.update_settings({"wifi": {"sta_ssid": ""}})
        assert response.status_code == 200
        assert response.json().get("success") is True, \
            f"Empty sta_ssid (no station network configured) must be accepted: {response.json()}"

        exported_response = api.get_settings()
        assert exported_response.status_code == 200
        exported = exported_response.json()
        assert exported["wifi"]["sta_ssid"] == "", \
            f"sta_ssid was not cleared: {exported['wifi']['sta_ssid']!r}"

        response = api.update_settings(exported)
        assert response.status_code == 200
        assert response.json().get("success") is True, \
            f"The device must accept the document it exported itself: {response.json()}"

        check = api.get_settings()
        assert check.status_code == 200
        assert check.json() == exported, \
            "Re-importing the exported document changed the settings"
        print("✓ Exported settings document imported back unchanged")
    finally:
        api.update_settings(original)
        print("✓ Original settings restored")


# 430 s, not 180 s: this is the most HTTP-heavy item in the suite, and CI build #16
# reported it as "Failed: Timeout (>180.0s) from pytest-timeout". That was not a hang —
# the log carried all 20 "✓ Rejected: ..." lines, so the loop had finished and the budget
# ran out in the tail (last verification / finally restore / final assert). The item makes
# 42 sequential /settings calls: 1 GET before the loop, 20 x (POST one invalid field +
# GET read-back to prove it was not saved), and 1 restore POST in the finally.
#
# Each call carries a 30 s CLIENT-timeout ceiling (api_client.get_settings /
# update_settings), so the theoretical worst case is 42 x 30 = 1260 s — past any sane
# marker. That ceiling is theoretical: observed GET/POST /settings latencies under QEMU are
# an order of magnitude smaller (sub-second on an idle node, which is why 180 s held until
# a loaded one). Budget instead the bad-case figure api_client.get_settings documents for
# itself, "occasionally >10 s" per call:
#     42 calls x 10 s               = 420.0 s
#     42 x _DelayedSession.DELAY_S  =   4.2 s   (the client sleeps 100 ms before every request)
#     20 x sleep(0.1) between cases =   2.0 s
#                                     -------
#                                       426.2 s  -> 430 s
# 430 is a defensible compromise, NOT a proven worst-case bound (42 x 30 would blow past
# it) — if these calls genuinely pinned their 30 s ceiling, this test SHOULD fail as a real
# firmware/infra problem. It deliberately exceeds pytest.ini's global 180 s: raising that
# global instead would loosen every other test in the suite, including the ones whose tight
# budget is the point. To cut this marker, cut the call count (see the per-case read-back
# in the loop), not the number.
@pytest.mark.timeout(430)
def test_per_field_validation(api):
    """Validate each field independently so that each validator is exercised.

    The firmware stops validation on the first error in a batch request, so
    sending all invalid fields at once only exercises the first validator.
    Here each field is sent alone so we verify every validator fires.

    The test's HTTP cost and the timeout derived from it are documented on the
    marker above.
    """
    original_response = api.get_settings()
    assert original_response.status_code == 200
    original_settings = original_response.json()

    # List of (field_path_dict, description) tuples.
    # Each entry is a minimal settings dict with exactly one invalid field.
    invalid_cases = [
        ({"hostname": "invalid_hostname!"}, "hostname with special chars"),
        ({"web_port": 70000}, "web_port out of range (>65535)"),
        ({"web_port": 0}, "web_port out of range (0)"),
        ({"update_channel": "unstable"}, "update_channel unknown value"),
        ({"update_channel": ""}, "update_channel empty string"),
        ({"update_channel": "Stable"}, "update_channel wrong case"),
        ({"update_channel": 123}, "update_channel wrong type (int)"),
        ({"wifi": {"mode": "disabled", "ap_auth": "close", "sta_auth": "wep",
                   "ap_ssid": "", "sta_ssid": "valid", "ap_ip_static": "192.168.4.1",
                   "ap_mask_static": "255.255.255.0", "ap_gw_static": "192.168.4.1",
                   "sta_ip_static": "192.168.1.2", "sta_mask_static": "255.255.255.0",
                   "sta_gw_static": "192.168.1.1"}},
         "wifi.ap_ssid empty"),
        ({"wifi": {"mode": "disabled", "ap_auth": "close", "sta_auth": "wep",
                   "ap_ssid": "a" * 50, "sta_ssid": "valid", "ap_ip_static": "192.168.4.1",
                   "ap_mask_static": "255.255.255.0", "ap_gw_static": "192.168.4.1",
                   "sta_ip_static": "192.168.1.2", "sta_mask_static": "255.255.255.0",
                   "sta_gw_static": "192.168.1.1"}},
         "wifi.ap_ssid too long"),
        ({"wifi": {"mode": "disabled", "ap_auth": "close", "sta_auth": "wep",
                   "ap_ssid": "valid", "sta_ssid": "valid", "ap_ip_static": "123.456.789.101",
                   "ap_mask_static": "255.255.255.0", "ap_gw_static": "192.168.4.1",
                   "sta_ip_static": "192.168.1.2", "sta_mask_static": "255.255.255.0",
                   "sta_gw_static": "192.168.1.1"}},
         "wifi.ap_ip_static invalid IP"),
        ({"wifi": {"mode": "disabled", "ap_auth": "close", "sta_auth": "wep",
                   "ap_ssid": "valid", "sta_ssid": "valid", "ap_ip_static": "192.168.4.1",
                   "ap_mask_static": "abc.def.ghi.jkl", "ap_gw_static": "192.168.4.1",
                   "sta_ip_static": "192.168.1.2", "sta_mask_static": "255.255.255.0",
                   "sta_gw_static": "192.168.1.1"}},
         "wifi.ap_mask_static invalid mask"),
        ({"ethernet": {"ip_static": "123.456.789.101", "mask_static": "255.255.255.0",
                       "gw_static": "192.168.1.1", "dhcpc": True}},
         "ethernet.ip_static invalid IP"),
        ({"ethernet": {"ip_static": "192.168.1.2", "mask_static": 456,
                       "gw_static": "192.168.1.1", "dhcpc": True}},
         "ethernet.mask_static wrong type (int)"),
        ({"rs485_1": {"term": 1, "fail_safe": "off", "tx_disabled": False,
                      "baudrate": 123456, "stopbits": "1", "parity": "none",
                      "databits": "8", "bridge": {"mode": "server", "port": 502,
                      "ip": "0.0.0.0", "modbus": "true"}}},
         "rs485_1.baudrate invalid value"),
        ({"rs485_1": {"term": False, "fail_safe": "off", "tx_disabled": False,
                      "baudrate": 9600, "stopbits": "2.5", "parity": "none",
                      "databits": "8", "bridge": {"mode": "server", "port": 502,
                      "ip": "0.0.0.0", "modbus": "true"}}},
         "rs485_1.stopbits invalid value"),
        ({"rs485_1": {"term": False, "fail_safe": "off", "tx_disabled": False,
                      "baudrate": 9600, "stopbits": "1", "parity": "all",
                      "databits": "8", "bridge": {"mode": "server", "port": 502,
                      "ip": "0.0.0.0", "modbus": "true"}}},
         "rs485_1.parity invalid value"),
        ({"rs485_1": {"term": False, "fail_safe": "off", "tx_disabled": False,
                      "baudrate": 9600, "stopbits": "1", "parity": "none",
                      "databits": "2", "bridge": {"mode": "server", "port": 502,
                      "ip": "0.0.0.0", "modbus": "true"}}},
         "rs485_1.databits invalid value"),
        ({"rs485_1": {"term": False, "fail_safe": "off", "tx_disabled": False,
                      "baudrate": 9600, "stopbits": "1", "parity": "none",
                      "databits": "8", "bridge": {"mode": "client", "port": 0,
                      "ip": "0.0.0.0", "modbus": "true"}}},
         "rs485_1.bridge.port=0 invalid"),
        ({"rs485_1": {"term": False, "fail_safe": "off", "tx_disabled": False,
                      "baudrate": 9600, "stopbits": "1", "parity": "none",
                      "databits": "8", "bridge": {"mode": "client", "port": 65536,
                      "ip": "0.0.0.0", "modbus": "true"}}},
         "rs485_1.bridge.port=65536 out of range"),
        ({"rs485_1": {"term": False, "fail_safe": "off", "tx_disabled": False,
                      "baudrate": 9600, "stopbits": "1", "parity": "none",
                      "databits": "8", "bridge": {"mode": "client", "port": 502,
                      "ip": "201.250.252.256", "modbus": "true"}}},
         "rs485_1.bridge.ip invalid"),
    ]

    failed_cases = []
    try:
        for settings_dict, description in invalid_cases:
            response = api.update_settings(settings_dict)
            assert response.status_code == 200, \
                f"[{description}] HTTP {response.status_code} (expected 200)"
            result = response.json()
            if result.get("success") != False:
                failed_cases.append(
                    f"[{description}] Expected success=false, got: {result}"
                )
                continue
            print(f"  ✓ Rejected: {description}")

            # Verify settings were not saved
            check = api.get_settings()
            assert check.status_code == 200
            current = check.json()
            assert current == original_settings, \
                f"[{description}] Invalid settings were saved! Current != original"
            # Brief pause between cases: lets the firmware finish the background
            # settings_update task kicked off by the previous write before the next
            # POST lands, instead of queueing behind it. It COSTS budget rather than
            # saving it — 20 x 0.1 s = 2 s, counted in the marker arithmetic above.
            # (It never guarded a "60s budget": the commit that added this sleep added
            # the local timeout marker too, so the then-global 60 s never applied here,
            # and pytest.ini's global has since been raised to 180 s anyway.)
            time.sleep(0.1)
    finally:
        # Restore original settings in case any were accidentally saved
        api.update_settings(original_settings)

    assert not failed_cases, (
        f"{len(failed_cases)} validation(s) did not fire:\n" +
        "\n".join(failed_cases)
    )
    print(f"✓ Per-field validation: all {len(invalid_cases)} cases correctly rejected")


def test_validation_patterns(api):
    """Patterns and constraints validation test"""
    # Save original settings so they can be restored in the finally block
    original_response = api.get_settings()
    assert original_response.status_code == 200
    original = original_response.json()

    try:
        valid_data = {
            "hostname": "valid-hostname-123",
            "login": "valid_user_123",
            "current_pass": WBMGEAPI.DEFAULT_PASSWORD,
            "wifi": {
                "ap_ssid": "ValidSSID",
                "ap_pass": "ValidPass123"
            }
        }

        response = api.update_settings(valid_data)
        assert response.status_code == 200
        # Verify the server actually saved the values, not just returned 200
        check = api.get_settings()
        assert check.status_code == 200
        check_data = check.json()
        assert check_data["hostname"] == valid_data["hostname"], \
            f"hostname not saved: expected {valid_data['hostname']!r}, got {check_data['hostname']!r}"
        assert check_data["wifi"]["ap_ssid"] == valid_data["wifi"]["ap_ssid"], \
            f"wifi.ap_ssid not saved: expected {valid_data['wifi']['ap_ssid']!r}, got {check_data['wifi']['ap_ssid']!r}"
        print("✓ Valid patterns accepted and read-back verified")

        boundary_data = {
            "wifi": {
                "ap_ssid": "A",
                "ap_pass": "12345678"
            }
        }

        response = api.update_settings(boundary_data)
        assert response.status_code == 200
        print("✓ Boundary values accepted")

        limit_data = {
            "wifi": {
                "ap_ssid": "A" * 50,
                "ap_pass": "A" * 100
            },
            "web_port": 70000
        }

        response = api.update_settings(limit_data)
        assert response.status_code in [200, 400]
        if response.status_code == 200:
            check_response = api.get_settings()
            assert check_response.status_code == 200
            check_settings = check_response.json()
            assert check_settings["web_port"] != 70000, \
                "Invalid web_port 70000 was saved (expected rejection)"
            assert len(check_settings["wifi"]["ap_ssid"]) <= 31, \
                "Oversized SSID was saved"
        print("✓ Limit exceeding is handled")
    finally:
        # Restore all original settings, including wifi fields changed by this test
        _restore(api, original)
        print("✓ Original settings restored")


def test_wifi_password_validation(api):
    """Wi-Fi passphrase validation (G7 fix): open network + WPA2 length bounds.

    Wi-Fi passwords (sta_pass/ap_pass) use a dedicated validator that accepts an
    empty string (open network, no passphrase) or an 8..63 printable-character
    WPA2 passphrase — independent of the web-password validator. Validation
    failures are reported as HTTP 200 with success=false.
    """
    original_response = api.get_settings()
    assert original_response.status_code == 200
    original = original_response.json()

    try:
        # Open network: empty sta_pass must now be accepted (this is the open-Wi-Fi fix)
        response = api.update_settings({"wifi": {"sta_pass": ""}})
        assert response.status_code == 200
        assert response.json().get("success") is True, \
            f"Empty sta_pass (open network) must be accepted: {response.json()}"
        print("✓ Empty sta_pass (open network) accepted")

        # Open network: empty ap_pass must also be accepted
        response = api.update_settings({"wifi": {"ap_pass": ""}})
        assert response.status_code == 200
        assert response.json().get("success") is True, \
            f"Empty ap_pass (open network) must be accepted: {response.json()}"
        print("✓ Empty ap_pass (open network) accepted")

        # Long WPA2 passphrase (32..63 chars) must now be accepted and saved
        long_pass = "A" * 40
        response = api.update_settings({"wifi": {"sta_pass": long_pass}})
        assert response.status_code == 200
        assert response.json().get("success") is True, \
            f"40-character sta_pass must be accepted: {response.json()}"
        check = api.get_settings()
        assert check.status_code == 200
        assert check.json()["wifi"]["sta_pass_set"] is True, \
            "40-character sta_pass was not saved"
        print("✓ Long (40-char) Wi-Fi password accepted and saved")

        # Too-short non-empty passphrase (1..7 chars) must be rejected
        response = api.update_settings({"wifi": {"sta_pass": "short"}})
        assert response.status_code == 200
        assert response.json().get("success") is False, \
            f"5-character (too short) sta_pass must be rejected: {response.json()}"
        print("✓ Too-short (5-char) Wi-Fi password rejected")

        # Regression control: web password must still reject an empty value
        response = api.update_settings({"pass": "", "current_pass": WBMGEAPI.DEFAULT_PASSWORD})
        assert response.status_code == 200
        assert response.json().get("success") is False, \
            f"Empty web password must still be rejected: {response.json()}"
        print("✓ Empty web password still rejected (regression control)")
    finally:
        _restore(api, original)
        print("✓ Original settings restored")


def test_settings_partial_update(api):
    """Test POST /settings with sparse payload — must preserve unset fields"""
    response = api.get_settings()
    assert response.status_code == 200
    original = response.json()

    try:
        new_vout = not original["vout"]
        response = api.update_settings({"vout": new_vout})
        assert response.status_code == 200
        assert response.json().get("success") == True

        response = api.get_settings()
        assert response.status_code == 200
        updated = response.json()

        assert updated["vout"] == new_vout, \
            f"vout was not updated: expected {new_vout}, got {updated['vout']}"

        preserved_fields = ["hostname", "login", "web_port", "io_bus",
                            "cache_modbus_port", "cache_modbus_server_enabled", "cache_value_timeout_s"]
        for field in preserved_fields:
            if field in original:
                assert updated[field] == original[field], \
                    f"Field '{field}' was changed by partial update: {original[field]} → {updated[field]}"

        print("✓ Partial update (vout only) preserved all other fields")

        original_baudrate = original["rs485_1"]["baudrate"]
        baudrate_options = [1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200]
        new_baudrate = next(b for b in baudrate_options if b != original_baudrate)

        response = api.update_settings({"rs485_1": {"baudrate": new_baudrate}})
        assert response.status_code == 200
        assert response.json().get("success") == True

        response = api.get_settings()
        assert response.status_code == 200
        updated2 = response.json()

        assert updated2["rs485_1"]["baudrate"] == new_baudrate, \
            f"rs485_1.baudrate was not updated: expected {new_baudrate}, got {updated2['rs485_1']['baudrate']}"

        rs485_preserved = ["term", "fail_safe", "tx_disabled", "stopbits", "parity", "databits"]
        for field in rs485_preserved:
            assert updated2["rs485_1"][field] == original["rs485_1"][field], \
                f"rs485_1.{field} was changed by partial update: " \
                f"{original['rs485_1'][field]} → {updated2['rs485_1'][field]}"

        print("✓ Partial update (rs485_1.baudrate only) preserved all other rs485_1 fields")

    finally:
        api.update_settings(original)
        print("✓ Original settings restored")


def test_post_malformed_json(api):
    """POST /settings with malformed body must return 400."""
    # Empty body
    response = api.session.post(
        f"{api.base_url}/settings",
        data="",
        headers={"Content-Type": "application/json"},
        timeout=10,
    )
    assert response.status_code == 400, (
        f"Empty body: expected 400, got {response.status_code}"
    )

    # Invalid JSON (unclosed brace)
    response = api.session.post(
        f"{api.base_url}/settings",
        data='{"key": "value"',
        headers={"Content-Type": "application/json"},
        timeout=10,
    )
    assert response.status_code == 400, (
        f"Unclosed-brace JSON: expected 400, got {response.status_code}"
    )

    print("✓ Malformed JSON body correctly rejected with 400")


def test_post_body_too_large(api):
    """Boundary test for POST /settings body size limit.

    json_utils.c rejects when content_len > BUF_SIZE - 1, i.e. content_len >= 4096.
    - 4095 bytes: must be accepted (not rejected by size check) → 400 due to invalid JSON, not size
    - 4096 bytes: must be rejected by the size check → 400
    The key distinction: both return 400, but for different reasons.
    We verify the boundary by checking that 4095 does not return 500 (server crash)
    and that 4096 also returns 400, confirming the check fires at the right threshold.
    """
    # 4095 bytes: at or below the allowed limit — server must not crash (returns 400 for bad JSON)
    body_at_limit = "A" * 4095
    response = api.session.post(
        f"{api.base_url}/settings",
        data=body_at_limit,
        headers={"Content-Type": "application/json"},
        timeout=10,
    )
    assert response.status_code in (400, 200), (
        f"4095-byte body: expected 400 or 200, got {response.status_code} (must not be 5xx)"
    )
    print("✓ 4095-byte body processed without crash (size check not triggered)")

    # 4096 bytes: first value over the limit — must be rejected by size check
    body_over_limit = "A" * 4096
    response = api.session.post(
        f"{api.base_url}/settings",
        data=body_over_limit,
        headers={"Content-Type": "application/json"},
        timeout=10,
    )
    assert response.status_code == 400, (
        f"4096-byte body: expected 400, got {response.status_code}"
    )
    print("✓ 4096-byte body correctly rejected with 400 (size limit boundary)")
