"""Tests for ux/host_server.py (Tailscale Funnel mode), proxy auth rate limiting, and remote auth flow."""
import json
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
