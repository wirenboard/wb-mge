"""Runs the Renode build of WB-MGE in Renode, its Ethernet on a gvproxy network, until interrupted (`make renode-run`).

gvproxy (containers/gvisor-tap-vsock) is a user-mode network stack: the machine reaches it through gvproxy's QEMU
socket (simulation/network.resc), the firmware takes its address from gvproxy's DHCP server, and gvproxy forwards the
slot's host ports of api_tests/qemu_ports.py on 127.0.0.1 to the firmware's ports, as the hostfwd rules of the QEMU run
do. It needs no TAP device and no privileges. Virtual time advances with the instructions the core executes, while
the core waits for an interrupt it does not run ahead of the host clock, and after a lag it does not run faster than
the host to make the lag up (HostPacer, simulation/mge.repl).
UART0 is shown here as the firmware writes it. Ctrl-C, SIGTERM and SIGHUP stop Renode first, then gvproxy; if this
script dies without stopping them (SIGKILL), the kernel sends both SIGTERM. Linux only, as the downloads of renode.mk.
"""

import argparse
import ctypes
import http.client
import json
import os
import signal
import socket
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "api_tests"))
import qemu_ports  # noqa: E402

POLL_SECONDS = 0.2
SOCKET_WAIT_SECONDS = 10    # gvproxy creates its sockets at once
STOP_WAIT_SECONDS = 10      # Renode and gvproxy exit within a second of SIGTERM
PR_SET_PDEATHSIG = 1        # linux/prctl.h


class UnixHTTPConnection(http.client.HTTPConnection):
    """HTTP to gvproxy's API, which listens on a UNIX socket"""

    def __init__(self, socket_path):
        super().__init__("gvproxy")
        self.socket_path = socket_path

    def connect(self):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(str(self.socket_path))


def gvproxy_api(socket_path, path, body=None):
    connection = UnixHTTPConnection(socket_path)
    try:
        if body is None:
            connection.request("GET", path)
        else:
            connection.request("POST", path, json.dumps(body), {"Content-Type": "application/json"})
        response = connection.getresponse()
        text = response.read().decode()
        if response.status != 200:
            raise RuntimeError(f"gvproxy {path}: HTTP {response.status} {text.strip()}")
        return json.loads(text) if text.strip() else None
    finally:
        connection.close()


class Console:
    """Prints what the firmware has written to the UART0 file since the last call"""

    def __init__(self, path):
        self.path = Path(path)
        self.offset = 0

    def show(self):
        if not self.path.exists():
            return
        with open(self.path, "rb") as file:
            file.seek(self.offset)
            data = file.read()
        self.offset += len(data)
        if data:
            sys.stdout.write(data.decode(errors="replace"))
            sys.stdout.flush()


def interrupt(signum, frame):
    """SIGTERM and SIGHUP - `timeout`, make passing its SIGTERM on, a closed terminal - stop the run as Ctrl-C does"""
    raise KeyboardInterrupt


def die_with_launcher(launcher):
    """For a child, before it starts: SIGTERM from the kernel when the launcher dies"""
    def set_up():
        # The launcher's SIGTERM handler is inherited until exec: a SIGTERM caught by it here would be lost
        signal.signal(signal.SIGTERM, signal.SIG_DFL)
        ctypes.CDLL(None).prctl(PR_SET_PDEATHSIG, signal.SIGTERM)
        if os.getppid() != launcher:            # it died before prctl
            os.kill(os.getpid(), signal.SIGTERM)
    return set_up


