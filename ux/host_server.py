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
import hashlib
import json
import os
from pathlib import Path
import platform
import random
import shutil
import signal
import sqlite3
import ssl
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from contextlib import closing

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "league"))
import engine  # noqa: E402
import server  # noqa: E402

DEFAULT_STARTER = Path.home() / ".cache/hearth/scd/decks.txt"
JRE_HEADERS = {"User-Agent": "Hearth/0.2 (+https://github.com/spineless-simp/mtg)"}
JRE_ASSETS = {
    "x86_64": (
        "https://github.com/adoptium/temurin27-binaries/releases/download/jdk-27.0.1.1%2B4/OpenJDK27U-jre_x64_linux_hotspot_27.0.1.1_4.tar.gz",
        "9e15835ca3451a0089aac2c3667c009bc2743b9cb15030a14c6f5ec05f8d5aaf",
    ),
    "amd64": (
        "https://github.com/adoptium/temurin27-binaries/releases/download/jdk-27.0.1.1%2B4/OpenJDK27U-jre_x64_linux_hotspot_27.0.1.1_4.tar.gz",
        "9e15835ca3451a0089aac2c3667c009bc2743b9cb15030a14c6f5ec05f8d5aaf",
    ),
    "aarch64": (
        "https://github.com/adoptium/temurin27-binaries/releases/download/jdk-27.0.1.1%2B4/OpenJDK27U-jre_aarch64_linux_hotspot_27.0.1.1_4.tar.gz",
        "335431b750ed364047db057a5ff6a79bc65172f760c3e28af2bedd636eafa77a",
    ),
    "arm64": (
        "https://github.com/adoptium/temurin27-binaries/releases/download/jdk-27.0.1.1%2B4/OpenJDK27U-jre_aarch64_linux_hotspot_27.0.1.1_4.tar.gz",
        "335431b750ed364047db057a5ff6a79bc65172f760c3e28af2bedd636eafa77a",
    ),
}


def default_state_dir():
    base = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state")
    return base / "hearth" / "server"


STARTER_DECKS = (
    ("DraconicDestruction", "Draconic Destruction", "RG"),
    ("FirstFlight", "First Flight", "WU"),
    ("GraveDanger", "Grave Danger", "UB"),
    ("TokenTriumph", "Token Triumph", "GW"),
    ("ChaosIncarnate", "Chaos Incarnate", "BR"),
    ("ElvenEmpire", "Elven Empire", "BG"),
    ("PhantomPremonition", "Phantom Premonition", "WU"),
    ("PrismariPerformance", "Prismari Performance", "UR"),
    ("QuantumQuandrix", "Quantum Quandrix", "GU"),
    ("WitherbloomWitchcraft", "Witherbloom Witchcraft", "BG"),
    ("LoreholdLegacies", "Lorehold Legacies", "WR"),
    ("CovenCounters", "Coven Counters", "GW"),
)


def load_starter_records(starter_path):
    if not starter_path:
        return []
    root = starter_path.parent
    records = []
    for stem, fallback_name, colors in STARTER_DECKS:
        jpath = root / f"{stem}.json"
        if not jpath.is_file():
            continue
        try:
            data = json.loads(jpath.read_text())["data"]
        except (OSError, ValueError, KeyError):
            continue
        cmd_obj = data["commander"][0]
        commander = cmd_obj["name"]
        flavor = (cmd_obj.get("flavorText") or "").strip()
        cmd_text = (cmd_obj.get("text") or "").strip()
        lines = []
        cards = []
        for zone, label in (("commander", "Commander"), ("mainBoard", "Main")):
            for c in data[zone]:
                cnt = int(c["count"])
                cname = c["name"]
                lines.extend([cname] * cnt)
                cards.append(dict(
                    name=cname, count=cnt, zone=label,
                    type=c.get("type", ""), manaCost=c.get("manaCost", ""),
                ))
        if len(lines) != 100:
            continue
        records.append(dict(
            id=f"scd:{stem}",
            name=data.get("name") or fallback_name,
            commander=commander,
            flavorText=flavor,
            commanderText=cmd_text,
            colors=colors,
            cardCount=100,
            format="commander",
            source="server",
            lines=lines,
            cards=cards,
        ))
    if records:
        return records
    if starter_path.is_file():
        all_lines = [ln.strip() for ln in starter_path.read_text().splitlines() if ln.strip()]
        if len(all_lines) >= 400:
            for idx, (stem, name, colors) in enumerate(STARTER_DECKS):
                block = all_lines[idx * 100:(idx + 1) * 100]
                if len(block) != 100:
                    continue
                counts = {}
                for cname in block[1:]:
                    counts[cname] = counts.get(cname, 0) + 1
                cards = [dict(name=block[0], count=1, zone="Commander", type="", manaCost="")]
                for cname, cnt in sorted(counts.items()):
                    cards.append(dict(name=cname, count=cnt, zone="Main", type="", manaCost=""))
                records.append(dict(
                    id=f"scd:{stem}",
                    name=name,
                    commander=block[0],
                    colors=colors,
                    cardCount=100,
                    format="commander",
                    source="server",
                    lines=block,
                    cards=cards,
                ))
    return records


