"""Persistent main-menu launcher: hosts loopback HTTPS lobby + engine rooms."""
import json
import os
from pathlib import Path
import secrets
import signal
import sqlite3
import ssl
import subprocess
import sys
import threading
from contextlib import closing

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "league"))
import engine  # noqa: E402
import server  # noqa: E402

CLIENT = ROOT / "build/UX2/hearth"
STARTER_DECKS = Path.home() / ".cache/hearth/scd/decks.txt"


def state_dir():
    base = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state")
    folder = base / "hearth" / "lobby"
    folder.mkdir(parents=True, exist_ok=True)
    return folder


def make_engine_factory(folder):
    def start_engine(room, cap, humans, mode):
        with server.provider_lock:
            if room in server.active_providers:
                return
            starter = STARTER_DECKS if mode == "starter" and STARTER_DECKS.is_file() else None
            prov = engine.Provider(
                folder, room, humans, "commander", False,
                seats=cap, starter=starter,
            )
            server.active_providers[room] = prov
    return start_engine


def local_account(folder):
    profile = folder / "profile.json"
    if profile.is_file():
        data = json.loads(profile.read_text())
        name, password = data["name"], data["password"]
        with closing(sqlite3.connect(server.database)) as db, db:
            try:
                tok = server.dispatch(db, dict(v=2, op="login", name=name, password=password))["token"]
                return name, tok
            except server.Reject:
                pass
    name = "Maple"
    password = secrets.token_urlsafe(24)
    invite = (folder / "register").read_text().strip()
    with closing(sqlite3.connect(server.database)) as db, db:
        try:
            tok = server.dispatch(db, dict(v=2, op="register", name=name, password=password, invite=invite))["token"]
        except server.Reject:
            name = "Player_" + secrets.token_hex(3)
            tok = server.dispatch(db, dict(v=2, op="register", name=name, password=password, invite=invite))["token"]
    profile.write_text(json.dumps(dict(name=name, password=password)))
    os.chmod(profile, 0o600)
    return name, tok


def main():
    os.umask(0o077)
    folder = state_dir()
    cert, key = server.initialize(folder)
    server.engine_factory = make_engine_factory(folder)
    httpd = server.Server(("127.0.0.1", 0), server.API)
    httpd.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    httpd.context.load_cert_chain(cert, key)
    port = httpd.server_port
    thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    thread.start()
    try:
        name, token = local_account(folder)
        cfg = dict(
            port=port,
            cert=str(cert),
            token=token,
            name=name,
            inviteSecret=(folder / "register").read_text().strip(),
            menu=True,
        )
        child = subprocess.Popen([str(CLIENT), "--menu"], stdin=subprocess.PIPE, text=True)
        try:
            child.stdin.write(json.dumps(cfg) + "\n")
            child.stdin.flush()
            child.stdin.close()
        except BrokenPipeError:
            pass
        signal.signal(signal.SIGTERM, lambda *_: child.terminate())
        return child.wait()
    finally:
        httpd.shutdown()
        httpd.server_close()
        with server.provider_lock:
            providers = list(server.active_providers.values())
            server.active_providers.clear()
        for prov in providers:
            prov.close()


if __name__ == "__main__":
    raise SystemExit(main())
