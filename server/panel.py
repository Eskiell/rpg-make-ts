#!/usr/bin/env python3
"""Run a private web dashboard and its dedicated RPG Make TS world process."""

import argparse
import hmac
import json
import os
import secrets
import signal
import stat
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

HERE = Path(__file__).resolve().parent
INSTALLED = HERE.parent / "share" / "rpg-make-ts" / "web"
WEB = INSTALLED if INSTALLED.is_dir() else HERE / "web"
DEFAULT_ENGINE = HERE / "RPGMakeTSServer" if INSTALLED.is_dir() else HERE.parent / "build-ts" / "RPGMakeTSServer"
FILES = {
    "/": ("index.html", "text/html; charset=utf-8"),
    "/style.css": ("style.css", "text/css; charset=utf-8"),
    "/app.js": ("app.js", "text/javascript; charset=utf-8"),
    "/mark.svg": ("mark.svg", "image/svg+xml"),
    "/vale.svg": ("vale.svg", "image/svg+xml"),
}


def admin_key(path):
    try:
        with path.open("x", encoding="ascii") as output:
            output.write(secrets.token_urlsafe(36) + "\n")
    except FileExistsError:
        pass
    info = path.lstat()
    if not stat.S_ISREG(info.st_mode) or info.st_uid != os.geteuid() or info.st_mode & 0o077:
        raise ValueError("Use an owner-only admin.token file (chmod 600).")
    key = path.read_text(encoding="ascii").strip()
    if not 32 <= len(key) <= 256 or not key.isprintable() or any(ch.isspace() for ch in key):
        raise ValueError("Invalid admin.token. Use 32 to 256 printable characters without spaces.")
    return ("Bearer " + key).encode("ascii")


class World:
    def __init__(self, args):
        command = [args.engine, "--admin-stdio", "--world-dir", args.world_dir, "--bind", args.bind,
                   "--port", str(args.port), "--max-players", str(args.max_players)]
        if args.project:
            command.append(args.project)
        self.lock = threading.Lock()
        self.process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        try:
            ready = self.read()
            if not ready.get("ok"):
                raise ValueError(ready.get("error", "Cannot open world."))
            self.port = ready["port"]
        except BaseException:
            self.close()
            raise

    def read(self):
        line = self.process.stdout.readline(8 * 1024 * 1024)
        if not line.endswith(b"\n"):
            raise OSError("The world control channel closed.")
        return json.loads(line)

    def request(self, obj):
        payload = json.dumps(obj, allow_nan=False, ensure_ascii=False).encode() + b"\n"
        if len(payload) > 65536:
            raise ValueError("Request too long.")
        if not self.lock.acquire(timeout=15):
            raise TimeoutError("The world is busy.")
        try:
            self.process.stdin.write(payload)
            self.process.stdin.flush()
            return self.read()
        finally:
            self.lock.release()

    def close(self):
        if self.process.poll() is None:
            self.process.terminate()
            self.process.wait()
        self.process.stdin.close()
        self.process.stdout.close()


class Dashboard(ThreadingHTTPServer):
    daemon_threads = True
    request_queue_size = 16

    def get_request(self):
        peer, addr = super().get_request()
        peer.settimeout(10)
        return peer, addr

    def allowed(self, host):
        now = time.monotonic()
        with self.guard:
            self.attempts = {k: v for k, v in self.attempts.items() if v[0] > now}
            return self.attempts.get(host, (0, 0))[1] < 12

    def deny(self, host):
        with self.guard:
            deadline, count = self.attempts.get(host, (time.monotonic() + 60, 0))
            self.attempts[host] = (deadline, count + 1)


