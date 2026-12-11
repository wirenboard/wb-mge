"""Idle connections cannot lock clients out.

The web server has 12 slots and one task. With every slot taken by a client that sends nothing,
it used to stop accepting at all, so the web interface was gone until the idle clients left;
now it closes the least recently used session to take the new client.
"""

import socket
import time

import pytest

import qemu_ports

WEB_SLOTS = 12                  # MAX_OPEN_SOCKETS in http_server.c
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