def list_decks(folder, starter_path):
    decks = []
    starter_records = load_starter_records(starter_path)
    if starter_records:
        for rec in starter_records:
            decks.append({k: rec[k] for k in ("id", "name", "commander", "flavorText", "commanderText", "colors", "cardCount", "format", "source") if k in rec})
    elif starter_path and starter_path.is_file():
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


def preview_deck(starter_path, deck_id):
    for rec in load_starter_records(starter_path):
        if rec["id"] == deck_id:
            return {k: rec[k] for k in ("id", "name", "commander", "flavorText", "commanderText", "colors", "cardCount", "format", "cards") if k in rec}
    return None


def build_match_starter_lines(folder, room, cap, humans, starter_path):
    records = load_starter_records(starter_path)
    if not records:
        return None
    by_id = {r["id"]: r for r in records}
    choices = {}
    human_names = []
    with closing(sqlite3.connect(folder / "league.sqlite")) as db:
        row = db.execute("SELECT state FROM rooms WHERE room=?", (room,)).fetchone()
        if row:
            st = json.loads(row[0])
            choices = st.get("deckChoices") or {}
            human_names = [p["name"] for p in st.get("seats", [])[:humans]]
    if not choices:
        return None
    lines = []
    used = set()
    for nm in human_names:
        did = choices.get(nm, "")
        rec = by_id.get(did)
        if rec is None:
            raise RuntimeError(f"Deck '{did}' not available for player '{nm}'")
        lines.extend(rec["lines"])
        used.add(rec["id"])
    rng = random.SystemRandom()
    bot_count = max(0, cap - len(human_names))
    remaining = [r for r in records if r["id"] not in used]
    rng.shuffle(remaining)
    for _ in range(bot_count):
        if remaining:
            rec = remaining.pop()
        else:
            rec = rng.choice(records)
        lines.extend(rec["lines"])
    return lines


def make_engine_factory(folder, starter_path):
    def start_engine(room, cap, humans, mode):
        with server.provider_lock:
            if room in server.active_providers:
                return
            starter = None
            starter_lines = None
            if mode == "starter":
                starter_lines = build_match_starter_lines(folder, room, cap, humans, starter_path)
                if starter_lines is None and starter_path and starter_path.is_file():
                    starter = starter_path
            prov = engine.Provider(
                folder, room, humans, "commander", False,
                seats=cap, starter=starter, starter_lines=starter_lines,
            )
            server.active_providers[room] = prov
    return start_engine


def install_jre_archive(fp, dest, expected_sha256):
    h = hashlib.sha256()
    fp.seek(0)
    while True:
        chunk = fp.read(1024 * 1024)
        if not chunk:
            break
        h.update(chunk)
    if h.hexdigest() != expected_sha256:
        raise RuntimeError(f"JRE SHA256 mismatch: expected {expected_sha256}, got {h.hexdigest()}")
    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix=f".{dest.name}.tmp-", dir=dest.parent))
    try:
        fp.seek(0)
        with tarfile.open(fileobj=fp, mode="r:gz") as tf:
            members = tf.getmembers()
            if not members:
                raise RuntimeError("JRE archive is empty")
            roots = {m.name.split("/", 1)[0] for m in members if m.name and m.name != "."}
            strip_prefix = next(iter(roots)) + "/" if len(roots) == 1 else ""
            filtered = []
            for m in members:
                rel = m.name[len(strip_prefix):] if strip_prefix and m.name.startswith(strip_prefix) else m.name
                if strip_prefix and m.name == strip_prefix.rstrip("/"):
                    continue
                if not rel or rel.startswith("/") or ".." in Path(rel).parts:
                    raise RuntimeError(f"Unsafe path in JRE archive: {m.name}")
                m = m.copy() if hasattr(m, "copy") else m
                m.name = rel
                if strip_prefix and m.islnk() and m.linkname.startswith(strip_prefix):
                    m.linkname = m.linkname[len(strip_prefix):]
                filtered.append(m)
            if sys.version_info >= (3, 12):
                tf.extractall(stage, members=filtered, filter="data")
            else:
                tf.extractall(stage, members=filtered)
        java_bin = stage / "bin" / "java"
        if not java_bin.is_file():
            raise RuntimeError("Extracted JRE archive is missing bin/java")
        java_bin.chmod(java_bin.stat().st_mode | 0o111)
        if dest.exists():
            shutil.rmtree(dest)
        stage.rename(dest)
    except BaseException:
        shutil.rmtree(stage, ignore_errors=True)
        raise


