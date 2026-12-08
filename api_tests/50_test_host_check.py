"""The web server answers only to the names of the device itself.

A page whose name an attacker re-points at the device's LAN address (DNS rebinding) becomes
same-origin with the device for the browser, and its scripts could drive the whole API. The
browser still sends the attacker's name in the Host header, so the device serves only Host
values that are its own: an IP address, its hostname, <hostname>.local, localhost, and the names
listed in the allowed_hosts setting. Every other request gets 421 before any handler runs.
"""

import json
import socket
from urllib.parse import urlparse

import pytest
import requests
import websocket

FOREIGN_HOST = "evil.example"
MISDIRECTED = 421


@pytest.fixture(scope="module", autouse=True)
def _no_allowed_names(api):
    resp = api.update_settings({"allowed_hosts": ""})
    assert resp.status_code == 200, f"cannot reset allowed_hosts: {resp.status_code} {resp.text}"
    yield
    api.update_settings({"allowed_hosts": ""})


def _get(api, path, host, **kwargs):
    return api.session.get(f"{api.base_url}{path}", headers={"Host": host}, timeout=10, **kwargs)


def _device_hostname(api):
    response = api.session.get(f"{api.base_url}/hostname", timeout=10)
    assert response.status_code == 200, f"GET /hostname: {response.status_code}"
    return response.json()["hostname"]


def _raw_request(api, request_bytes):
    """Send bytes as they are and return the reply: the head and Content-Length bytes of body.

    The server keeps the connection open after the reply, so reading until it closes would
    only end in a timeout.
    """
    parsed = urlparse(api.base_url)
    with socket.create_connection((parsed.hostname, parsed.port or 80), timeout=10) as sock:
        sock.sendall(request_bytes)
        reply = b""
        while b"\r\n\r\n" not in reply:
            chunk = sock.recv(4096)
            if not chunk:
                return reply
            reply += chunk
        head, body = reply.split(b"\r\n\r\n", 1)
        length = 0
        for line in head.split(b"\r\n")[1:]:
            name, _, value = line.partition(b":")
            if name.strip().lower() == b"content-length":
                length = int(value.strip())
        while len(body) < length:
            chunk = sock.recv(4096)
            if not chunk:
                break
            body += chunk
    return head + b"\r\n\r\n" + body


@pytest.mark.parametrize("method,path", [
    ("GET", "/"),
    ("GET", "/index.js"),
    ("GET", "/hostname"),
    ("GET", "/info"),
    ("GET", "/settings"),
    ("POST", "/settings"),
    ("POST", "/auth"),
    ("POST", "/cmd"),
    ("GET", "/sniffer/status"),
    ("GET", "/sniffer/ws"),
    ("GET", "/cache/status"),
    ("POST", "/ports/1/mode"),
])
def test_foreign_host_is_refused_before_any_handler(api, method, path):
    response = api.session.request(method, f"{api.base_url}{path}", headers={"Host": FOREIGN_HOST},
                                   json={}, timeout=10)
    assert response.status_code == MISDIRECTED, \
        f"{method} {path} with Host {FOREIGN_HOST}: expected 421, got {response.status_code}"


def test_misdirected_reply_tells_what_to_do(api):
    response = _get(api, "/", f"{FOREIGN_HOST}:8080")

    assert response.status_code == MISDIRECTED
    assert response.headers.get("Content-Type") == "text/plain; charset=utf-8"
    response.encoding = "utf-8"
    body = response.text
    assert f"«{FOREIGN_HOST}»" in body, f"the refused name (without the port) must be named: {body!r}"
    assert f'"{FOREIGN_HOST}"' in body, body
    assert "«Разрешённые имена»" in body, body
    assert '"Allowed names"' in body, body
    assert _device_hostname(api).lower() not in body.lower(), "the reply must not reveal the device name"


def test_misdirected_reply_truncates_a_long_name(api):
    long_name = "a" * 60 + "." + "b" * 60 + ".example"
    response = _get(api, "/", long_name)

    assert response.status_code == MISDIRECTED
    assert long_name not in response.content.decode("utf-8")


def test_misdirected_reply_echoes_only_printable_ascii(api):
    reply = _raw_request(api, b"GET / HTTP/1.1\r\nHost: evil\xffname.example\r\nConnection: close\r\n\r\n")

    assert reply.startswith(b"HTTP/1.1 421 "), reply[:64]
    body = reply.split(b"\r\n\r\n", 1)[1]
    assert b"\xff" not in body, body
    assert b"evil?name.example" in body, body


