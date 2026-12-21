"""Serve the Codex quota snapshot over authenticated HTTPS on a private network."""

import argparse
from hmac import compare_digest
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import re
import shutil
import ssl
import signal
from threading import Event, Lock, Thread
import time

from relais import Codex, POLL_SECONDS, SourceError, format_frame, read_windows

MAX_AGE = 45
IDLE_CLOSE_SECONDS = 90
RECENT_DEMAND_SECONDS = 5
TOKEN_PATTERN = re.compile(r"[0-9a-f]{64}")


class Demand:
    """Coalesce authorized requests; never refresh without a waiting reader."""

    def __init__(self, interval=POLL_SECONDS):
        self.interval = interval
        self.lock = Lock()
        self.wakeup = Event()
        self.last_request = None
        self.next_fetch = float("-inf")
        self.pending = False

    def touch(self, now):
        with self.lock:
            self.last_request = now
            self.pending = True
        self.wakeup.set()

    def take(self, now):
        with self.lock:
            if not self.pending or now < self.next_fetch:
                return False
            self.pending = False
            if (
                self.last_request is None
                or now - self.last_request > RECENT_DEMAND_SECONDS
            ):
                return False
            self.next_fetch = now + self.interval
            return True

    def idle(self, now):
        with self.lock:
            return (
                self.last_request is None
                or now - self.last_request >= IDLE_CLOSE_SECONDS
            )

    def wait(self, now, has_source):
        with self.lock:
            delay = max(0, self.next_fetch - now) if self.pending else None
            if has_source and self.last_request is not None:
                idle_in = max(0, self.last_request + IDLE_CLOSE_SECONDS - now)
                delay = idle_in if delay is None else min(delay, idle_in)
        self.wakeup.wait(delay)
        self.wakeup.clear()


class Snapshot:
    def __init__(self):
        self.lock = Lock()
        self.value = None

    def replace(self, windows, measured_at):
        with self.lock:
            self.value = (windows, measured_at) if windows is not None else None

    def frame(self, now, demo=False):
        with self.lock:
            value = self.value
        if value is None:
            return None
        windows, measured_at = value
        age = max(0, int(now - measured_at))
        if age > MAX_AGE:
            return None
        return format_frame(
            [
                (used, max(0, reset - age) if reset >= 0 else -1)
                for used, reset in windows
            ],
            demo,
        )


def poll(snapshot, stop, executable, demo, demand):
    source = None
    failing = False
    demo_started = time.monotonic()
    try:
        while not stop.is_set():
            now = time.monotonic()
            if demand.take(now):
                try:
                    if demo:
                        age = int(now - demo_started)
                        windows = ((27, max(0, 7320 - age)), (64, max(0, 192300 - age)))
                    else:
                        if source is None:
                            source = Codex(executable)
                        windows = read_windows(source)
                    snapshot.replace(windows, time.monotonic())
                    failing = False
                except (SourceError, OSError):
                    snapshot.replace(None, time.monotonic())
                    if source is not None:
                        source.close()
                        source = None
                    if not failing:
                        print(
                            "Codex unavailable. Check CLI sign-in and internet connection.",
                            flush=True,
                        )
                    failing = True
            else:
                if source is not None and demand.idle(now):
                    source.close()
                    source = None
                demand.wait(now, source is not None)
    finally:
        if source is not None:
            source.close()


class QuotaHandler(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path != "/v1/quotas":
            self.reply(404, b"Not found\n")
            return
        authorized = f"Bearer {self.server.token}".encode("ascii")
        supplied = self.headers.get("Authorization", "").encode("latin-1")
        if not compare_digest(supplied, authorized):
            self.reply(401, b"Unauthorized\n")
            return
        now = time.monotonic()
        if self.server.demand is not None:
            self.server.demand.touch(now)
        frame = self.server.snapshot.frame(now, self.server.demo)
        self.reply(200 if frame else 503, frame or b"Quotas unavailable\n")

    def reply(self, code, body):
        self.send_response(code)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        # Do not log requests or quota readings.
        pass


class QuotaServer(HTTPServer):
    def __init__(self, address, tls, token, snapshot, demo=False, demand=None):
        self.tls = tls
        self.token = token
        self.snapshot = snapshot
        self.demo = demo
        self.demand = demand
        super().__init__(address, QuotaHandler)

    def get_request(self):
        conn, addr = super().get_request()
        try:
            conn.settimeout(3)
            return self.tls.wrap_socket(conn, server_side=True), addr
        except OSError:
            conn.close()
            raise

    def handle_error(self, request, client_address):
        # Ordinary disconnects and short reads do not require request logs.
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", required=True, help="LAN address of the server")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument(
        "--config", type=Path, required=True, help="Private relay configuration folder"
    )
    parser.add_argument(
        "--demo", action="store_true", help="Serve clearly marked sample values"
    )
    args = parser.parse_args()
    try:
        config = args.config
        token = (config / "token").read_text().strip()
        if not TOKEN_PATTERN.fullmatch(token):
            raise ValueError("Invalid relay token file")
        executable = shutil.which("codex")
        if not args.demo and not executable:
            raise ValueError("Codex CLI is required in the service PATH")
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.minimum_version = ssl.TLSVersion.TLSv1_2
        tls.load_cert_chain(config / "server.crt", config / "server.key")
        snapshot = Snapshot()
        stop = Event()
        demand = Demand()

        def terminate(_signal, _frame):
            raise KeyboardInterrupt

        signal.signal(signal.SIGTERM, terminate)
        with QuotaServer(
            (args.bind, args.port), tls, token, snapshot, args.demo, demand
        ) as server:
            worker = Thread(
                target=poll,
                args=(snapshot, stop, executable, args.demo, demand),
                daemon=True,
            )
            worker.start()
            print(
                f"Quota relay listening on {args.bind}:{server.server_port}", flush=True
            )
            try:
                server.serve_forever()
            except KeyboardInterrupt:
                pass
            finally:
                stop.set()
                demand.wakeup.set()
                worker.join(timeout=15)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
