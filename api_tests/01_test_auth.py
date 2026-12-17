"""Authentication, session management, and password change tests"""

import requests

from api_client import WBMGEAPI


def test_unauthorized_access(api):
    """Unauthorized access test"""
    unauth_session = requests.Session()

    # Every route the firmware registers but the public ones below: the web server checks the
    # session before any handler runs, so a route missing here is one nobody thought about.
    protected_endpoints = [
        ("/info", "GET"), ("/settings", "GET"), ("/settings", "POST"), ("/wifi_scan/start", "POST"),
        ("/wifi_scan/results", "GET"), ("/ap_clients", "GET"), ("/uptime", "GET"),
        ("/session", "GET"), ("/update", "POST"), ("/cmd", "POST"), ("/wb_test", "GET"),
        ("/wb_test", "POST"), ("/sniffer/status", "GET"), ("/sniffer/ws", "GET"),
        ("/ports/1/mode", "POST"), ("/ports/2/mode", "POST"), ("/ports/1/send", "POST"),
        ("/ports/2/send", "POST"), ("/ports/1/cache", "POST"), ("/ports/2/cache", "POST"),
    ]

    for endpoint, method in protected_endpoints:
        if method == "GET":
            response = unauth_session.get(f"{api.base_url}{endpoint}")
        elif method == "POST":
            response = unauth_session.post(f"{api.base_url}{endpoint}")

        print(f"Testing {method} {endpoint}:")
        print(f"  Status Code: {response.status_code}")
        print(f"  Headers: {dict(response.headers)}")
        print(f"  Content: {response.text[:200]}...")

        assert response.status_code == 401, f"Endpoint {method} {endpoint} should require authorization. Got status: {response.status_code}, content: {response.text[:100]}"

    print("✓ Protected endpoints require authorization")

    static_endpoints = ["/", "/index.css", "/index.js", "/favicon.webp"]

    for endpoint in static_endpoints:
        response = unauth_session.get(f"{api.base_url}{endpoint}")
        print(f"Testing GET {endpoint}:")
        print(f"  Status Code: {response.status_code}")
        assert response.status_code == 200

    print("✓ Static files accessible without authorization")

    hostname_response = unauth_session.get(f"{api.base_url}/hostname", timeout=10)
    assert hostname_response.status_code == 200, \
        f"GET /hostname should be accessible without auth, got {hostname_response.status_code}"
    print("✓ Hostname endpoint accessible without authorization")

    cache_protected = ["/cache/csv", "/cache/json", "/cache/status"]
    for endpoint in cache_protected:
        response = unauth_session.get(f"{api.base_url}{endpoint}", timeout=10)
        assert response.status_code == 401, \
            f"Cache endpoint {endpoint} should require auth, got {response.status_code}"
    print("✓ Cache endpoints require authorization")


def test_auth(api):
    """Authorization test"""
    response = api.auth("wrong", "wrong")
    assert response.status_code == 200
    data = response.json()
    assert data["auth"] == False
    assert "error" in data
    print("✓ Incorrect authorization rejected")

    response = api.auth()
    assert response.status_code == 200
    data = response.json()
    assert data["auth"] == True
    print("✓ Correct authorization accepted")


def test_cookie_security_attributes(api):
    """Cookie must have HttpOnly, SameSite=Strict and Path=/ attributes"""
    fresh_session = requests.Session()
    response = fresh_session.post(f"{api.base_url}/auth", json={
        "login": WBMGEAPI.DEFAULT_LOGIN, "pass": WBMGEAPI.DEFAULT_PASSWORD
    }, timeout=10)

    assert response.status_code == 200
    assert response.json()["auth"] == True

    set_cookie = response.headers.get("Set-Cookie", "")
    cookie_attrs = [attr.strip() for attr in set_cookie.split(";")]
    assert any(a.startswith("session_id=") for a in cookie_attrs), \
        "session_id missing from Set-Cookie"
    assert "HttpOnly" in cookie_attrs, "HttpOnly flag missing"
    assert "SameSite=Strict" in cookie_attrs, "SameSite=Strict missing"
    assert "Path=/" in cookie_attrs, "Path=/ missing"
    assert "Secure" not in cookie_attrs, \
        "Secure must not be set (HTTP-only device)"
    print("✓ Cookie has correct security attributes")

    failed_response = fresh_session.post(f"{api.base_url}/auth", json={
        "login": "wrong", "pass": "wrong"
    }, timeout=10)
    failed_set_cookie = failed_response.headers.get("Set-Cookie", "")
    assert "session_id=" not in failed_set_cookie, \
        "Set-Cookie must not be sent on failed login"
    print("✓ No cookie set on failed login")


def test_session_management(api):
    """Session management test"""
    response = api.get_session()
    assert response.status_code == 200
    # The web interface reads here, after a page load, whether a password is set.
    assert response.json() == {"password_set": True}, (
        f"GET /session must report the password set, got {response.content[:80]!r}"
    )
    print("✓ Session status check works and reports the password set")

    response = api.logout()
    assert response.status_code == 200
    data = response.json()
    assert data["logout"] == True
    print("✓ Logout works")

    response = api.get_session()
    assert response.status_code == 401
    print("✓ Session correctly terminates after logout")

    response = api.auth()
    assert response.status_code == 200
    assert response.json()["auth"] == True
    print("✓ Re-authorization works")


