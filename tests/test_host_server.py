"""Tests for ux/host_server.py (Tailscale Funnel mode), proxy auth rate limiting, and remote auth flow."""
import json
import os
import sqlite3
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "league"))
sys.path.insert(0, str(ROOT / "ux"))
import server  # noqa: E402


class HostServerTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = Path(self.tmp.name)
        server.initialize(self.folder)
        server.auth_attempts.clear()
        server.presence.clear()
        server.engine_factory = None
        server.failed_starts.clear()
        server.pending_starts.clear()
        server.active_providers.clear()
        self.reg_code = (self.folder / "register").read_text().strip()
        self.httpd = server.Server(("127.0.0.1", 0), server.API)
        self.httpd.context = None
        self.httpd.trust_proxy = True
        self.port = self.httpd.server_port
        self.thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        self.thread.start()

    def tearDown(self):
        self.httpd.shutdown()
        self.httpd.server_close()
        server.auth_attempts.clear()
        server.presence.clear()
        server.engine_factory = None
        server.failed_starts.clear()
        server.pending_starts.clear()
        server.active_providers.clear()
        self.tmp.cleanup()

    def post(self, payload, xff=None):
        headers = {"Content-Type": "application/json"}
        if xff:
            headers["X-Forwarded-For"] = xff
        req = urllib.request.Request(
            f"http://127.0.0.1:{self.port}/",
            data=json.dumps(payload).encode(),
            headers=headers,
            method="POST",
        )
        with urllib.request.urlopen(req, timeout=5) as resp:
            return json.loads(resp.read())

    def test_plain_loopback_proxy_register_login_and_rate_limit(self):
        # Register & login over plain loopback HTTP (mirrors Tailscale Funnel backend).
        reg = self.post(dict(
            v=2, op="register", name="Chris", password="longpassword1", invite=self.reg_code
        ), xff="203.0.113.10")
        self.assertIn("token", reg)
        login = self.post(dict(
            v=2, op="login", name="Chris", password="longpassword1"
        ), xff="203.0.113.10")
        self.assertIn("token", login)

        # Create a 2-human room and verify lobby returns it.
        created = self.post(dict(
            v=2, op="create", token=login["token"], capacity=2,
            requirePresence=True, expectedHumans=2, menuMode="manual",
        ))
        self.assertTrue(created["waitingForJoin"])
        lobby = self.post(dict(v=2, op="lobby", token=login["token"]))
        self.assertEqual(len(lobby["rooms"]), 1)

        # Rate limit applies per forwarded client IP without blocking another IP.
        for _ in range(server.MAX_AUTH_ATTEMPTS):
            self.post(dict(
                v=2, op="login", name="Chris", password="wrongpassword"
            ), xff="198.51.100.7")
        limited = self.post(dict(
            v=2, op="login", name="Chris", password="longpassword1"
        ), xff="198.51.100.7")
        self.assertIn("Too many sign-in attempts", limited["error"])
        other_ip = self.post(dict(
            v=2, op="login", name="Chris", password="longpassword1"
        ), xff="198.51.100.99")
        self.assertIn("token", other_ip)

    def test_server_deck_catalog_live_discovery(self):
        import host_server  # noqa: E402
        starter = self.folder / "decks.txt"
        starter.write_text("Forest\n")
        server.deck_catalog_fn = lambda: host_server.list_decks(self.folder, starter)
        try:
            reg = self.post(dict(
                v=2, op="register", name="DeckTester", password="longpassword1", invite=self.reg_code
            ))
            d1 = self.post(dict(v=2, op="decks", token=reg["token"]))
            ids1 = [d["id"] for d in d1["decks"]]
            self.assertIn("starter", ids1)
            self.assertIn("training", ids1)

            # Drop a new deck into <state-dir>/decks/ without restarting the server.
            (self.folder / "decks" / "Gruul_Beats.txt").write_text("Mountain\nForest\n")
            d2 = self.post(dict(v=2, op="decks", token=reg["token"]))
            names2 = [d["name"] for d in d2["decks"]]
            self.assertIn("Gruul Beats", names2)
        finally:
            server.deck_catalog_fn = None

    def test_starter_deck_preview_selection_gate_and_bot_random(self):
        import host_server  # noqa: E402
        scd = self.folder / "scd"
        scd.mkdir(parents=True, exist_ok=True)
        for stem, title, cmd in (
            ("DraconicDestruction", "Draconic Destruction", "Atarka, World Render"),
            ("FirstFlight", "First Flight", "Isperia, Supreme Judge"),
            ("GraveDanger", "Grave Danger", "Gisa and Geralf"),
            ("TokenTriumph", "Token Triumph", "Emmara, Soul of the Accord"),
        ):
            payload = dict(data=dict(
                name=title,
                commander=[dict(name=cmd, count=1, type="Legendary Creature")],
                mainBoard=[dict(name=f"Forest {stem}", count=99, type="Basic Land")],
            ))
            (scd / f"{stem}.json").write_text(json.dumps(payload))
        starter_txt = scd / "decks.txt"
        starter_txt.write_text("Forest\n")
        server.deck_catalog_fn = lambda: host_server.list_decks(self.folder, starter_txt)
        server.deck_preview_fn = lambda did: host_server.preview_deck(starter_txt, did)
        try:
            t1 = self.post(dict(v=2, op="register", name="HostP", password="longpassword1", invite=self.reg_code))["token"]
            t2 = self.post(dict(v=2, op="register", name="GuestP", password="longpassword2", invite=self.reg_code))["token"]
            cat = self.post(dict(v=2, op="decks", token=t1))["decks"]
            scd_ids = [d["id"] for d in cat if d["id"].startswith("scd:")]
            self.assertEqual(len(scd_ids), 4)

            prev = self.post(dict(v=2, op="deck_preview", token=t1, deckId="scd:DraconicDestruction"))
            self.assertEqual(prev["deck"]["commander"], "Atarka, World Render")
            self.assertEqual(sum(c["count"] for c in prev["deck"]["cards"]), 100)

            created = self.post(dict(
                v=2, op="create", token=t1, capacity=4, requirePresence=True,
                expectedHumans=2, menuMode="starter", useLobby=True, deckId="scd:DraconicDestruction",
            ))
            room, invite = created["room"], created["invite"]
            self.assertFalse(created["allDecksSelected"])
            self.post(dict(v=2, op="join", token=t2, invite=invite))

            # Cannot start until GuestP picks a deck.
            blocked = self.post(dict(v=2, op="start_lobby", token=t1, room=room))
            self.assertIn("Waiting for deck selection", blocked.get("error", ""))

            picked = self.post(dict(v=2, op="select_deck", token=t2, room=room, deckId="scd:GraveDanger"))
            self.assertTrue(picked["allDecksSelected"])
            self.assertFalse(picked["allReady"])
            # Bot seats appear as auto-readied with random decks.
            bots = [r for r in picked["roster"] if r.get("isBot")]
            self.assertEqual(len(bots), 2)
            self.assertTrue(all(b["ready"] and b["deck"] == "random" for b in bots))

            # Cannot start until both humans ready up.
            not_ready = self.post(dict(v=2, op="start_lobby", token=t1, room=room))
            self.assertIn("Waiting for players to ready up", not_ready.get("error", ""))
            self.post(dict(v=2, op="ready", token=t1, room=room, ready=True))
            r2 = self.post(dict(v=2, op="ready", token=t2, room=room, ready=True))
            self.assertTrue(r2["allReady"])

            # Changing deck clears that player's ready state.
            changed = self.post(dict(v=2, op="select_deck", token=t2, room=room, deckId="scd:GraveDanger"))
            self.assertFalse(changed["allReady"])
            self.post(dict(v=2, op="ready", token=t2, room=room, ready=True))

            # Match decks: seat 0 = HostP's choice, seat 1 = GuestP's choice, seats 2..3 = random bots (400 lines).
            lines = host_server.build_match_starter_lines(self.folder, room, 4, 2, starter_txt)
            self.assertEqual(len(lines), 400)
            self.assertEqual(lines[0], "Atarka, World Render")
            self.assertEqual(lines[100], "Gisa and Geralf")
            self.assertEqual({lines[200], lines[300]}, {"Isperia, Supreme Judge", "Emmara, Soul of the Accord"})
        finally:
            server.deck_catalog_fn = None
            server.deck_preview_fn = None

    def test_static_web_and_asset_serving_and_traversal_blocked(self):
        import urllib.error
        self.httpd.static_root = ROOT
        try:
            for path, ctype in (
                ("/", "text/html"),
                ("/web/styles.css", "text/css"),
                ("/web/app.js", "application/javascript"),
                ("/assets/table/brown_leather_Diffuse.jpg", "image/jpeg"),
                ("/assets/audio/card-place-1.wav", "audio/wav"),
            ):
                with urllib.request.urlopen(f"http://127.0.0.1:{self.port}{path}", timeout=5) as r:
                    self.assertEqual(r.status, 200, path)
                    self.assertIn(ctype, r.headers["Content-Type"])
                    self.assertGreater(len(r.read()), 0)

            for bad in (
                "/web/../league/server.py",
                "/../league/server.py",
                "/assets/table/manifest.json",
                "/league/server.py",
            ):
                with self.assertRaises(urllib.error.HTTPError) as ctx:
                    urllib.request.urlopen(f"http://127.0.0.1:{self.port}{bad}", timeout=5)
                self.assertEqual(ctx.exception.code, 404, bad)
        finally:
            self.httpd.static_root = None

    def test_failed_engine_start_does_not_crash_or_spam_retries(self):
        attempts = []

        def broken_factory(room, cap, humans, mode):
            attempts.append(room)
            raise RuntimeError("XMage or bridge missing.")

        server.engine_factory = broken_factory
        reg = self.post(dict(
            v=2, op="register", name="EngineUser", password="longpassword1", invite=self.reg_code
        ))
        tok = reg["token"]
        created = self.post(dict(
            v=2, op="create", token=tok, capacity=2,
            requirePresence=True, expectedHumans=1, menuMode="starter",
        ))
        room = created["room"]
        self.assertEqual(created.get("engineError"), "XMage or bridge missing.")
        self.assertEqual(attempts, [room])

        # Repeated view polls must return engineError cleanly without retrying the factory.
        for _ in range(5):
            view = self.post(dict(v=2, op="view", token=tok, room=room))
            self.assertEqual(view.get("engineError"), "XMage or bridge missing.")
        self.assertEqual(attempts, [room])

        # Deleting the room clears the cached failure.
        deleted = self.post(dict(v=2, op="delete_room", token=tok, room=room))
        self.assertTrue(deleted.get("ok"))
        self.assertNotIn(room, server.failed_starts)

        # Rooms already marked Provider stopped or Replay mismatch must not restart on view.
        c2 = self.post(dict(
            v=2, op="create", token=tok, capacity=2,
            requirePresence=True, expectedHumans=1, menuMode="manual",
        ))
        r2 = c2["room"]
        with sqlite3.connect(server.database) as db:
            row = db.execute("SELECT state FROM rooms WHERE room=?", (r2,)).fetchone()
            st = json.loads(row[0])
            st["menuMode"] = "starter"
            st["engine"] = dict(status="Provider stopped", humans=1, format="commander",
                                quick=False, seats=2, views=[], journal=[], hashes=[], decision={})
            db.execute("UPDATE rooms SET state=? WHERE room=?", (json.dumps(st), r2))
        self.post(dict(v=2, op="view", token=tok, room=r2))
        self.assertEqual(attempts, [room])

    def test_bootstrap_dependencies_and_cache_install(self):
        import hashlib
        import importlib.machinery
        import importlib.util
        import io
        import zipfile
        from unittest import mock
        import engine  # noqa: E402
        import host_server  # noqa: E402

        # Load provider/cache (no .py suffix) and verify SHA-256 + extraction to custom dest.
        loader = importlib.machinery.SourceFileLoader("provider_cache", str(ROOT / "provider/cache"))
        spec = importlib.util.spec_from_loader(loader.name, loader)
        pcache = importlib.util.module_from_spec(spec)
        loader.exec_module(pcache)

        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w") as zf:
            zf.writestr("xmage/mage-server/lib/mage-1.4.63.jar", b"jar-bytes")
            zf.writestr("xmage/mage-server/plugins/plugin.jar", b"plug-bytes")
        good_sha = hashlib.sha256(buf.getvalue()).hexdigest()
        dest = self.folder / "xmage-dest"
        with self.assertRaises(SystemExit):
            pcache.install_file(buf, cache_dir=dest, expected_sha256="0" * 64)
        self.assertFalse(dest.exists())
        pcache.install_file(buf, cache_dir=dest, expected_sha256=good_sha)
        self.assertTrue((dest / "mage-1.4.63.jar").is_file())
        self.assertTrue((dest / "plugin.jar").is_file())

        # host_server.bootstrap_dependencies runs cache download + precons only when missing.
        missing_lib = self.folder / "missing-xmage"
        missing_starter = self.folder / "missing-decks.txt"
        calls = []

        def fake_run(cmd, check=False):
            calls.append(cmd)
            return subprocess.CompletedProcess(cmd, 0)

        with mock.patch.object(engine, "LIB", missing_lib), \
                mock.patch.object(engine, "find_java", return_value="/usr/bin/java27"), \
                mock.patch.object(engine, "java_major_version", return_value=27), \
                mock.patch.object(host_server, "DEFAULT_STARTER", missing_starter), \
                mock.patch.object(host_server, "bootstrap_java", return_value=True) as mock_bjava, \
                mock.patch.object(host_server.subprocess, "run", side_effect=fake_run):
            host_server.bootstrap_dependencies(missing_starter, no_bootstrap=True)
            self.assertEqual(calls, [])
            self.assertEqual(mock_bjava.call_count, 0)
            host_server.bootstrap_dependencies(missing_starter, no_bootstrap=False)
            self.assertEqual(mock_bjava.call_count, 1)
            self.assertEqual(len(calls), 2)
            self.assertIn("--download", calls[0])
            self.assertIn(str(missing_lib), calls[0])
            self.assertIn("--decks-only", calls[1])

            calls.clear()
            missing_lib.mkdir(parents=True, exist_ok=True)
            (missing_lib / "mage-1.4.63.jar").write_bytes(b"ok")
            missing_starter.write_text("Forest\n")
            for stem, _, _ in host_server.STARTER_DECKS:
                (missing_starter.parent / f"{stem}.json").write_text("{}")
            host_server.bootstrap_dependencies(missing_starter, no_bootstrap=False)
            self.assertEqual(calls, [])

    def test_java_discovery_and_jre_archive_install(self):
        import hashlib
        import io
        import tarfile
        from unittest import mock
        import engine  # noqa: E402
        import host_server  # noqa: E402

        # Verify version parsing across modern and legacy formats.
        for sample, expected in (
            ('openjdk version "27.0.1.1" 2026-11-17', 27),
            ('openjdk version "21.0.5" 2024-10-15', 21),
            ('java version "1.8.0_401"', 8),
        ):
            with mock.patch.object(engine.subprocess, "run",
                                   return_value=subprocess.CompletedProcess([], 0, "", sample)):
                self.assertEqual(engine.java_major_version("/fake/java"), expected)

        # Verify find_java prefers cached JRE 27 over missing or older system java.
        fake_jre = self.folder / "java-27"
        fake_java = fake_jre / "bin" / "java"
        fake_java.parent.mkdir(parents=True)
        fake_java.write_text("#!/bin/sh\n")
        fake_java.chmod(0o755)
        with mock.patch.object(engine, "JAVA_DIR", fake_jre), \
                mock.patch.dict("os.environ", {}, clear=False):
            os.environ.pop("JAVA_BIN", None)
            with mock.patch.object(engine.shutil, "which", return_value=None):
                self.assertEqual(engine.find_java(), str(fake_java))
            with mock.patch.object(engine.shutil, "which", return_value="/usr/bin/old-java"), \
                    mock.patch.object(engine, "java_major_version", return_value=21):
                self.assertEqual(engine.find_java(), str(fake_java))
            with mock.patch.object(engine.shutil, "which", return_value="/usr/bin/java27"), \
                    mock.patch.object(engine, "java_major_version", return_value=27):
                self.assertEqual(engine.find_java(), "/usr/bin/java27")

        # Verify install_jre_archive validates SHA-256, strips top-level dir, and preserves safe symlinks.
        tbuf = io.BytesIO()
        with tarfile.open(fileobj=tbuf, mode="w:gz") as tf:
            ti = tarfile.TarInfo("jdk-27.0.1.1+4-jre/bin/java")
            data = b"#!/bin/sh\necho java\n"
            ti.size = len(data)
            ti.mode = 0o644
            tf.addfile(ti, io.BytesIO(data))
            sl = tarfile.TarInfo("jdk-27.0.1.1+4-jre/bin/javalink")
            sl.type = tarfile.SYMTYPE
            sl.linkname = "java"
            tf.addfile(sl)
        good_sha = hashlib.sha256(tbuf.getvalue()).hexdigest()
        dest = self.folder / "installed-jre"
        with self.assertRaises(RuntimeError):
            host_server.install_jre_archive(tbuf, dest, "0" * 64)
        self.assertFalse(dest.exists())
        host_server.install_jre_archive(tbuf, dest, good_sha)
        self.assertTrue((dest / "bin" / "java").is_file())
        self.assertTrue((dest / "bin" / "java").stat().st_mode & 0o100)
        self.assertTrue((dest / "bin" / "javalink").is_symlink())

        # Reject path traversal inside archive.
        badbuf = io.BytesIO()
        with tarfile.open(fileobj=badbuf, mode="w:gz") as tf:
            ti = tarfile.TarInfo("jdk-27/../../evil")
            ti.size = 1
            tf.addfile(ti, io.BytesIO(b"x"))
        bad_sha = hashlib.sha256(badbuf.getvalue()).hexdigest()
        with self.assertRaises(RuntimeError):
            host_server.install_jre_archive(badbuf, self.folder / "bad-jre", bad_sha)

    def test_refuses_non_loopback_plain_http(self):
        res = subprocess.run(
            [sys.executable, "-B", str(ROOT / "ux/host_server.py"),
             "--state-dir", str(self.folder / "s2"), "--host", "0.0.0.0", "--port", "0"],
            text=True, capture_output=True,
        )
        self.assertNotEqual(res.returncode, 0)
        self.assertIn("Refusing to serve plain HTTP", res.stderr)


if __name__ == "__main__":
    unittest.main()
