"""Idle connections cannot lock clients out.

The web server has 12 slots and one task. With every slot taken by a client that sends nothing,
it used to stop accepting at all, so the web interface was gone until the idle clients left;
now it closes the least recently used session to take the new client.

The Modbus TCP servers admit a limited number of clients, every one of which holds a socket and
a receiver task: 4 on each gateway port, 8 on the cache server, and 10 on all of them together,
as many as the device has RAM for. A client beyond a limit is closed at once. The gateway's own
limit is checked in 21_test_gateway_e2e_multiconn.py.

The lwIP socket budget covers all of it at once, so with every Modbus place taken the web
server still gets all its slots.
"""

import socket
import time

import pytest

import qemu_ports
from conftest import QEMU_LOG_PATH, build_gateway_fixture

WEB_SLOTS = 12                  # HTTP_SERVER_MAX_OPEN_SOCKETS in http_server.h
GATEWAY_MAX_CLIENTS = 4         # MODBUS_TCP_MAX_CLIENTS in modbus_tcp.h
CACHE_MAX_CLIENTS = 8           # CACHE_MODBUS_SERVER_MAX_CLIENTS in cache_modbus_server.h
POOL_SIZE = 10                  # MODBUS_TCP_CLIENT_POOL_SIZE in modbus_tcp.h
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


gateway_port1 = build_gateway_fixture(
    port_num=1,
    uart_tcp_port=qemu_ports.UART1_TCP_PORT,
    bridge_port=qemu_ports.GATEWAY_GUEST_PORT,
    modbus=True,
)
gateway_port2 = build_gateway_fixture(
    port_num=2,
    uart_tcp_port=qemu_ports.UART2_TCP_PORT,
    bridge_port=qemu_ports.PORT2_GUEST_PORT,
    modbus=True,
)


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
        for _ in range(CACHE_MAX_CLIENTS):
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


def _connect_all(port, count):
    sockets = []
    for _ in range(count):
        sockets.append(_connect(port))
        time.sleep(0.05)
    return sockets


@pytest.mark.timeout(300)
def test_gateway_ports_and_cache_server_share_a_pool_of_clients(
        gateway_port1, gateway_port2, cache_server_on_forwarded_port):
    held = []
    try:
        held += _connect_all(qemu_ports.CACHE_MODBUS_HOST_PORT, CACHE_MAX_CLIENTS)
        held += _connect_all(qemu_ports.GATEWAY_HOST_PORT, POOL_SIZE - CACHE_MAX_CLIENTS)
        time.sleep(1.0)
        assert not any(_closed_by_server(sock, 0.2) for sock in held), "the pool has room for all of them"

        # The gateway ports still have places of their own, the pool has none.
        for port in (qemu_ports.GATEWAY_HOST_PORT, qemu_ports.TRANSPARENT_PORT2_HOST_PORT):
            extra = _connect(port)
            try:
                assert _closed_by_server(extra, 5), f"port {port}: a client beyond the pool must be closed"
            finally:
                extra.close()

        held.pop(0).close()             # a cache client leaves and gives its place back
        time.sleep(0.5)
        held.append(_connect(qemu_ports.TRANSPARENT_PORT2_HOST_PORT))
        assert not _closed_by_server(held[-1], 2), "the freed place in the pool must be taken again"
    finally:
        _close_all(held)


def _firmware_log_size():
    return QEMU_LOG_PATH.stat().st_size if QEMU_LOG_PATH.is_file() else 0


def _firmware_log_since(offset):
    with open(QEMU_LOG_PATH, "rb") as log:
        log.seek(offset)
        return log.read().decode(errors="replace")


@pytest.mark.timeout(300)
def test_web_interface_answers_with_every_modbus_place_and_web_slot_taken(
        gateway_port1, cache_server_on_forwarded_port, api, is_qemu):
    if not is_qemu:
        pytest.skip("reads the firmware log of the QEMU run")
    log_offset = _firmware_log_size()
    held = []
    try:
        held += _connect_all(qemu_ports.CACHE_MODBUS_HOST_PORT, CACHE_MAX_CLIENTS)
        held += _connect_all(qemu_ports.GATEWAY_HOST_PORT, POOL_SIZE - CACHE_MAX_CLIENTS)
        time.sleep(1.0)
        closed = [i for i, sock in enumerate(held) if _closed_by_server(sock, 0.2)]
        assert not closed, f"every Modbus client within the limits must be admitted; closed: {closed}"

        held += _connect_all(qemu_ports.HTTP_HOST_PORT, WEB_SLOTS)
        time.sleep(1.0)

        resp = api.session.get(f"{api.base_url}/info", timeout=20)
        assert resp.status_code == 200, f"the web interface must answer: {resp.status_code}"

        # Closed web connections prove nothing here: at its limit the web server closes the least
        # recently used session, and sessions the test client closed may still count until the
        # server notices. Running out of sockets shows as a refused accept in the firmware log.
        log = _firmware_log_since(log_offset)
        refusals = [line for line in log.splitlines()
                    if ("error in accept" in line) or ("resource exhaustion" in line)]
        assert not refusals, f"the sockets ran out: {refusals}"
    finally:
        _close_all(held)