def bootstrap_java(dest=None):
    dest = Path(dest) if dest is not None else engine.JAVA_DIR
    existing = engine.find_java()
    existing_ver = engine.java_major_version(existing) if existing else None
    if existing and existing_ver is not None and existing_ver >= engine.MIN_JAVA_MAJOR:
        return True
    if sys.platform != "linux":
        print(f"WARNING: Java {engine.MIN_JAVA_MAJOR}+ not found; install OpenJDK {engine.MIN_JAVA_MAJOR} manually on {sys.platform}.", flush=True)
        return False
    arch = platform.machine().lower()
    asset = JRE_ASSETS.get(arch)
    if not asset:
        print(f"WARNING: Java {engine.MIN_JAVA_MAJOR}+ not found and no auto-download configured for arch '{arch}'.", flush=True)
        return False
    url, expected_sha = asset
    why = f"found Java {existing_ver}" if existing_ver is not None else "not found"
    print(f"Java {engine.MIN_JAVA_MAJOR}+ ({why}); downloading portable OpenJDK 27 JRE to {dest} ...", flush=True)
    try:
        req = urllib.request.Request(url, headers=JRE_HEADERS)
        with tempfile.TemporaryFile() as tmp:
            seen = 0
            next_report = 15 * 1024 * 1024
            with urllib.request.urlopen(req, timeout=120) as resp:
                total = int(resp.headers.get("Content-Length") or 0)
                while True:
                    chunk = resp.read(1024 * 1024)
                    if not chunk:
                        break
                    tmp.write(chunk)
                    seen += len(chunk)
                    if seen >= next_report:
                        if total > 0:
                            pct = min(100, int(seen * 100 / total))
                            print(f"  {seen // (1024 * 1024)} / {total // (1024 * 1024)} MB ({pct}%)", flush=True)
                        next_report += 15 * 1024 * 1024
            print(f"Downloaded {seen // (1024 * 1024)} MB; verifying SHA-256 and extracting...", flush=True)
            install_jre_archive(tmp, dest, expected_sha)
        print(f"Cached verified OpenJDK 27 JRE at {dest}", flush=True)
        return True
    except Exception as exc:
        print(f"WARNING: Automatic Java 27 bootstrap failed ({exc}); Free Play remains available.", flush=True)
        return False


def bootstrap_dependencies(starter_path, no_bootstrap=False):
    if no_bootstrap:
        j = engine.find_java()
        ver = engine.java_major_version(j) if j else None
        if not j or (ver is not None and ver < engine.MIN_JAVA_MAJOR):
            print(f"WARNING: Java {engine.MIN_JAVA_MAJOR}+ not found (bootstrap disabled).", flush=True)
        return
    bootstrap_java()
    if not (engine.LIB / "mage-1.4.63.jar").is_file():
        print(f"XMage cache missing at {engine.LIB}; bootstrapping pinned release...", flush=True)
        res = subprocess.run(
            [sys.executable, "-B", str(ROOT / "provider/cache"), "--download", "--dest", str(engine.LIB)],
            check=False,
        )
        if res.returncode != 0:
            print("WARNING: Automatic XMage bootstrap failed; Free Play remains available.", flush=True)
    if starter_path and starter_path.expanduser().resolve() == DEFAULT_STARTER.resolve():
        missing_json = any(not (starter_path.parent / f"{stem}.json").is_file() for stem, _, _ in STARTER_DECKS)
        if not starter_path.is_file() or missing_json:
            print(f"Commander decks cache incomplete at {starter_path.parent}; bootstrapping...", flush=True)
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
                        help="Skip automatic download of missing Java 27 JRE, XMage JARs, and Starter Commander decks")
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
    server.deck_preview_fn = lambda deck_id: preview_deck(args.starter_decks, deck_id)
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
    java_bin = engine.find_java()
    java_ver = engine.java_major_version(java_bin) if java_bin else None
    print(f"Java runtime:      {f'{java_bin} (Java {java_ver})' if java_bin else 'MISSING'}", flush=True)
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
