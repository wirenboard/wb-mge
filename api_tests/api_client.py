"""WB-MGE HTTP API client"""

import time

import requests

import qemu_ports


# Client timeout of GET /sniffer/status. Named rather than inlined so that everything which
# talks to this endpoint reads the same number: get_sniffer_status() below, the poll budget in
# sniffer_helpers._poll_sniffer_status(), and 13_test_ports' unauthenticated check, which uses
# a bare requests.Session against the same URL and should not be more or less patient than the
# client. It carries no other contract — in particular, the poll's budget is deliberately
# LARGER than this timeout, and why that is safe is stated once, in that poll's docstring.
SNIFFER_STATUS_TIMEOUT_S = 10


class _DelayedSession(requests.Session):
    """A requests.Session that sleeps 100ms before every request."""

    DELAY_S = 0.10

    def request(self, method, url, **kwargs):
        time.sleep(self.DELAY_S)
        return super().request(method, url, **kwargs)


class WBMGEAPI:
    # The credentials the suite keeps on the device. A device comes from the factory, and back from
    # a reset, without a password, and everything is open then: establish_password() gives it this
    # one, so the tests that expect a request without a session to be refused have one to refuse.
    # The login is the factory one.
    DEFAULT_LOGIN = "admin"
    DEFAULT_PASSWORD = "suite-pass-1"
    # The factory password of the versions before the device came without one. A device upgraded
    # from them keeps it until it is changed.
    LEGACY_PASSWORD = "admin"

    def __init__(self, base_url=None):
        # Default follows WB_MGE_PORT_SLOT so a client built without an explicit URL still
        # targets this run's HTTP host port. conftest's `api` fixture passes --ip explicitly.
        if base_url is None:
            base_url = f"http://{qemu_ports.HOST}:{qemu_ports.HTTP_HOST_PORT}"
        self.base_url = base_url
        self.session = _DelayedSession()

        self.session.headers.update({
            'User-Agent': 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36',
            'Accept': 'application/json, text/plain, */*',
            'Accept-Language': 'en-US,en;q=0.9',
            'Accept-Encoding': 'identity',
            'Connection': 'close',
            'Cache-Control': 'no-cache',
        })

        self.session.verify = False

        try:
            import urllib3
            urllib3.disable_warnings(urllib3.exceptions.InsecureRequestWarning)
        except ImportError:
            pass

    def reconnect(self):
        """Close current session and create a new one, preserving auth cookies."""
        old_cookies = self.session.cookies.copy()
        self.session.close()
        self.session = _DelayedSession()
        self.session.headers.update({
            'User-Agent': 'Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36',
            'Accept': 'application/json, text/plain, */*',
            'Accept-Language': 'en-US,en;q=0.9',
            'Accept-Encoding': 'identity',
            'Connection': 'close',
            'Cache-Control': 'no-cache',
        })
        self.session.verify = False
        self.session.cookies.update(old_cookies)

    def auth(self, login=DEFAULT_LOGIN, password=DEFAULT_PASSWORD):
        """Authorization"""
        try:
            response = self.session.post(f"{self.base_url}/auth", json={
                "login": login,
                "pass": password
            }, timeout=10)
            return response
        except requests.exceptions.RequestException:
            raise

    def establish_password(self):
        """Log in, first giving the device the suite's password when it has none.

        Without a password the device lets every request in and opens no session: the suite's
        password is set then, and the device answers that request with a session. A device that
        still has the factory password of earlier versions gets the suite's one too. Returns
        True once this client holds a session.
        """
        response = self.get_session()
        if response.status_code == 200:
            if response.json().get("password_set") is not False:
                return True
            response = self.update_settings({"login": self.DEFAULT_LOGIN, "pass": self.DEFAULT_PASSWORD})
            return response.status_code == 200 and response.json().get("success") is True
        if self.auth().json().get("auth") is True:
            return True
        if self.auth(self.DEFAULT_LOGIN, self.LEGACY_PASSWORD).json().get("auth") is not True:
            return False
        response = self.update_settings({"pass": self.DEFAULT_PASSWORD, "current_pass": self.LEGACY_PASSWORD})
        return response.status_code == 200 and response.json().get("success") is True

    def get_info(self):
        """Get device information"""
        return self.session.get(f"{self.base_url}/info", timeout=10)

    def get_settings(self):
        """Get settings"""
        # GET /settings serialises ~50 fields, each a keyed NVS read; under QEMU
        # emulated-flash load this can take several seconds (occasionally >10 s),
        # so allow a generous read timeout to avoid spurious ReadTimeout flakes.
        return self.session.get(f"{self.base_url}/settings", timeout=30)

    def update_settings(self, data):
        """Update settings"""
        return self.session.post(f"{self.base_url}/settings", json=data, timeout=30)

    def start_wifi_scan(self):
        """Start WiFi scan"""
        return self.session.post(f"{self.base_url}/wifi_scan/start", timeout=10)

    def get_wifi_scan_results(self):
        """Get WiFi scan results"""
        return self.session.get(f"{self.base_url}/wifi_scan/results", timeout=10)

    def get_ap_clients(self):
        """Get list of AP clients"""
        return self.session.get(f"{self.base_url}/ap_clients", timeout=10)

    def get_static_file(self, path):
        """Get static file"""
        return self.session.get(f"{self.base_url}/{path}", timeout=10)

    def get_session(self):
        """Check session status"""
        return self.session.get(f"{self.base_url}/session", timeout=10)

    def logout(self):
        """Logout"""
        return self.session.post(f"{self.base_url}/logout", timeout=10)

    def get_uptime(self):
        """Get device uptime"""
        return self.session.get(f"{self.base_url}/uptime", timeout=10)

    def get_cache_status(self):
        """Get cache server status"""
        return self.session.get(f"{self.base_url}/cache/status", timeout=10)

    def get_cache_csv(self):
        """Get cached register map as CSV"""
        return self.session.get(f"{self.base_url}/cache/csv", timeout=10)

    def get_cache_json(self):
        """Get cached register map as JSON"""
        return self.session.get(f"{self.base_url}/cache/json", timeout=10)

    def get_hostname(self):
        """Get device hostname"""
        return self.session.get(f"{self.base_url}/hostname", timeout=10)

    def set_port_mode(self, port_num, mode, settle_retries=2, settle_s=0.5):
        """Set port mode via POST /ports/{port_num}/mode

        30s timeout: a port-mode change runs serial+bridge deinit and reinit,
        which under host CPU contention (QEMU on a busy host) can take several
        seconds — especially when the listen socket from the previous mode is
        still being released by lwIP and create_listen_socket() retries.

        Transient-ESP_FAIL retry: under sustained mode switching without a reboot
        (the firmware's create_listen_socket retries bind() a few times at 100 ms
        while the previous mode's TCP pcb is still being released by lwIP, then
        gives up and the handler returns HTTP 400 {"error":"ESP_FAIL"}), wait and
        retry to give lwIP more time to free the socket. Only this specific
        transient failure is retried; a 200 or any other 400 (e.g. validation
        errors on a bad mode string) is returned immediately and unchanged.
        """
        resp = None
        for attempt in range(settle_retries + 1):
            resp = self.session.post(
                f"{self.base_url}/ports/{port_num}/mode",
                json={"mode": mode},
                timeout=30
            )
            if resp.status_code != 400 or "ESP_FAIL" not in resp.text:
                return resp
            if attempt < settle_retries:
                time.sleep(settle_s)
        return resp

    def set_port_cache(self, port_num, enabled):
        """Enable/disable the per-port cache overlay via POST /ports/{port_num}/cache.

        The cache overlay is orthogonal to the transport mode: it can be toggled
        live without a port reinit, so a short timeout is sufficient.
        """
        return self.session.post(
            f"{self.base_url}/ports/{port_num}/cache",
            json={"enabled": enabled},
            timeout=10
        )

    def send_packet(self, port_num: int, hex_str: str):
        """Send a raw RTU hex frame to an RS-485 port via POST /ports/{N}/send"""
        return self.session.post(
            f"{self.base_url}/ports/{port_num}/send",
            json={"hex": hex_str},
            timeout=10
        )

    def get_wb_test(self):
        """Get WB test status"""
        return self.session.get(f"{self.base_url}/wb_test", timeout=10)

    def set_wb_test(self, clock_out: bool):
        """Set WB test clock_out"""
        return self.session.post(f"{self.base_url}/wb_test", json={"clock_out": clock_out}, timeout=10)

    def get_sniffer_status(self):
        """Get sniffer status for all ports"""
        return self.session.get(f"{self.base_url}/sniffer/status",
                                timeout=SNIFFER_STATUS_TIMEOUT_S)

    def wait_for_ready(self, timeout=1800, interval=1):
        """Poll the server until it responds, then reconnect and re-auth."""
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            time.sleep(interval)
            self.reconnect()
            try:
                self.establish_password()
                resp = self.get_info()
                if resp.status_code == 200:
                    return
            except requests.exceptions.RequestException:
                continue
        raise TimeoutError(f"Server did not come back within {timeout}s")

    def execute_command(self, cmd):
        """Execute command"""
        try:
            print(f"Sending command: {cmd}")
            payload = {"cmd": cmd}
            print(f"JSON payload: {payload}")

            response = self.session.post(f"{self.base_url}/cmd", json=payload, timeout=30)
            print(f"Command {cmd} sent, status: {response.status_code}")

            if cmd == "set_default_settings" and response.status_code == 200:
                # The reset ends every session, this client's too, and leaves the device without a
                # password. Give it the suite's one back and log in, so the test can carry on.
                self.establish_password()

            return response
        except requests.exceptions.RequestException as e:
            print(f"Error sending command {cmd}: {e}")
            raise
