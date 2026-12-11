"""The device takes changes only from its own pages.

A page of another site can send requests to the device by its real address: the browser does not
let the page read the answers, but a request that changes something does its work all the same.
The browser names the page's site in the Origin header of such a request, so a request that
changes something (any method but GET, HEAD and OPTIONS) and a WebSocket upgrade are refused when
their Origin names another host than Host does: 403, or a closed WebSocket. Clients other than
browsers send no Origin and are served as before; the scheme and the ports are not compared.

Every reply also tells the browser not to show the web interface in a frame of another page, where
a page of another site could overlay it to steal clicks (Content-Security-Policy frame-ancestors
and X-Frame-Options), not to guess another type than the reply names (X-Content-Type-Options), to
load only the device's own files and to send no Referer to other sites.
"""

import json
import socket
from urllib.parse import urlparse

import pytest
import requests
import websocket

from api_client import WBMGEAPI

FOREIGN_ORIGIN = "http://evil.example"
FORBIDDEN = 403


def _own_origin(api):
    return api.base_url.rstrip("/")


def _post(api, path, origin, **kwargs):
    headers = {} if origin is None else {"Origin": origin}
    return api.session.post(f"{api.base_url}{path}", headers=headers, timeout=10, **kwargs)


# Bodies that change nothing even if they got through, so that a broken check fails the test
# without breaking the tests after it; /settings is the exception and is put back.
@pytest.mark.parametrize("path, body", [
    ("/settings", {"hostname": "evil-name"}),
    ("/cmd", {"cmd": "not-a-command"}),
    ("/logout", None),
    ("/ports/1/mode", {"mode": "not-a-mode"}),
])
def test_change_from_another_site_is_refused(api, path, body):
    hostname = api.get_settings().json()["hostname"]
    try:
        resp = _post(api, path, FOREIGN_ORIGIN, json=body)

        assert resp.status_code == FORBIDDEN, f"{path}: {resp.status_code} {resp.text}"
        assert "another site" in resp.text, resp.text
        assert api.get_session().status_code == 200, "the session must stay: logout was refused too"
        assert api.get_settings().json()["hostname"] == hostname, "nothing may be written"
    finally:
        if api.get_session().status_code != 200:
            api.auth()
        if api.get_settings().json()["hostname"] != hostname:
            api.update_settings({"hostname": hostname})


def test_login_from_another_site_is_refused(api):
    resp = requests.post(f"{api.base_url}/auth", headers={"Origin": FOREIGN_ORIGIN},
                         json={"login": WBMGEAPI.DEFAULT_LOGIN, "pass": WBMGEAPI.DEFAULT_PASSWORD}, timeout=10)
    assert resp.status_code == FORBIDDEN, resp.text
    assert "session_id" not in resp.cookies


def test_page_without_a_site_is_refused(api):
    resp = _post(api, "/settings", "null", json={})
    assert resp.status_code == FORBIDDEN, resp.text


def test_changes_from_its_own_pages_and_scripts_are_taken(api):
    hostname = api.get_settings().json()["hostname"]

    for origin in (_own_origin(api), None):
        resp = _post(api, "/settings", origin, json={"hostname": hostname})
        assert resp.status_code == 200, f"Origin {origin!r}: {resp.status_code} {resp.text}"
        assert resp.json().get("success") is True, resp.text


def test_another_port_of_the_same_host_is_taken(api):
    # A proxy in front of the device may serve it on another port and over HTTPS.
    parsed = urlparse(api.base_url)
    resp = _post(api, "/settings", f"https://{parsed.hostname}:8443", json={})
    assert resp.status_code == 200, resp.text


def test_reads_from_another_site_are_answered(api):
    # Without CORS headers the browser keeps the answer from the other site's page.
    resp = api.session.get(f"{api.base_url}/info", headers={"Origin": FOREIGN_ORIGIN}, timeout=10)
    assert resp.status_code == 200
    assert "Access-Control-Allow-Origin" not in resp.headers


def _sniffer_ws(api, origin):
    parsed = urlparse(api.base_url)
    cookies = "; ".join(f"{k}={v}" for k, v in api.session.cookies.items())
    ws = websocket.WebSocket()
    ws.settimeout(30)
    ws.connect(f"ws://{parsed.hostname}:{parsed.port or 80}/sniffer/ws", cookie=cookies, origin=origin)
    return ws


def test_websocket_from_another_site_is_closed(api):
    try:
        ws = _sniffer_ws(api, FOREIGN_ORIGIN)
    except (websocket.WebSocketException, OSError):
        return                                                  # refused at the handshake
    try:
        # The handshake answer (101) leaves before any handler runs, so the device can only close
        # the connection right after it. A connection still open after the timeout is a sniffer
        # session served to the other site's page.
        ws.settimeout(10)
        with pytest.raises((websocket.WebSocketConnectionClosedException, ConnectionError)):
            ws.send(json.dumps({"cmd": "start", "port": 1}))
            ws.recv()
    finally:
        ws.close()


def test_websocket_from_its_own_page_stays_open(api):
    ws = _sniffer_ws(api, _own_origin(api))
    try:
        ws.settimeout(3)
        try:
            ws.recv()
        except websocket.WebSocketTimeoutException:
            pass                                                # open and quiet: served
    finally:
        ws.close()


def _assert_browser_security_headers(headers):
    csp = headers.get("Content-Security-Policy", "")
    assert "default-src 'self'" in csp, csp
    assert "frame-ancestors 'none'" in csp, csp
    assert "connect-src 'self' https://fw-releases.wirenboard.com" in csp, csp
    assert headers.get("X-Frame-Options") == "DENY"
    assert headers.get("X-Content-Type-Options") == "nosniff"
    assert headers.get("Referrer-Policy") == "no-referrer"


@pytest.mark.parametrize("path", ["/", "/index.js", "/info"])
def test_replies_carry_the_browser_security_headers(api, path):
    resp = api.session.get(f"{api.base_url}{path}", timeout=10)

    assert resp.status_code == 200, f"{path}: {resp.status_code}"
    _assert_browser_security_headers(resp.headers)


# The server answers these by itself, before any handler runs.
@pytest.mark.parametrize("method, path, status", [
    ("GET", "/no-such-page", 404),
    ("DELETE", "/info", 405),
])
def test_errors_of_the_server_itself_carry_the_browser_security_headers(api, method, path, status):
    resp = api.session.request(method, f"{api.base_url}{path}", timeout=10)

    assert resp.status_code == status, f"{method} {path}: {resp.status_code}"
    _assert_browser_security_headers(resp.headers)


def test_unparsable_request_gets_the_browser_security_headers(api):
    host = urlparse(api.base_url)
    with socket.create_connection((host.hostname, host.port), timeout=10) as sock:
        sock.sendall(b"NOT A REQUEST\r\n\r\n")
        reply = b""
        while b"\r\n\r\n" not in reply:
            chunk = sock.recv(4096)
            if not chunk:
                break
            reply += chunk

    head = reply.split(b"\r\n\r\n", 1)[0].decode(errors="replace").split("\r\n")
    assert head[0].startswith("HTTP/1.1 400"), head[0]
    headers = requests.structures.CaseInsensitiveDict(
        line.split(": ", 1) for line in head[1:] if ": " in line)
    _assert_browser_security_headers(headers)
