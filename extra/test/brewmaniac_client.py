"""
Minimal client for BrewManiacEsp8266's device protocol (REST + WebSocket),
used by the integration test harness in extra/test/run_regressions.py.

Protocol reference (see DISCOVERY.md and src/BrewManiacEx.cpp /
src/BrewManiacWeb.cpp):
  - WebSocket at ws://<host>/ws: on connect the firmware pushes, in order,
    a bare "firmware info" JSON, then "setting:{...}", "auto:{...}",
    "netcfg:{...}", "timesync:{...}", and finally a bare status JSON.
    After that, bare JSON messages on the socket are status updates.
  - REST equivalents: GET /settings.php, /automation.php, /netcfg.php,
    GET /button.php?code=<n>, POST /savesettings.php, POST /saveauto.php.
  - Button bit layout (BrewManiac.cpp): bit0=Up, bit1=Down, bit2=Start,
    bit3=Enter, bit4=long-press flag. {"btn": code} on the socket, or
    /button.php?code=<n> over REST, both use this same encoding.
  - Status JSON fields (BrewManiacWeb::getCurrentStatus): state (stage id),
    btn (button label), pump, heat, temp/temps, tr (temp reached),
    paused, counting, timer (displayed seconds), stemp (setpoint),
    lcd (4 lines, each 20 chars hex-encoded, 2 hex digits per LCD byte).
"""
import json
import time

import requests
import websocket  # pip install websocket-client

BTN_UP = 0x01
BTN_DOWN = 0x02
BTN_START = 0x04
BTN_ENTER = 0x08
BTN_LONGPRESS = 0x10


def decode_lcd_line(hexline):
    """Decode one hex-encoded 20-char LCD line (as sent in status['lcd']) to text."""
    raw = bytes.fromhex(hexline)
    # BrewManiac uses a few custom glyph codes (arrows, degree symbol) outside
    # printable ASCII; render those as '?' rather than failing to decode.
    return "".join(chr(b) if 32 <= b < 127 else "?" for b in raw)


class BrewManiacClient:
    def __init__(self, host, timeout=10):
        self.host = host
        self.timeout = timeout
        self.base_url = f"http://{host}"
        self.ws = None
        self.greeting = {}

    # --- REST ---

    def get_json(self, path):
        r = requests.get(f"{self.base_url}{path}", timeout=self.timeout)
        r.raise_for_status()
        return r.json()

    def press_button(self, mask, long_press=False):
        code = mask | (BTN_LONGPRESS if long_press else 0)
        r = requests.get(f"{self.base_url}/button.php", params={"code": code}, timeout=self.timeout)
        r.raise_for_status()
        return r

    def save_settings(self, data: dict):
        r = requests.post(f"{self.base_url}/savesettings.php", data={"data": json.dumps(data)}, timeout=self.timeout)
        r.raise_for_status()
        return r

    def save_automation(self, data: dict):
        r = requests.post(f"{self.base_url}/saveauto.php", data={"data": json.dumps(data)}, timeout=self.timeout)
        r.raise_for_status()
        return r

    # --- WebSocket ---

    def connect(self):
        """Open /ws and collect the full greeting sequence (firmware/setting/auto/netcfg/timesync/status)."""
        self.ws = websocket.create_connection(f"ws://{self.host}/ws", timeout=self.timeout)
        expected = {"firmware", "setting", "auto", "netcfg", "timesync", "status"}
        seen = {}
        deadline = time.time() + self.timeout
        while len(seen) < len(expected) and time.time() < deadline:
            raw = self.ws.recv()
            tag, payload = self._split_message(raw)
            seen[tag] = payload
        missing = expected - seen.keys()
        if missing:
            raise RuntimeError(f"greeting incomplete, missing: {missing}")
        self.greeting = seen
        return seen

    @staticmethod
    def _split_message(raw):
        if raw.startswith("{"):
            return "status", json.loads(raw)
        tag, _, body = raw.partition(":")
        return tag, json.loads(body)

    def send_button(self, mask, long_press=False):
        code = mask | (BTN_LONGPRESS if long_press else 0)
        self.ws.send(json.dumps({"btn": code}))

    def wait_for_status(self, predicate, timeout=None):
        """Read status messages off the socket until predicate(status) is True."""
        timeout = self.timeout if timeout is None else timeout
        deadline = time.time() + timeout
        last = None
        while time.time() < deadline:
            raw = self.ws.recv()
            tag, payload = self._split_message(raw)
            if tag == "status":
                last = payload
                if predicate(payload):
                    return payload
        raise TimeoutError(f"status predicate not satisfied within {timeout}s, last status: {last}")

    def read_lcd_lines(self, status):
        return [decode_lcd_line(line) for line in status["lcd"]]

    def close(self):
        if self.ws:
            self.ws.close()
            self.ws = None
