#!/usr/bin/env python3
"""Exercise the HTTP dashboard and its real game server in a private temporary world."""

import argparse
import asyncio
import json
import os
import re
import sys
from http.client import HTTPConnection
from pathlib import Path
from tempfile import TemporaryDirectory


PANEL = Path(__file__).resolve().parents[1] / "server" / "panel.py"


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def exercise(port, world):
    token = world / "admin.token"
    key = token.read_text(encoding="ascii").strip()
    check(len(key) >= 32 and not token.stat().st_mode & 0o077, "Expected a private admin key")

    def request(path, expected=200, *, auth=key, body=None, mime="application/json"):
        headers = {"Content-Type": mime}
        if auth:
            headers["Authorization"] = "Bearer " + auth
        connection = HTTPConnection("127.0.0.1", port, timeout=10)
        try:
            connection.request("GET" if body is None else "POST", path, body, headers)
            reply = connection.getresponse()
            data = reply.read()
            check(reply.status == expected, f"{path} returned HTTP {reply.status}, expected {expected}")
            check(key.encode() not in data, "Response disclosed the admin key")
            check(reply.getheader("Cache-Control") == "no-store", "Missing no-store policy")
            content_type = reply.headers.get_content_type()
            if content_type != "application/json":
                return content_type, data
            result = json.loads(data)
            check(result["ok"] == (expected == 200), f"Inconsistent response from {path}")
            if expected != 200:
                check(result.get("error"), f"Missing error for {path}")
            return result
        finally:
            connection.close()

    def action(command_name, expected=200, **fields):
        return request("/api/action", expected, body=json.dumps({"action": command_name, **fields}))

    for filename, mime in (("index.html", "text/html"), ("style.css", "text/css"),
                           ("app.js", "text/javascript"), ("mark.svg", "image/svg+xml"),
                           ("vale.svg", "image/svg+xml")):
        path = "/" if filename == "index.html" else "/" + filename
        asset = request(path, auth=None)
        check(asset == (mime, (PANEL.parent / "web" / filename).read_bytes()), f"Invalid asset {path}")
    request("/admin.token", 404, auth=None)
    request("/api/status", 401, auth=None)
    request("/api/status", 401, auth="wrong-key")
    request("/api/action", 401, auth=None, body='{"action":"stop"}')
    request("/api/action", 415, body='{"action":"stop"}', mime="text/plain")
    request("/api/action", 413, body=b" " * 65536)
    for payload in ("{", "[]", "{}", '{"action":1}'):
        request("/api/action", 400, body=payload)
    action("unknown", 400)
    state = request("/api/status")
    check(state["running"] and state["port"] > 0 and not state["players"], "Expected a fresh world")
    check(state["backend"] == "JSON" and state["maps"], "Missing local sample world")
    check(action("console", command="status")["message"], "Missing console response")

    rates = {"xp": 1.5, "gold": 2, "drop": 3, "respawn": 20}
    action("rates", **rates)
    action("save")
    action("backup")
    saved = request("/api/status")
    check(saved["logs"] and saved["backups"][0]["size"] > 0, "Missing log or backup")
    backup = saved["backups"][0]["name"]
    action("restore", 400, name=backup)
    action("rates", xp=1, gold=1, drop=1, respawn=0)
    action("stop")
    stopped = request("/api/status")
    check(not stopped["running"] and stopped["rates"] != rates, "World did not stop with new rates")
    action("restore", name=backup)
    action("start")
    restored = request("/api/status")
    check(restored["running"] and restored["rates"] == rates, "Failed to restart the restored world")


async def run(engine, world):
    env = os.environ.copy()
    env.pop("RPG_DATABASE_URL", None)
    process = await asyncio.create_subprocess_exec(
        sys.executable, PANEL, "--engine", engine.resolve(), "--world-dir", world,
        "--bind", "127.0.0.1", "--port", "0", "--panel-port", "0",
        stdout=asyncio.subprocess.PIPE, env=env)
    try:
        await asyncio.wait_for(process.stdout.readline(), 20)
        line = await asyncio.wait_for(process.stdout.readline(), 5)
        match = re.fullmatch(rb"Dashboard http://127\.0\.0\.1:(\d+)/", line.strip())
        check(match, "Dashboard did not announce its local URL")
        await asyncio.to_thread(exercise, int(match[1]), world)
    finally:
        if process.returncode is None:
            process.terminate()
        try:
            await asyncio.wait_for(process.wait(), 15)
        except asyncio.TimeoutError:
            process.kill()
            await process.wait()
            raise
    check(process.returncode == 0, "Dashboard did not shut down cleanly")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    with TemporaryDirectory() as folder:
        asyncio.run(run(args.executable, Path(folder)))
    print("Dashboard HTTP test passed.")