class Request(BaseHTTPRequestHandler):
    server_version = "RPGMakeTSServer"
    sys_version = ""

    def log_message(self, *args):
        # Never record request URLs or authentication headers.
        pass

    def reply(self, code, data, content_type="application/json; charset=utf-8"):
        if not isinstance(data, bytes):
            data = json.dumps(data, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Security-Policy", "default-src 'self'; frame-ancestors 'none'; "
                         "base-uri 'none'; object-src 'none'; form-action 'self'")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.end_headers()
        self.wfile.write(data)

    def fail(self, code, error):
        self.reply(code, {"ok": False, "error": error})

    def authorize(self):
        host = self.client_address[0]
        if not self.server.allowed(host):
            self.fail(429, "Too many failed sign-ins. Try again in a minute.")
            return False
        value = self.headers.get("Authorization", "").encode("latin-1")
        if not hmac.compare_digest(value, self.server.key):
            self.server.deny(host)
            self.fail(401, "Enter the server's admin key.")
            return False
        return True

    def api(self, obj):
        try:
            result = self.server.world.request(obj)
        except (ValueError, RecursionError):
            return self.fail(400, "Invalid request.")
        except OSError:
            return self.fail(503, "The world process is unavailable or busy.")
        self.reply(200 if result.get("ok") else 400, result)

    def do_GET(self):
        if self.path in FILES:
            filename, mime = FILES[self.path]
            return self.reply(200, self.server.assets[filename], mime)
        if self.path != "/api/status":
            return self.fail(404, "Not found.")
        if self.authorize():
            self.api({"action": "status"})

    def do_POST(self):
        if self.path != "/api/action":
            return self.fail(404, "Not found.")
        if not self.authorize():
            return
        if self.headers.get_content_type() != "application/json" or "Transfer-Encoding" in self.headers:
            return self.fail(415, "Send a JSON object with a content length.")
        try:
            size = int(self.headers.get("Content-Length", "0"))
            if not 1 <= size <= 65535:
                return self.fail(413, "Invalid message size.")
            obj = json.loads(self.rfile.read(size))
            if not isinstance(obj, dict) or not isinstance(obj.get("action"), str):
                raise ValueError()
        except (ValueError, RecursionError):
            return self.fail(400, "Invalid action.")
        self.api(obj)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", nargs="?", type=Path, help="Game.rpgw (defaults to The Willow Vale)")
    parser.add_argument("--engine", type=Path, default=DEFAULT_ENGINE, help="RPGMakeTSServer executable")
    parser.add_argument("--world-dir", type=Path, default=Path.home() / ".local/share/rpg-make-ts/world")
    parser.add_argument("--bind", default="127.0.0.1", help="Game listen IP")
    parser.add_argument("--port", type=int, default=42770)
    parser.add_argument("--max-players", type=int, default=64)
    parser.add_argument("--panel-bind", default="127.0.0.1", choices=("127.0.0.1", "0.0.0.0"),
                        help="Use 0.0.0.0 only inside a private container with loopback port publishing")
    parser.add_argument("--panel-port", type=int, default=8088)
    parser.add_argument("--open-browser", action="store_true", help="Open the local dashboard after startup")
    args = parser.parse_args()
    os.umask(0o077)
    args.world_dir.mkdir(parents=True, exist_ok=True)
    key_file = args.world_dir / "admin.token"
    stopping = threading.Event()
    for sig in (signal.SIGTERM, signal.SIGINT):
        signal.signal(sig, lambda *_: stopping.set())
    with Dashboard((args.panel_bind, args.panel_port), Request) as dashboard:
        dashboard.timeout = 0.25
        dashboard.guard = threading.Lock()
        dashboard.attempts = {}
        dashboard.assets = {name: (WEB / name).read_bytes() for name, _ in FILES.values()}
        dashboard.key = admin_key(key_file)
        dashboard.world = World(args)
        try:
            print(f"RPG Make TS Server ready on {args.bind}:{dashboard.world.port}", flush=True)
            print(f"Dashboard http://127.0.0.1:{dashboard.server_port}/", flush=True)
            print(f"Admin key file {key_file.resolve()}", flush=True)
            if args.open_browser:
                import webbrowser
                if sys.platform == "darwin":
                    subprocess.run(["open", "-R", key_file], check=False)
                webbrowser.open(f"http://127.0.0.1:{dashboard.server_port}/")
            while not stopping.is_set():
                if dashboard.world.process.poll() is not None:
                    raise OSError("The world process exited unexpectedly.")
                dashboard.handle_request()
        finally:
            dashboard.world.close()


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, OverflowError) as exc:
        sys.exit(str(exc))
