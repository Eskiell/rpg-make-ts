#!/usr/bin/env python3
"""Exercise registration, login and single-use world tickets with an exported game."""

import argparse
import asyncio
import json
import os
import re
import secrets
import subprocess
import sys
from contextlib import asynccontextmanager
from http.client import HTTPConnection
from pathlib import Path
from tempfile import TemporaryDirectory

from server_admin import Player, check, read, send


PANEL = Path(__file__).resolve().parents[1] / "server" / "panel.py"


def export(editor, folder):
    subprocess.run([editor, "--export-game", folder], check=True, timeout=60,
                   env={**os.environ, "QT_QPA_PLATFORM": "offscreen"})
    game = folder / "Game.rpgw"
    data = json.loads(game.read_bytes())
    data["distribution"] = {
        "online": True, "platform": "", "includeServer": True,
        "host": "127.0.0.1", "port": 42770, "accountUrl": "http://127.0.0.1:8089",
    }
    game.write_text(json.dumps(data), encoding="utf-8")
    return game


def request(port, path, body=None, *, admin=None, expected=200):
    headers = {"Content-Type": "application/json"}
    if admin:
        headers["Authorization"] = "Bearer " + admin
    client = HTTPConnection("127.0.0.1", port, timeout=10)
    try:
        if body is None:
            client.request("GET", path, headers=headers)
        else:
            client.request("POST", path, json.dumps(body), headers)
        response = client.getresponse()
        data = response.read()
        check(response.status == expected, f"Unexpected HTTP {response.status} for {path}")
        check(response.getheader("Cache-Control") == "no-store", "Missing no-store policy")
        if path == "/register" and expected == 200:
            check(response.headers.get_content_type() == "text/html" and data,
                  "Expected a registration page")
            return
        result = json.loads(data)
        check(result.get("ok") is (expected == 200), f"Unexpected result from {path}")
        if expected != 200:
            check(result.get("error") and "key" not in result and "account" not in result,
                  f"Unexpected failure response from {path}")
        return result
    finally:
        client.close()


def check_logs(data, private):
    check(all(value.encode() not in data for value in private), "Login credentials appeared in logs")


@asynccontextmanager
async def launch(engine, game, world, private):
    env = os.environ.copy()
    env.pop("RPG_DATABASE_URL", None)
    process = await asyncio.create_subprocess_exec(
        sys.executable, PANEL, "--engine", engine, "--world-dir", world, "--bind", "127.0.0.1",
        "--port", "0", "--panel-port", "0", "--account-port", "0", game,
        stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE, env=env)
    try:
        lines = [await asyncio.wait_for(process.stdout.readline(), 20) for _ in range(4)]
        if not lines[-1]:
            error = await asyncio.wait_for(process.stderr.read(), 5)
            check_logs(error, private)
            raise AssertionError("Account service failed to start: " + error.decode(errors="replace"))
        panel = re.fullmatch(rb"Dashboard http://127\.0\.0\.1:(\d+)/", lines[1].strip())
        accounts = re.fullmatch(rb"Accounts http://127\.0\.0\.1:(\d+)/register", lines[3].strip())
        check(panel and accounts, "Missing dashboard or account service address")
        admin = (world / "admin.token").read_text(encoding="ascii").strip()
        private.add(admin)
        check_logs(b"".join(lines), private)
        status = request(int(panel[1]), "/api/status", admin=admin)
        yield int(panel[1]), int(accounts[1]), status["port"], admin
        status = request(int(panel[1]), "/api/status", admin=admin)
        check(status["logs"] and not status["players"], "Missing activity log or player still connected")
        check_logs(json.dumps(status).encode(), private)
    finally:
        if process.returncode is None:
            process.terminate()
        try:
            out, err = await asyncio.wait_for(process.communicate(), 15)
        except asyncio.TimeoutError:
            process.kill()
            await process.wait()
            raise
        check_logs(out + err, private)
    check(process.returncode == 0, "Account service did not shut down cleanly")


async def join(port, name, key, *, reject=False):
    reader, writer = await asyncio.open_connection("127.0.0.1", port, limit=1024 * 1024)
    try:
        player = Player(reader, writer)
        hello = await player.expect("hello")
        await send(writer, type="join", protocol=hello["protocol"], game=hello["game"],
                   name=name, graphic=1, key=key)
        result = await read(reader)
        if reject:
            check(result["type"] == "end" and "sign in" in result["reason"].lower(),
                  "World did not reject an invalid ticket")
            return
        check(result["type"] == "joined", "World rejected the account ticket")
        await player.expect("frame")
        await send(writer, type="leave")
        await player.expect("end")
    finally:
        writer.close()
        await writer.wait_closed()


async def run(args, root):
    game = export(args.editor.resolve(), root / "game")
    credentials = {"name": "Ada", "password": secrets.token_hex(12)}
    private = {credentials["password"]}
    for first in (True, False):
        async with launch(args.server.resolve(), game, root / "world", private) as ports:
            panel, accounts, world, admin = ports
            if first:
                request(accounts, "/register")
                request(accounts, "/api/status", expected=404)
                request(panel, "/api/login", credentials, admin=admin, expected=404)
                for length in (11, 129):
                    request(accounts, "/api/register", {**credentials, "password": "x" * length}, expected=400)
                request(accounts, "/api/register", credentials)
                request(accounts, "/api/register", credentials, expected=409)
                wrong, plain = secrets.token_hex(12), secrets.token_hex(32)
                private.update((wrong, plain))
                request(accounts, "/api/login", {**credentials, "password": wrong}, expected=401)
                request(panel, "/api/action", {"channel": "accounts", "action": "lookup", "name": "Ada"},
                        admin=admin, expected=400)
                await join(world, "Ada", plain, reject=True)
            response = request(accounts, "/api/login", credentials)
            ticket = response.get("key", "")
            check(response["name"] == "Ada" and re.fullmatch(r"[0-9a-f]{64}", ticket) and ticket not in private,
                  "Expected a fresh ticket for the registered character")
            private.add(ticket)
            await join(world, "Ada", ticket)
            await join(world, "Ada", ticket, reject=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("server", type=Path)
    parser.add_argument("editor", type=Path)
    with TemporaryDirectory() as directory:
        asyncio.run(run(parser.parse_args(), Path(directory)))
    print("Account registration and world ticket test passed.")
