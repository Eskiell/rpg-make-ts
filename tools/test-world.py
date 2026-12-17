#!/usr/bin/env python3
"""Exercise the built server with the sample game and disposable loopback players."""

import argparse
import asyncio
import json
import re
import secrets
from pathlib import Path
from tempfile import TemporaryDirectory


async def send(writer, **packet):
    writer.write(json.dumps(packet).encode() + b"\n")
    await writer.drain()


async def receive(reader, *kinds, matches=lambda packet: True):
    while True:
        line = await reader.readline()
        if not line:
            raise RuntimeError(f"Server closed the connection while waiting for {' or '.join(kinds)}")
        packet = json.loads(line)
        if packet["type"] == "end":
            raise RuntimeError(packet["reason"])
        if packet["type"] in kinds and matches(packet):
            return packet


async def join(port, name, names, writers, leader_ready):
    if name != names[0]:
        await leader_ready.wait()
    reader, writer = await asyncio.open_connection("127.0.0.1", port, limit=1024 * 1024)
    writers.append(writer)
    hello = await receive(reader, "hello")
    await send(writer, type="join", protocol=hello["protocol"], game=hello["game"],
               name=name, graphic=2 if name == names[0] else 1, key=secrets.token_hex(32))
    await receive(reader, "joined")
    leader_ready.set()
    roster = set(names) - {name}
    ready = False
    frame = None
    while not ready or frame is None:
        packet = await receive(reader, "status", "frame")
        if packet["type"] == "frame":
            labels = {row[5] for row in packet["draws"] if row[0] == "text"}
            if roster <= labels:
                frame = packet
        elif packet["count"] == len(names):
            if sorted(packet["players"]) != sorted(roster):
                raise RuntimeError(f"Wrong map roster for {name}")
            ready = True
    return reader, writer, frame


def position(frame):
    # The sample's starting map has no NPC with the lead player's graphic.
    rows = frame["draws"]
    camera = next(row for row in rows if row[0] == "map")
    lead = next(row for row in rows if row[:2] == ["sprite", 2])
    return camera[1], camera[2] + lead[2], camera[3] + lead[3]


async def exercise(port, names, writers):
    leader_ready = asyncio.Event()
    peers = await asyncio.gather(*(join(port, name, names, writers, leader_ready) for name in names))
    _, leader, frame = peers[0]
    map_id, x, y = position(frame)
    await send(leader, type="chat", text="Ready")
    expected = {}
    for name, (reader, _, initial) in zip(names, peers):
        # The player's own sprite is last in the sample game's character pass.
        camera = next(row for row in initial["draws"] if row[0] == "map")
        own = next(row for row in reversed(initial["draws"]) if row[0] == "sprite")
        expected[name] = (map_id, (camera[2] + own[2]) // 32, (camera[3] + own[3]) // 32)
        if position(initial) != (map_id, x, y):
            raise RuntimeError("Players disagree about the starting position")
        chat = await receive(reader, "chat")
        if chat["name"] != names[0] or chat["text"] != "Ready":
            raise RuntimeError("Map chat did not match the sender and message")

    # One-shot input is intentionally ignored during the map's entry transition.
    camera = next(row for row in frame["draws"] if row[0] == "map")
    if camera[12] != "instant":
        await asyncio.sleep(camera[13] / 1000 + 0.1)
    await send(leader, type="input", pressed=["right"], held=[])
    target = (map_id, x + 32, y)
    await asyncio.gather(*(receive(reader, "frame", matches=lambda f: position(f) == target)
                           for reader, _, _ in peers))
    expected[names[0]] = (map_id, x // 32 + 1, y // 32)
    return expected


async def smoke_test(args, world):
    names = [f"Smoke{i}" for i in range(args.players)]
    command = [args.executable.resolve(), "--server", "--bind", "127.0.0.1", "--port", "0",
               "--max-players", str(args.players), "--world-dir", world]
    if args.project:
        command.append(args.project.resolve())
    writers = []
    server = await asyncio.create_subprocess_exec(*command, stdout=asyncio.subprocess.PIPE)
    try:
        line = await asyncio.wait_for(server.stdout.readline(), 60)
        ready = re.fullmatch(rb"RPG Make TS server ready on 127\.0\.0\.1:(\d+)", line.strip())
        if not ready:
            raise RuntimeError(f"Server did not report a loopback port: {line!r}")
        target = await asyncio.wait_for(exercise(int(ready[1]), names, writers), 30)
    finally:
        # Keep sockets open until the server flushes connected characters on SIGTERM.
        if server.returncode is None:
            server.terminate()
        await asyncio.wait_for(server.wait(), 30)
        for writer in writers:
            writer.close()
        await asyncio.gather(*(writer.wait_closed() for writer in writers), return_exceptions=True)
    if server.returncode != 0:
        raise RuntimeError(f"Server exited with status {server.returncode}")
    if not json.loads((world / "world.json").read_bytes()).get("world"):
        raise RuntimeError("Missing saved world identifier")
    records = [json.loads(p.read_bytes()) for p in world.glob("*.json") if p.name != "world.json"]
    if sorted(record["name"] for record in records) != sorted(names):
        raise RuntimeError("Missing or duplicate character saves")
    for record in records:
        save = record["save"]
        moved = record["name"] == names[0]
        expected = target[record["name"]]
        if (save["map"], save["x"], save["y"]) != expected or save["steps"] != int(moved):
            raise RuntimeError(f"Wrong saved position or step count for {record['name']}")
    print(f"Passed with {len(names)} players: roster, map chat, movement, frames and shutdown saves.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path, help="Built editor or exported sample game executable")
    parser.add_argument("players", nargs="?", default=32, type=int)
    parser.add_argument("--project", type=Path, help="Sample .rpgw file for the editor executable")
    options = parser.parse_args()
    if not 1 <= options.players <= 256:
        parser.error("players must be between 1 and 256")
    with TemporaryDirectory() as folder:
        asyncio.run(smoke_test(options, Path(folder)))
