"""Headless Hearth game server for remote play behind Tailscale Funnel (or direct TLS).

Example (recommended with Tailscale Funnel -- friends do NOT need Tailscale):
    python3 -B ux/host_server.py --port 8443
    tailscale funnel --bg 8443

Then share your public https://<host>.<tailnet>.ts.net URL and the printed
registration code with friends. Friends only need the native Hearth client:
    ./build/UX2/hearth --remote     (Linux)
    hearth.exe --remote             (Windows)
"""
import argparse
import os
from pathlib import Path
import shutil
import signal
import ssl
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "league"))
import engine  # noqa: E402
import server  # noqa: E402

DEFAULT_STARTER = Path.home() / ".cache/hearth/scd/decks.txt"


def default_state_dir():
    base = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state")
    return base / "hearth" / "server"


def list_decks(folder, starter_path):
    decks = []
    if starter_path and starter_path.is_file():
        decks.append(dict(id="starter", name="Starter Commander 2022",
                          format="commander", source="server"))
    decks.append(dict(id="training", name="Rat Colony Training",
                      format="commander", source="server"))
    custom_dir = folder / "decks"
    custom_dir.mkdir(parents=True, exist_ok=True)
    for path in sorted(custom_dir.iterdir()):
        if not path.is_file() or path.suffix.lower() not in (".txt", ".json"):
            continue
        stem = path.stem.replace("_", " ").replace("-", " ").strip()
        if stem:
            decks.append(dict(id="server:" + path.name, name=stem,
                              format="commander", source="server"))
    return decks


def make_engine_factory(folder, starter_path):
    def start_engine(room, cap, humans, mode):
        with server.provider_lock:
            if room in server.active_providers:
                return
            starter = starter_path if mode == "starter" and starter_path and starter_path.is_file() else None
            prov = engine.Provider(
                folder, room, humans, "commander", False,
                seats=cap, starter=starter,
            )
            server.active_providers[room] = prov
    return start_engine


def bootstrap_dependencies(starter_path, no_bootstrap=False):
    if not shutil.which("java"):
        print("WARNING: 'java' not found on PATH. Install a Java runtime (e.g. OpenJDK) to enable rules-enforced games.", flush=True)
    if not no_bootstrap:
        if not (engine.LIB / "mage-1.4.63.jar").is_file():
            print(f"XMage cache missing at {engine.LIB}; bootstrapping pinned release...", flush=True)
            res = subprocess.run(
                [sys.executable, "-B", str(ROOT / "provider/cache"), "--download", "--dest", str(engine.LIB)],
                check=False,
            )
            if res.returncode != 0:
                print("WARNING: Automatic XMage bootstrap failed; Free Play remains available.", flush=True)
        if starter_path and starter_path.expanduser().resolve() == DEFAULT_STARTER.resolve() and not starter_path.is_file():
            print(f"Starter Commander decks missing at {starter_path}; bootstrapping...", flush=True)
            res = subprocess.run(
                [sys.executable, "-B", str(ROOT / "ux/precons.py"), "--decks-only"],
                check=False,
            )
            if res.returncode != 0:
                print("WARNING: Automatic Starter Commander deck bootstrap failed.", flush=True)


def main():
    parser = argparse.ArgumentParser(description="Hearth headless server (Tailscale Funnel ready)")
    parser.add_argument("--state-dir", type=Path, default=default_state_dir(),
                        help="Directory for SQLite database, certs, and registration code")
    parser.add_argument("--host", default="127.0.0.1",
                        help="Bind address (default 127.0.0.1 for Tailscale Funnel / reverse proxy)")
    parser.add_argument("--port", type=int, default=8443, help="TCP port (default 8443)")
    parser.add_argument("--tls", action="store_true",
                        help="Serve direct TLS (required if --host is not loopback)")
    parser.add_argument("--starter-decks", type=Path, default=DEFAULT_STARTER,
                        help="Path to Starter Commander decks.txt cache")
    parser.add_argument("--presence-timeout", type=float, default=12.0,
                        help="Seconds without heartbeat before auto-pausing (default 12)")
    parser.add_argument("--print-invite", action="store_true",
                        help="Print the server registration code and exit")
    parser.add_argument("--no-bootstrap", action="store_true",
                        help="Skip automatic download of missing XMage JARs and Starter Commander decks")
    args = parser.parse_args()

    os.umask(0o077)
    folder = args.state_dir.expanduser().resolve()
    cert, key = server.initialize(folder)
    reg_code = (folder / "register").read_text().strip()
    if args.print_invite:
        print(reg_code)
        return 0

    is_loopback = args.host in ("127.0.0.1", "::1", "localhost")
    if not is_loopback and not args.tls:
        raise SystemExit("Refusing to serve plain HTTP on non-loopback address; pass --tls or bind 127.0.0.1 behind Tailscale Funnel.")

    bootstrap_dependencies(args.starter_decks, no_bootstrap=args.no_bootstrap)

    server.PRESENCE_TIMEOUT = max(4.0, args.presence_timeout)
    server.engine_factory = make_engine_factory(folder, args.starter_decks)
    server.deck_catalog_fn = lambda: list_decks(folder, args.starter_decks)
    server.static_root = ROOT
    (folder / "decks").mkdir(parents=True, exist_ok=True)

    httpd = server.Server((args.host, args.port), server.API)
    if args.tls:
        httpd.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        httpd.context.load_cert_chain(cert, key)
        httpd.trust_proxy = False
    else:
        httpd.context = None
        httpd.trust_proxy = is_loopback

    def handle_stop(*_):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, handle_stop)

    scheme = "https" if args.tls else "http"
    print(f"Hearth server listening on {scheme}://{args.host}:{httpd.server_port}/", flush=True)
    print(f"State dir:         {folder}", flush=True)
    print(f"Registration code: {reg_code}", flush=True)
    print(f"Starter decks:     {args.starter_decks if args.starter_decks.is_file() else 'MISSING (run python3 -B ux/precons.py --decks-only)'}", flush=True)
    xmage_ok = (engine.LIB / "mage-1.4.63.jar").is_file()
    bridge_ok = (engine.BUILD / "ids.jar").is_file()
    if not xmage_ok or not bridge_ok:
        missing = []
        if not xmage_ok:
            missing.append(f"XMage jars ({engine.LIB / 'mage-1.4.63.jar'})")
        if not bridge_ok:
            missing.append(f"bridge ({engine.BUILD / 'ids.jar'})")
        print(f"WARNING: Missing {' and '.join(missing)}. Rules-enforced games will fail until installed; Free Play remains available.", flush=True)
    print(f"Server decks dir:  {folder / 'decks'}", flush=True)
    if not args.tls and is_loopback:
        print(f"Tailscale Funnel:  tailscale funnel --bg {httpd.server_port}", flush=True)
    print("Friends connect in any browser at your Tailscale Funnel URL (no install, Tailscale, Java, or XMage needed)", flush=True)

    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nShutting down Hearth server...", flush=True)
    finally:
        httpd.shutdown()
        httpd.server_close()
        with server.provider_lock:
            providers = list(server.active_providers.values())
            server.active_providers.clear()
        for prov in providers:
            prov.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
