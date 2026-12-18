#!/usr/bin/env python3
"""Supervise one isolated loopback playtest. No personal accounts or ports."""
import argparse
import contextlib
import fcntl
import getpass
import http.client
import json
import os
from pathlib import Path
import secrets
import select
import signal
import socket
import ssl
import subprocess
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
CLIENT = HERE.parent / "build/P3.10/hearth"
SIZES = {"two": 2, "three": 3, "four": 4}
NAMES = ["Maple", "Cedar", "Birch", "Pine"]


class Denied(Exception):
    pass


def stop(child):
    if child and child.poll() is None:
        child.terminate()
        try:
            child.wait(4)
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()


class Table:
    def __init__(self, folder):
        self.folder = folder
        self.provider=None
        self.port = 0
        self.server = None
        self.windows = []
        self.lock = threading.RLock()

    def start(self):
        with self.lock:
            stop(self.server)
            self.server = subprocess.Popen(
                [sys.executable, HERE / "server.py", self.folder, str(self.port)],
                stdout=subprocess.PIPE, stdin=subprocess.DEVNULL, text=True)
            if not select.select([self.server.stdout], [], [], 15)[0]:
                raise RuntimeError("Timed out starting the local server.")
            line = self.server.stdout.readline().strip()
            if not line.isdecimal() or not 1 <= int(line) <= 65535:
                raise RuntimeError("Local server failed to start.")
            self.port = int(line)
            self.cert = self.folder / "cert.pem"
            self.context = ssl.create_default_context(cafile=str(self.cert))

    def call(self, op, **args):
        with self.lock:
            conn = http.client.HTTPSConnection("127.0.0.1", self.port,
                                               context=self.context, timeout=6)
            try:
                conn.request("POST", "/", json.dumps(dict(v=2, op=op, **args)),
                             {"Content-Type": "application/json"})
                reply = conn.getresponse()
                if reply.status != 200:
                    raise RuntimeError(f"Server returned HTTP {reply.status}.")
                obj = json.load(reply)
            finally:
                conn.close()
        if "error" in obj:
            raise Denied(obj["error"])
        return obj

    def authenticate(self, name, password, register=False):
        if register:
            secret = (self.folder / "register").read_text().strip()
            return self.call("register", name=name, password=password, invite=secret)["token"]
        return self.call("login", name=name, password=password)["token"]

    def open_window(self, name, token, room):
        seat = dict(name=name, token=token, room=room, cert=str(self.cert), port=self.port,
                    options=str(self.folder / (name + ".preferences")))
        child = subprocess.Popen([CLIENT, "--seat"], stdin=subprocess.PIPE, text=True)
        self.windows.append((child, token))
        with child.stdin:
            child.stdin.write(json.dumps(seat) + "\n")

    def automatic(self, size, rules=None, house=None):
        # A random local password per test user, held outside the source tree.
        seats = []
        for name in NAMES[:size]:
            saved = self.folder / (name + ".password")
            if saved.exists():
                password = saved.read_text()
                try:
                    token = self.authenticate(name, password)
                except Denied:
                    # Recover an interruption between saving and registering.
                    token = self.authenticate(name, password, True)
            else:
                password = secrets.token_urlsafe(32)
                with saved.open("x") as stream:
                    stream.write(password)
                token = self.authenticate(name, password, True)
            seats.append((name, token))
        host = seats[0][1]
        rooms = self.call("lobby", token=host)["rooms"]
        room = (self.call("view", token=host, room=rooms[0]["room"]) if rooms
                else self.call("create", token=host, capacity=max(2,size), **(house or {})))
        if house and any(room.get('casual',{}).get(k)!=v for k,v in house.items()):
            raise RuntimeError("Saved house settings differ. Use --reset to archive this table.")
        for name, token in seats[1:]:
            if name not in [s["name"] for s in room["seats"]]:
                self.call("join", token=token, invite=room["invite"])
        if rules:
            from engine import Provider
            self.provider=Provider(self.folder,room["room"],size,*rules)
        for name, token in seats:
            self.open_window(name, token, room["room"])

    def lobby(self):
        print("Private manual table • use disposable passwords for local play.")
        while True:
            action = input("[R]egister, [S]ign in or [Q]uit lobby > ").lower().strip()
            if action == "q":
                return
            if action not in ("r", "s"):
                continue
            name = input("Name > ").strip()
            try:
                token = self.authenticate(name, getpass.getpass("Password > "), action == "r")
            except Denied as e:
                print(e)
                continue
            while True:
                rooms = self.call("lobby", token=token)["rooms"]
                for i, item in enumerate(rooms, 1):
                    print(f"{i}. {', '.join(item['names'])} ({len(item['names'])}/{item['capacity']})")
                cmd = input("Room number, [C]reate, [J]oin with invite, [B]ack > ").lower().strip()
                try:
                    if cmd == "b":
                        self.call("logout", token=token)
                        break
                    if cmd == "c":
                        cap = input("Seats [2/3/4] > ").strip()
                        if cap not in ("2", "3", "4"):
                            continue
                        room = self.call("create", token=token, capacity=int(cap))
                    elif cmd == "j":
                        room = self.call("join", token=token, invite=getpass.getpass("Invite > ").strip())
                    elif cmd.isdecimal() and 1 <= int(cmd) <= len(rooms):
                        room = self.call("view", token=token, room=rooms[int(cmd)-1]["room"])
                    else:
                        continue
                except Denied as e:
                    print(e)
                    continue
                if "invite" in room:
                    print("Private invite (share only with intended players)", room["invite"])
                self.open_window(name, token, room["room"])
                break

    def wait(self):
        failed = False
        while self.windows:
            for child, token in self.windows.copy():
                if child.poll() is not None:
                    self.windows.remove((child, token))
                    failed |= bool(child.returncode)
                    with contextlib.suppress(Denied, OSError, http.client.HTTPException):
                        self.call("logout", token=token)
            time.sleep(.2)
        if failed:
            raise RuntimeError("A client exited unsuccessfully. Relaunch to reclaim the seat.")


