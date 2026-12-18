#!/usr/bin/env python3
"""Run the sample server and administer two disposable players over local pipes."""

import argparse
import asyncio
import json
import os
import secrets
from contextlib import asynccontextmanager
from pathlib import Path
from tempfile import TemporaryDirectory


def check(condition, message):
    if not condition:
        raise AssertionError(message)


async def send(writer, **data):
    writer.write(json.dumps(data).encode() + b"\n")
    await writer.drain()


async def read(reader):
    line = await asyncio.wait_for(reader.readline(), 30)
    check(line, "Server closed its stream unexpectedly")
    return json.loads(line)


class Player:
    def __init__(self, reader, writer):
        self.reader, self.writer = reader, writer

    async def expect(self, kind):
        while True:
            packet = await read(self.reader)
            if packet["type"] == kind:
                return packet
            check(packet["type"] != "end", packet.get("reason", "Unexpected disconnect"))

    async def press(self, key):
        await send(self.writer, type="input", pressed=[key], held=[])


class Server:
    def __init__(self, process, port, keys):
        self.process, self.port, self.keys = process, port, keys
        self.writers = []

    async def command(self, action, reject=False, **fields):
        await send(self.process.stdin, action=action, **fields)
        reply = await read(self.process.stdout)
        check(reply["ok"] == (not reject), f"{action} failed its expectation: {reply.get('error')}")
        if reject:
            check(reply.get("error"), f"Missing reason for rejecting {action}")
        return reply

    async def join(self, name, banned=False):
        reader, writer = await asyncio.open_connection("127.0.0.1", self.port, limit=1024 * 1024)
        self.writers.append(writer)
        player = Player(reader, writer)
        hello = await player.expect("hello")
        await send(writer, type="join", protocol=hello["protocol"], game=hello["game"],
                   name=name, graphic=1, key=self.keys[name])
        result = await read(reader)
        check(result["type"] == ("end" if banned else "joined"), f"Unexpected login result for {name}")
        if not banned:
            await player.expect("frame")
        return player

    async def wait(self, condition, description):
        deadline = asyncio.get_running_loop().time() + 8
        while True:
            state = await self.command("status")
            if condition(state):
                return state
            check(asyncio.get_running_loop().time() < deadline, f"Timeout waiting for {description}")
            await asyncio.sleep(0.05)


@asynccontextmanager
async def launch(args, world, keys):
    env = os.environ.copy()
    if not args.postgres:
        env.pop("RPG_DATABASE_URL", None)
    process = await asyncio.create_subprocess_exec(
        args.executable.resolve(), "--admin-stdio", "--bind", "127.0.0.1", "--port", "0",
        "--world-dir", world, stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
        env=env, limit=4 * 1024 * 1024)
    try:
        ready = await read(process.stdout)
        check(ready["ok"] and ready["port"] > 0, "Server did not open a local game port")
        server = Server(process, ready["port"], keys)
        state = await server.command("status")
        check(state["running"] and not state["players"], "Expected a fresh server")
        check(state["backend"] == ("PostgreSQL" if args.postgres else "JSON"), "Wrong storage backend")
        try:
            yield server
        finally:
            for writer in server.writers:
                writer.close()
    finally:
        process.stdin.close()
        try:
            await asyncio.wait_for(process.wait(), 15)
        except asyncio.TimeoutError:
            process.kill()
            await process.wait()
            raise
    check(process.returncode == 0, "Server failed to exit cleanly")


def ada(state):
    return next(p for p in state["players"] if p["name"] == "Ada")


async def moderation(server, first, second):
    await send(first.writer, type="ping")
    probe = (await first.expect("pong"))["probe"]
    await send(first.writer, type="echo", probe=probe)
    state = await server.wait(lambda s: ada(s)["latency"] is not None, "round-trip sample")
    check(ada(state)["latency"] >= 0 and state["cpu"] >= 0 and state["memory"] > 0,
          "Invalid performance metrics")
    await server.command("mute", name="Ben")
    await send(second.writer, type="chat", text="Muted message")
    check("muted" in (await second.expect("chat"))["text"].lower(), "Missing mute notice")
    await server.command("console", command="broadcast Welcome")
    for player in (first, second):
        chat = await player.expect("chat")
        check(chat["name"] == "Server" and chat["text"] == "Welcome", "Missed broadcast or leaked chat")
    await server.command("unmute", name="Ben")
    await send(second.writer, type="chat", text="Ready")
    check((await first.expect("chat"))["text"] == "Ready", "Unmute did not restore chat")
    await server.command("kick", name="Ben")
    await second.expect("end")
    second = await server.join("Ben")
    await server.command("ban", name="Ben")
    await second.expect("end")
    await server.join("Ben", banned=True)