def test_password_change_flow(api):
    """Test POST /settings pass change + re-authentication security flow"""
    response = api.get_settings()
    assert response.status_code == 200
    settings = response.json()
    original_login = settings.get("login", WBMGEAPI.DEFAULT_LOGIN)
    # GET /settings never carries the password; the suite runs with its own.
    original_password = WBMGEAPI.DEFAULT_PASSWORD
    new_password = "NewTestPass123"

    try:
        response = api.update_settings({"pass": new_password, "current_pass": original_password})
        assert response.status_code == 200
        assert response.json().get("success") == True
        print(f"✓ Password change accepted (new pass: {new_password})")

        response = api.get_settings()
        assert response.status_code == 200
        assert "pass" not in response.json(), "GET /settings must not return the password"
        print("✓ New password not returned by GET /settings")

        response = api.logout()
        assert response.status_code == 200
        assert response.json().get("logout") == True, "Logout must return {logout: true}"
        print("✓ Logged out")

        response = api.auth(original_login, original_password)
        assert response.status_code == 200
        assert response.json()["auth"] == False, \
            "Old password was still accepted after password change — security regression!"
        print("✓ Old password correctly rejected after password change")

        response = api.auth(original_login, new_password)
        assert response.status_code == 200
        assert response.json()["auth"] == True, \
            f"New password not accepted: {response.json()}"
        print("✓ New password accepted for re-authentication")

    finally:
        # The factory reset is the way back that works whichever password the test left: it leaves
        # the device without one, execute_command() gives it the suite's password again, and every
        # other setting is then put back as it was.
        try:
            response = api.execute_command("set_default_settings")
            assert response.status_code == 200, f"set_default_settings: {response.status_code}"
            response = api.update_settings(settings)
            assert response.json().get("success") == True, f"settings not put back: {response.text}"
            print(f"✓ Original password restored")
        except Exception as exc:
            raise AssertionError(f"Failed to restore password: {exc}")


# Must match AUTH_LOGIN_MAX_BODY_LEN in main/auth.h.
AUTH_LOGIN_MAX_BODY_LEN = 256
# Nesting depth that overflowed the 6 KB httpd task stack in the recursive JSON parser when the
# parser was left at its stock limit of 1000 levels (depth 50 still parsed fine on hardware).
DEEP_JSON_NESTING = 100


def test_login_rejects_deeply_nested_json(api):
    """POST /auth must answer deeply nested JSON with 400 and keep serving requests afterwards"""
    body = (
        f'{{"login":"{WBMGEAPI.DEFAULT_LOGIN}","pass":"{WBMGEAPI.DEFAULT_PASSWORD}",'
        f'"extra":{"[" * DEEP_JSON_NESTING}{"]" * DEEP_JSON_NESTING}}}'
    )
    # Stay under the body size limit, so the request reaches the JSON parser at all.
    assert len(body) <= AUTH_LOGIN_MAX_BODY_LEN

    fresh_session = requests.Session()
    response = fresh_session.post(f"{api.base_url}/auth", data=body,
                                  headers={"Content-Type": "application/json"}, timeout=30)
    assert response.status_code == 400, \
        f"Login JSON nested {DEEP_JSON_NESTING} levels deep must be rejected, got {response.status_code}"
    print(f"✓ Login JSON nested {DEEP_JSON_NESTING} levels deep is rejected with 400")

    response = fresh_session.get(f"{api.base_url}/hostname", timeout=30)
    assert response.status_code == 200, f"Server must keep running, GET /hostname returned {response.status_code}"
    print("✓ Server keeps serving requests after the deeply nested login JSON")


def test_login_rejects_a_body_over_the_size_limit(api):
    """POST /auth must refuse a body over AUTH_LOGIN_MAX_BODY_LEN even when the credentials are right"""
    prefix = f'{{"login":"{WBMGEAPI.DEFAULT_LOGIN}","pass":"{WBMGEAPI.DEFAULT_PASSWORD}","pad":"'
    suffix = '"}'
    body = prefix + "x" * (AUTH_LOGIN_MAX_BODY_LEN + 1 - len(prefix) - len(suffix)) + suffix
    assert len(body) == AUTH_LOGIN_MAX_BODY_LEN + 1

    fresh_session = requests.Session()
    response = fresh_session.post(f"{api.base_url}/auth", data=body,
                                  headers={"Content-Type": "application/json"}, timeout=30)
    assert response.status_code == 400, \
        f"A {len(body)}-byte login body must be refused, got {response.status_code}: {response.text[:200]}"
    assert "session_id" not in fresh_session.cookies, "No session may be opened for an oversized body"
    print(f"✓ A {len(body)}-byte login body is refused with 400")