def supervise(table, control, closing):
    while not closing.is_set():
        if not select.select([control], [], [], .2)[0]:
            continue
        conn, _ = control.accept()
        with conn, contextlib.suppress(OSError):
            conn.settimeout(2)
            if conn.recv(32) == b"restart\n":
                try:
                    table.start()
                except (OSError, RuntimeError) as e:
                    conn.sendall(str(e).encode())
                else:
                    conn.sendall(b"ok")


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    for mode in [*SIZES, "lobby"]:
        modes.add_argument("--" + mode, dest="mode", action="store_const", const=mode)
    parser.set_defaults(mode="three")
    parser.add_argument("--tabletop",action="store_true",help="Direct-play creature practice with a varied 60-card deck")
    parser.add_argument("--priority",action="store_true",help="Fresh shuffled game with priority controls (same rules as --tabletop)")
    parser.add_argument("--scenario",action="store_true",help="Start a fresh solo Commander game")
    parser.add_argument("--casual",action="store_true")
    parser.add_argument("--life",type=int,choices=range(1,100),metavar="1-99")
    parser.add_argument("--hand",type=int,choices=range(1,11),metavar="1-10")
    parser.add_argument("--commander",action="store_true")
    parser.add_argument("--constructed",action="store_true")
    parser.add_argument("--quick",action="store_true")
    parser.add_argument("--humans",action="store_true")
    commands = parser.add_mutually_exclusive_group()
    commands.add_argument("--rewind",action="store_true",help="Start another fresh game")
    commands.add_argument("--restart", action="store_true", help="restart only the running server")
    commands.add_argument("--reset", action="store_true", help="archive this mode's data and start fresh")
    args = parser.parse_args()
    rules=None
    if not args.casual and (args.life or args.hand):
        parser.error("--life and --hand require --casual")
    if args.rewind and not args.scenario:
        parser.error("--rewind requires --scenario")
    # Older shortcuts now start a normal game, never a prepared position.
    if args.scenario or args.quick:
        args.commander = args.commander or not args.constructed
        args.quick = args.scenario = False
    if args.tabletop or args.priority:
        if (args.tabletop and args.priority) or args.casual or args.commander or args.constructed or args.mode!="three":
            parser.error("Choose --tabletop or --priority, optionally with --humans")
        # Preserve separate archive/lock paths, but never launch the scripted
        # provider fixture from a hands-on playtest, even with --reset.
        args.mode=("priority" if args.priority else "tabletop")+("-humans" if args.humans else "")
        rules=("tabletop",False)
        if not args.restart:
            print("Fresh shuffle • 60 cards • 20 life • no rewards\n"
                  "Check 1  Keep seven. Look for the eighth card marked DRAWN.\n"
                  "Check 2  End turn. Watch the plays in order. Pause, Next and Skip control playback only.\n"
                  "Check 3  Tap a land or attack. Look for UNTAPPED on your next turn.",
                  flush=True)
    elif args.casual:
        if args.commander or args.constructed or args.quick or args.humans or args.mode!="three":
            parser.error("Casual mode uses a separate three-seat manual table")
        house=dict(life=args.life or 40,hand=args.hand or 7)
        args.mode="casual"
        print(f"Casual • manual rules • {house['life']} life • {house['hand']} cards • unanimous public takebacks only",flush=True)
    elif args.commander or args.constructed or args.quick or args.humans:
        if args.constructed and args.commander:
            parser.error("Choose a single format")
        fmt="constructed" if args.constructed else "commander"
        rules=(fmt,args.quick)
        args.mode=fmt+("-quick" if args.quick else "-full")+("-humans" if args.humans else "-bots")
        print("XMage enforced • "+fmt+" • Rat Colony training decks only • no rewards",flush=True)
    os.umask(0o077)
    base = Path(os.getenv("XDG_STATE_HOME") or Path.home()/".local/state").resolve() / "hearth-p2"
    base.mkdir(parents=True, exist_ok=True)
    if base.is_symlink() or base.stat().st_uid != os.getuid() or base.stat().st_mode & 0o077:
        raise RuntimeError(f"{base} must be a private directory owned by this user.")
    address = str(base / (args.mode + ".sock"))
    with socket.socket(socket.AF_UNIX) as control:
        if args.restart:
            control.settimeout(25)
            try:
                control.connect(address)
            except (FileNotFoundError, ConnectionRefusedError):
                raise RuntimeError("No running launcher for this mode. Launch it first.")
            control.sendall(b"restart\n")
            result = control.recv(1024)
            if result != b"ok":
                raise RuntimeError(result.decode() or "Restart failed.")
            print("Server restarted on the same port. Clients can reconnect.")
            return
        if not CLIENT.is_file():
            raise RuntimeError(f"Build {CLIENT} before launching.")
        with (base / (args.mode + ".lock")).open("a") as lock:
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                raise RuntimeError("This playtest is running. Close its windows before relaunching.")
            if Path(address).is_socket():
                Path(address).unlink()
            control.bind(address)
            control.listen(1)
            folder = base / args.mode
            if folder.exists() and (args.mode != "lobby" or args.reset):
                archive = folder.with_name(args.mode + "-" + secrets.token_hex(8))
                folder.rename(archive)
                print("Previous playtest preserved in", archive)
                if not args.reset and not archive.is_symlink():
                    folder.mkdir()
                    for name in NAMES:
                        prefs=archive/(name+".preferences")
                        if prefs.is_file() and not prefs.is_symlink():
                            (folder/prefs.name).write_bytes(prefs.read_bytes())
            folder.mkdir(exist_ok=True)
            if folder.is_symlink() or folder.stat().st_mode & 0o077:
                raise RuntimeError("Playtest storage must be a private directory.")
            table = Table(folder)
            closing = threading.Event()
            worker = threading.Thread(target=supervise, args=(table, control, closing))
            try:
                table.start()
                worker.start()
                print(f"Hearth • local {args.mode} • repeat the launch command with --restart to restart only this server.", flush=True)
                if rules:
                    table.automatic(3 if args.humans else 1,rules)
                elif args.casual:
                    table.automatic(3,house=house)
                elif args.mode == "lobby":
                    with contextlib.suppress(EOFError):
                        table.lobby()
                else:
                    table.automatic(SIZES[args.mode])
                table.wait()
            finally:
                closing.set()
                if worker.is_alive():
                    worker.join()
                for child, _ in table.windows:
                    stop(child)
                if table.provider: table.provider.close()
                stop(table.server)
                Path(address).unlink(missing_ok=True)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    try:
        run()
    except (OSError, ValueError, RuntimeError, Denied, http.client.HTTPException) as err:
        sys.exit(f"Hearth: {err}")
    except KeyboardInterrupt:
        sys.exit(130)
