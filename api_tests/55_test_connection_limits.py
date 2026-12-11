"""Idle connections cannot lock clients out.

The web server has 12 slots and one task. With every slot taken by a client that sends nothing,
it used to stop accepting at all, so the web interface was gone until the idle clients left;
now it closes the least recently used session to take the new client.

The Modbus TCP servers, the gateway on 502/503 and the cache server on 504, admit at most 4
clients each: every client holds a socket and a receiver task, and lwIP has about 14 sockets for
the web interface and all the servers together. A client beyond the limit is closed at once.
The gateway's limit is checked in 21_test_gateway_e2e_multiconn.py.
"""

import socket
import time

import pytest

import qemu_ports

WEB_SLOTS = 12                  # MAX_OPEN_SOCKETS in http_server.c
MODBUS_MAX_CLIENTS = 4          # TCP_SERVER_MODBUS_MAX_CLIENTS in tcp_server.h
CONNECT_TIMEOUT_S = 15.0        # rides out a SYN drop in QEMU's emulated OpenETH


def _connect(port):
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.settimeout(CONNECT_TIMEOUT_S)
    sock.connect((qemu_ports.HOST, port))
    return sock


def _closed_by_server(sock, timeout_s):
    """True when the server closes the connection within timeout_s without sending anything."""
    sock.settimeout(timeout_s)
    try:
        return sock.recv(1) == b""
    except (ConnectionResetError, BrokenPipeError):
        return True
    except socket.timeout:
        return False


@pytest.fixture
def cache_server_on_forwarded_port(api):
    """The cache server on the guest port QEMU forwards, put back as it was afterwards."""
    keys = ("cache_modbus_server_enabled", "cache_modbus_port")
    snapshot = api.get_settings().json()
    resp = api.update_settings({"cache_modbus_server_enabled": True,
                                "cache_modbus_port": qemu_ports.CACHE_MODBUS_GUEST_PORT})
    assert resp.status_code == 200 and resp.json().get("success") is True, resp.text
    deadline = time.monotonic() + 15
    while True:                       # the server restarts in a task of its own
        sock = _connect(qemu_ports.CACHE_MODBUS_HOST_PORT)
        closed = _closed_by_server(sock, 0.5)
        sock.close()
        if not closed:
            break
        assert time.monotonic() < deadline, "the cache server does not listen on the forwarded port"
        time.sleep(0.5)
    time.sleep(0.5)                   # let the probe's receiver task free its place
    yield
    resp = api.update_settings({key: snapshot[key] for key in keys})
    assert resp.status_code == 200, resp.text


def _close_all(sockets):
    for sock in sockets:
        try:
            sock.close()
        except OSError:
            pass


@pytest.mark.timeout(120)
def test_web_interface_answers_with_every_slot_held_by_idle_clients(api):
    idle = []
    try:
        # Stagger the SYNs so they do not hit the emulated OpenETH in the same tick.
        for _ in range(WEB_SLOTS):
            idle.append(_connect(qemu_ports.HTTP_HOST_PORT))
            time.sleep(0.05)

        resp = api.session.get(f"{api.base_url}/info", timeout=20)
        assert resp.status_code == 200, f"the web interface must answer: {resp.status_code}"
        assert any(_closed_by_server(sock, 0.2) for sock in idle), \
            "the least recently used idle session must have made room"
    finally:
        _close_all(idle)


@pytest.mark.timeout(120)
def test_cache_server_admits_a_limited_number_of_clients(cache_server_on_forwarded_port):
    clients = []
    try:
        for _ in range(MODBUS_MAX_CLIENTS):
            clients.append(_connect(qemu_ports.CACHE_MODBUS_HOST_PORT))
            time.sleep(0.05)

        extra = _connect(qemu_ports.CACHE_MODBUS_HOST_PORT)
        try:
            assert _closed_by_server(extra, 5), "a client beyond the limit must be closed at once"
        finally:
            extra.close()
        assert not any(_closed_by_server(sock, 0.5) for sock in clients), "the admitted clients stay"

        clients.pop(0).close()
        time.sleep(0.5)                 # let the receiver task see the close and free the place
        clients.append(_connect(qemu_ports.CACHE_MODBUS_HOST_PORT))
        assert not _closed_by_server(clients[-1], 2), "a freed place must be taken again"
    finally:
        _close_all(clients)