def stop(process):
    """Renode exits through Emulator.Exit() on SIGTERM (its monitor here reads no commands: --disable-gui), gvproxy
    on SIGTERM too"""
    if process is None or process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(STOP_WAIT_SECONDS)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--renode", required=True, help="Renode executable")
    parser.add_argument("--gvproxy", required=True, help="gvproxy executable")
    parser.add_argument("--rom", required=True, help="ESP32 mask ROM image")
    parser.add_argument("--flash", required=True, help="flash image of the Renode build")
    parser.add_argument("--efuse", required=True, help="eFuse image")
    parser.add_argument("--uart0", required=True, help="file that receives UART0")
    parser.add_argument("--log", required=True, help="Renode's log")
    parser.add_argument("--workdir", required=True, help="directory for gvproxy's sockets and the other logs")
    args = parser.parse_args()

    workdir = Path(args.workdir).resolve()
    workdir.mkdir(parents=True, exist_ok=True)
    netdev = workdir / "gvproxy-qemu.sock"
    api = workdir / "gvproxy-api.sock"
    for path in (netdev, api, Path(args.uart0)):
        path.unlink(missing_ok=True)

    # The children get sessions of their own, so that Ctrl-C reaches this script alone and it stops them in order
    for signum in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(signum, interrupt)
    launcher = os.getpid()
    output = workdir / "renode-output.log"
    gvproxy = renode = None
    with open(workdir / "gvproxy.log", "w") as gvproxy_log, open(output, "w") as renode_output:
        try:
            gvproxy = subprocess.Popen(
                [args.gvproxy, "-ssh-port", "-1", "-listen-qemu", f"unix://{netdev}", "-services", f"unix://{api}"],
                stdout=gvproxy_log, stderr=subprocess.STDOUT, start_new_session=True,
                preexec_fn=die_with_launcher(launcher))
            deadline = time.monotonic() + SOCKET_WAIT_SECONDS
            while not (netdev.exists() and api.exists()):
                if gvproxy.poll() is not None or time.monotonic() > deadline:
                    sys.exit(f"gvproxy did not start, see {workdir / 'gvproxy.log'}")
                time.sleep(POLL_SECONDS)
            # gvproxy's own addresses (the gateway, the static lease of its default configuration): the firmware's
            # lease is the one that comes next
            own = set(gvproxy_api(api, "/services/dhcp/leases"))

            renode = subprocess.Popen(
                [args.renode, "--disable-gui", "--plain", "--port", "-1", "--hide-log",
                 "-e", f"logFile @{args.log}",
                 "-e", f"$rom=@{args.rom}", "-e", f"$flash=@{args.flash}", "-e", f"$efuse=@{args.efuse}",
                 "-e", f"$uart0=@{args.uart0}", "-e", f"include @{ROOT / 'simulation' / 'mge.resc'}",
                 "-e", f"$netdev=@{netdev}", "-e", f"include @{ROOT / 'simulation' / 'network.resc'}",
                 "-e", "start"],
                stdin=subprocess.DEVNULL, stdout=renode_output, stderr=subprocess.STDOUT, start_new_session=True,
                preexec_fn=die_with_launcher(launcher))
            print(f"Renode started; its output: {output}, its log: {args.log}")

            console = Console(args.uart0)
            address = None
            while address is None:
                if renode.poll() is not None:
                    console.show()
                    sys.exit(f"Renode exited with {renode.returncode}, see {output}")
                console.show()
                leases = [ip for ip in gvproxy_api(api, "/services/dhcp/leases") if ip not in own]
                address = leases[0] if leases else None
                time.sleep(POLL_SECONDS)

            forwards = []
            for protocol, host_port, guest_port in qemu_ports.GUEST_FORWARDS:
                gvproxy_api(api, "/services/forwarder/expose", {
                    "local": f"{qemu_ports.HOST}:{host_port}",
                    "remote": f"{address}:{guest_port}",
                    "protocol": protocol,
                })
                forwards.append(f"{protocol} {host_port}->{guest_port}")
            console.show()
            print(f"\nThe device took {address} (slot {qemu_ports.SLOT}: {', '.join(forwards)})")
            print(f"Web interface: http://{qemu_ports.HOST}:{qemu_ports.HTTP_HOST_PORT}/ (Ctrl-C stops)\n", flush=True)

            while renode.poll() is None:
                console.show()
                time.sleep(POLL_SECONDS)
            console.show()
            sys.exit(f"Renode exited with {renode.returncode}, see {output}")
        except KeyboardInterrupt:
            print("\nStopping Renode and gvproxy")
        finally:
            # Another Ctrl-C or signal now would end this script before gvproxy, which holds the slot's ports, is gone
            for signum in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP):
                signal.signal(signum, signal.SIG_IGN)
            stop(renode)
            stop(gvproxy)


if __name__ == "__main__":
    main()