@pytest.mark.parametrize("host", [
    "10.0.2.15",
    "10.0.2.15:80",
    "192.168.5.1",
    "127.0.0.1",
    "[::1]",
    "[fe80::1]:8080",
])
def test_ip_address_hosts_are_served(api, host):
    response = _get(api, "/hostname", host)
    assert response.status_code == 200, f"Host {host}: expected 200, got {response.status_code}"


def test_device_names_are_served(api):
    hostname = _device_hostname(api)
    for host in [hostname, hostname.upper(), f"{hostname}.local", f"{hostname}.LOCAL.",
                 f"{hostname}.local:80", "localhost", "LOCALHOST:8080"]:
        response = _get(api, "/hostname", host)
        assert response.status_code == 200, f"Host {host}: expected 200, got {response.status_code}"


@pytest.mark.parametrize("host", [
    "evil.example",
    "1.2.3.4.evil.example",
    "10.0.2.15.evil.example",
    "localhost.evil.example",
    "local",
    "999.1.1.1",
    "1.2.3",
])
def test_names_that_only_look_like_ours_are_refused(api, host):
    response = _get(api, "/hostname", host)
    assert response.status_code == MISDIRECTED, f"Host {host}: expected 421, got {response.status_code}"


def test_hostname_with_another_suffix_is_refused(api):
    hostname = _device_hostname(api)
    for host in [f"{hostname}.evil.example", f"{hostname}.localx", f"x{hostname}"]:
        response = _get(api, "/hostname", host)
        assert response.status_code == MISDIRECTED, f"Host {host}: expected 421, got {response.status_code}"


def test_request_without_host_is_served(api):
    reply = _raw_request(api, b"GET /hostname HTTP/1.0\r\n\r\n")
    assert reply.startswith(b"HTTP/1.1 200 "), reply[:64]


def test_allowed_names_setting(api):
    assert _get(api, "/hostname", "mge.lab.example").status_code == MISDIRECTED

    resp = api.update_settings({"allowed_hosts": "mge.lab.example, Mge-2.example"})
    assert resp.status_code == 200 and resp.json().get("success") is True, resp.text
    assert api.get_settings().json()["allowed_hosts"] == "mge.lab.example, Mge-2.example"

    for host in ["mge.lab.example", "MGE.LAB.EXAMPLE.", "mge-2.example:8080"]:
        response = _get(api, "/hostname", host)
        assert response.status_code == 200, f"allowed Host {host}: got {response.status_code}"
    for host in ["lab.example", "mge.lab.example.evil", "mge-3.example"]:
        response = _get(api, "/hostname", host)
        assert response.status_code == MISDIRECTED, f"Host {host}: got {response.status_code}"

    resp = api.update_settings({"allowed_hosts": ""})
    assert resp.status_code == 200 and resp.json().get("success") is True, resp.text
    assert _get(api, "/hostname", "mge.lab.example").status_code == MISDIRECTED


@pytest.mark.parametrize("value", [
    "bad name!",
    "mge..example",
    "-mge.example",
    "mge_1.example",
    "http://mge.example",
    "mge.example:8080",
    "a" * 64,
])
def test_invalid_allowed_names_are_rejected(api, value):
    response = api.update_settings({"allowed_hosts": value})
    assert response.status_code == 200
    assert response.json().get("success") is False, f"{value!r} must be rejected: {response.text}"
    assert api.get_settings().json()["allowed_hosts"] == ""


def test_websocket_upgrade_with_foreign_host_is_closed(api):
    parsed = urlparse(api.base_url)
    cookies = "; ".join(f"{k}={v}" for k, v in api.session.cookies.items())
    ws = websocket.WebSocket()
    ws.settimeout(30)
    try:
        ws.connect(f"ws://{parsed.hostname}:{parsed.port or 80}/sniffer/ws",
                   cookie=cookies, host=FOREIGN_HOST)
    except (websocket.WebSocketException, OSError):
        return                                                  # refused at the handshake
    try:
        # The handshake answer (101) leaves before any handler runs, so the device can only
        # close the connection right after it. A connection still open after the timeout is
        # a sniffer session served to the foreign page.
        ws.settimeout(10)
        with pytest.raises((websocket.WebSocketConnectionClosedException, ConnectionError)):
            ws.send(json.dumps({"cmd": "start", "port": 1}))
            ws.recv()
    finally:
        ws.close()