async def gameplay(server, player):
    await server.command("edit", name="Ada", hp=42, gold=20, xp=7, items={"1": 3})
    await server.command("edit", reject=True, name="Ada", hp=0)
    await server.command("edit", reject=True, name="Ada", gold=90, items={"1": 9, "99999": 1})
    await server.command("teleport", reject=True, name="Ada", map=3, x=9, y=9)
    hero = ada(await server.command("status"))
    check((hero["hp"], hero["gold"], hero["xp"], hero["items"]["1"], hero["map"])
          == (42, 20, 7, 3, 1), "Invalid action changed the character")

    await server.command("rates", xp=2, gold=3, drop=10, respawn=1)
    await server.command("rates", reject=True, xp=-1, gold=1, drop=1, respawn=0)
    await server.command("teleport", name="Ada", map=3, x=8, y=9)
    await server.wait(lambda s: ada(s)["map"] == 3 and ada(s)["editable"], "arrival on Pinewood Trail")
    await player.press("right")
    battle = await server.wait(lambda s: s["battles"], "slime encounter")
    check(battle["battles"][0]["fighters"] == ["Ada"], "Wrong battle participants")
    await server.command("edit", reject=True, name="Ada", hp=50)
    await server.command("teleport", reject=True, name="Ada", map=1, x=12, y=12)
    for hp in (20, 8):
        await player.press("return")
        await server.wait(lambda s: s["battles"] and s["battles"][0]["hp"] == hp, f"{hp} enemy HP")
    await player.press("return")
    await server.wait(lambda s: not s["battles"], "victory")
    await player.press("return")
    state = await server.wait(lambda s: ada(s)["editable"], "closing the victory notice")
    check_rewards(state)


def check_rewards(state):
    hero = ada(state)
    check((hero["hp"], hero["gold"], hero["xp"], hero["items"]["1"]) == (32, 56, 71, 4),
          "Wrong character stats or loot")
    check((hero["map"], hero["x"], hero["y"]) == (3, 8, 9), "Wrong saved position")
    check(state["rates"] == {"xp": 2, "gold": 3, "drop": 10, "respawn": 1}, "Wrong world rates")


async def run(args, world):
    keys = {name: secrets.token_hex(32) for name in ("Ada", "Ben")}
    async with launch(args, world, keys) as server:
        first, second = await server.join("Ada"), await server.join("Ben")
        await server.wait(lambda s: len(s["players"]) == 2 and all(p["editable"] for p in s["players"]),
                          "two editable characters")
        await moderation(server, first, second)
        await gameplay(server, first)
        await server.command("save")
        await server.command("backup")
        state = await server.command("status")
        check(state["logs"] and state["backups"][0]["size"] > 0, "Missing log or backup")
        name = state["backups"][0]["name"]
        await server.command("restore", reject=True, name=name)
        await server.command("edit", name="Ada", gold=0)
        await server.command("unban", name="Ben")
        await server.command("rates", xp=1, gold=1, drop=1, respawn=0)
        await server.command("stop")
        check(not (await server.command("status"))["running"], "Server is still accepting players")
        await server.command("restore", name=name)
        await server.command("start")
        state = await server.command("status")
        server.port = state["port"]
        await server.join("Ada")
        check_rewards(await server.command("status"))

    # Restart the process with the same character keys. The cooldown also runs while offline.
    await asyncio.sleep(1.1)
    async with launch(args, world, keys) as server:
        await server.join("Ben", banned=True)
        await server.command("unban", name="Ben")
        await server.join("Ben")
        first = await server.join("Ada")
        state = await server.wait(lambda s: ada(s)["editable"], "restored character")
        check_rewards(state)
        await first.press("right")
        await server.wait(lambda s: s["battles"], "respawning the slime after restart")
        print(f"Server administration passed with {state['backend']} storage.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--postgres", action="store_true",
                        help="Use a disposable PostgreSQL database supplied via RPG_DATABASE_URL.")
    options = parser.parse_args()
    if options.postgres and not os.environ.get("RPG_DATABASE_URL"):
        parser.error("--postgres requires RPG_DATABASE_URL for an isolated test database")
    with TemporaryDirectory() as folder:
        asyncio.run(run(options, folder))
