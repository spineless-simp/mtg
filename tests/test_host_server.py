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
