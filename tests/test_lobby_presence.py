"""Tests for main-menu lobby creation, presence pause, original-player-only rejoin, and D20 dice roll."""
import json
import sqlite3
import sys
import tempfile
import unittest
from contextlib import closing
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "league"))
import priority  # noqa: E402
import server  # noqa: E402


class LobbyPresenceTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.folder = Path(self.tmp.name)
        server.initialize(self.folder)
        server.presence.clear()
        server.engine_factory = None
        server.active_providers.clear()
        server.pending_starts.clear()
        server.failed_starts.clear()
        self.invite_secret = (self.folder / "register").read_text().strip()
        self.db = sqlite3.connect(server.database)
        self.tokens = {}
        for name in ("Maple", "Cedar", "Birch"):
            res = self.call(dict(
                v=2, op="register", name=name,
                password="password-" + name.lower(),
                invite=self.invite_secret,
            ))
            self.tokens[name] = res["token"]

    def tearDown(self):
        self.db.close()
        server.presence.clear()
        server.engine_factory = None
        server.active_providers.clear()
        server.pending_starts.clear()
        server.failed_starts.clear()
        self.tmp.cleanup()

    def call(self, req):
        with self.db:
            return server.dispatch(self.db, req)

    def test_waiting_disconnect_pause_and_original_player_only_rejoin(self):
        # 1. Create a 2-human room; it starts paused waiting for player 2.
        created = self.call(dict(
            v=2, op="create", token=self.tokens["Maple"],
            capacity=2, requirePresence=True, expectedHumans=2, menuMode="manual",
        ))
        room = created["room"]
        invite = created["invite"]
        self.assertTrue(created["paused"])
        self.assertTrue(created["waitingForJoin"])
        self.assertEqual(created["expectedHumans"], 2)

        # 2. Player 2 joins -> room unlocks/locks seats and unpauses automatically.
        joined = self.call(dict(v=2, op="join", token=self.tokens["Cedar"], invite=invite))
        self.assertFalse(joined["waitingForJoin"])
        self.assertFalse(joined["paused"])
        self.assertEqual(joined["missingPlayers"], [])

        # 3. Outsider cannot join a full/locked room.
        with self.assertRaises(server.Reject) as ctx:
            self.call(dict(v=2, op="join", token=self.tokens["Birch"], invite=invite))
        self.assertIn("Only original players can rejoin", str(ctx.exception))

        # 4. Player 2 disconnects (leave) -> game auto-pauses with Cedar missing.
        self.call(dict(v=2, op="leave", token=self.tokens["Cedar"], room=room))
        v1 = self.call(dict(v=2, op="view", token=self.tokens["Maple"], room=room))
        self.assertTrue(v1["paused"])
        self.assertEqual(v1["missingPlayers"], ["Cedar"])

        # 5. Player 1 cannot force-resume while Cedar is absent.
        with self.assertRaises(server.Reject) as ctx:
            self.call(dict(
                v=2, op="action", token=self.tokens["Maple"],
                room=room, rev=v1["rev"], request="req-resume-early", cmd="resume",
            ))
        self.assertIn("Waiting for all players", str(ctx.exception))

        # 6. Lobby lists saved game with invite, paused flag, and missing players.
        lobby = self.call(dict(v=2, op="lobby", token=self.tokens["Cedar"]))
        self.assertEqual(len(lobby["rooms"]), 1)
        entry = lobby["rooms"][0]
        self.assertEqual(entry["room"], room)
        self.assertEqual(entry["invite"], invite)
        self.assertTrue(entry["paused"])
        self.assertEqual(entry["missing"], ["Cedar"])

        # 7. Original player Cedar rejoins -> auto-resumes with preserved state.
        rejoined = self.call(dict(v=2, op="join", token=self.tokens["Cedar"], invite=invite))
        self.assertFalse(rejoined["paused"])
        self.assertEqual(rejoined["missingPlayers"], [])
        self.assertEqual(rejoined["originalPlayers"], ["Maple", "Cedar"])

        # 8. Engine room also allows original-player rejoin/leave & rejects outsiders.
        row = self.db.execute("SELECT state FROM rooms WHERE room=?", (room,)).fetchone()
        st = json.loads(row[0])
        st["engine"] = dict(
            status="Ready", humans=2, format="commander", quick=False, seats=2,
            views=[
                dict(sequence=1, turn=1, active=0, seats=[dict(name="Maple"), dict(name="Cedar")], stack=[]),
                dict(sequence=1, turn=1, active=0, seats=[dict(name="Maple"), dict(name="Cedar")], stack=[]),
            ],
            journal=[], hashes=[], decision={},
            plans=[priority.new(), priority.new()],
        )
        st["diceRoll"] = dict(rolls=[19, 8], winner=0)
        with self.db:
            self.db.execute("UPDATE rooms SET state=? WHERE room=?", (json.dumps(st), room))

        with self.assertRaises(server.Reject) as ctx:
            self.call(dict(v=2, op="join", token=self.tokens["Birch"], invite=invite))
        self.assertIn("Only original players can rejoin", str(ctx.exception))

        self.call(dict(v=2, op="leave", token=self.tokens["Cedar"], room=room))
        ev1 = self.call(dict(v=2, op="view", token=self.tokens["Maple"], room=room))
        self.assertTrue(ev1["paused"])
        self.assertEqual(ev1["missingPlayers"], ["Cedar"])
        self.assertEqual(ev1["diceRoll"], dict(rolls=[19, 8], winner=0))

        ev2 = self.call(dict(v=2, op="join", token=self.tokens["Cedar"], invite=invite))
        self.assertFalse(ev2["paused"])
        self.assertEqual(ev2["missingPlayers"], [])
        self.assertEqual(ev2["diceRoll"], dict(rolls=[19, 8], winner=0))

        # 9. canRespond privacy: true ONLY for the active priority actor, never opponents.
        row = self.db.execute("SELECT state FROM rooms WHERE room=?", (room,)).fetchone()
        st = json.loads(row[0])
        st["engine"]["decision"] = dict(priority=True, canRespond=True)
        st["engine"]["views"][0]["actor"] = 0
        st["engine"]["views"][0]["stack"] = [dict(id="s1", name="Cancel", controller=1)]
        st["engine"]["views"][1]["actor"] = 0
        st["engine"]["views"][1]["stack"] = [dict(id="s1", name="Cancel", controller=1)]
        with self.db:
            self.db.execute("UPDATE rooms SET state=? WHERE room=?", (json.dumps(st), room))
        pv0 = self.call(dict(v=2, op="view", token=self.tokens["Maple"], room=room))
        pv1 = self.call(dict(v=2, op="view", token=self.tokens["Cedar"], room=room))
        self.assertTrue(pv0["canRespond"])
        self.assertFalse(pv1["canRespond"])


    def test_timeout_auto_pause_and_engine_factory_queue(self):
        started = []
        server.engine_factory = lambda room, cap, humans, mode: started.append((room, cap, humans, mode))
        created = self.call(dict(
            v=2, op="create", token=self.tokens["Maple"],
            capacity=4, requirePresence=True, expectedHumans=1, menuMode="starter",
        ))
        room = created["room"]
        self.assertFalse(created["waitingForJoin"])
        self.assertFalse(created["paused"])
        server.flush_engine_starts()
        self.assertEqual(started, [(room, 4, 1, "starter")])

        # Multi-human timeout simulation: expire Maple's heartbeat on a 2-human room.
        created2 = self.call(dict(
            v=2, op="create", token=self.tokens["Maple"],
            capacity=2, requirePresence=True, expectedHumans=2, menuMode="manual",
        ))
        self.call(dict(v=2, op="join", token=self.tokens["Cedar"], invite=created2["invite"]))
        server.presence[created2["room"]]["Maple"] -= server.PRESENCE_TIMEOUT + 1.0
        v2 = self.call(dict(v=2, op="view", token=self.tokens["Cedar"], room=created2["room"]))
        self.assertTrue(v2["paused"])
        self.assertEqual(v2["missingPlayers"], ["Maple"])
        # Maple coming back auto-resumes.
        v1 = self.call(dict(v=2, op="view", token=self.tokens["Maple"], room=created2["room"]))
        self.assertFalse(v1["paused"])
        self.assertEqual(v1["missingPlayers"], [])

    def test_pregame_and_resume_lobby_validity_gate(self):
        # Create a 2-human lobby room with useLobby=True.
        created = self.call(dict(
            v=2, op="create", token=self.tokens["Maple"],
            capacity=2, requirePresence=True, expectedHumans=2,
            menuMode="manual", useLobby=True,
        ))
        room = created["room"]
        invite = created["invite"]
        self.assertTrue(created["inLobby"])
        self.assertTrue(created["paused"])
        self.assertFalse(created["allPresent"])
        self.assertFalse(created["isResume"])
        self.assertEqual(len(created["roster"]), 2)
        self.assertTrue(created["roster"][0]["present"])
        self.assertFalse(created["roster"][1]["present"])

        # Host cannot start before all players join.
        with self.assertRaises(server.Reject):
            self.call(dict(v=2, op="start_lobby", token=self.tokens["Maple"], room=room))

        # Cedar joins -> still inLobby until host clicks Start Game.
        joined = self.call(dict(v=2, op="join", token=self.tokens["Cedar"], invite=invite))
        self.assertTrue(joined["inLobby"])
        self.assertTrue(joined["paused"])
        self.assertTrue(joined["allPresent"])

        # Non-host cannot start the game.
        with self.assertRaises(server.Reject) as ctx:
            self.call(dict(v=2, op="start_lobby", token=self.tokens["Cedar"], room=room))
        self.assertIn("Only the host", str(ctx.exception))

        # Outsider is rejected.
        with self.assertRaises(server.Reject) as ctx:
            self.call(dict(v=2, op="join", token=self.tokens["Birch"], invite=invite))
        self.assertIn("Only original players can rejoin", str(ctx.exception))

        # Host starts the game -> exits lobby and unpauses!
        started = self.call(dict(v=2, op="start_lobby", token=self.tokens["Maple"], room=room))
        self.assertFalse(started["inLobby"])
        self.assertFalse(started["paused"])
        self.assertTrue(started["isResume"])

        # Cedar disconnects -> returns to Resume Lobby with original-player check!
        self.call(dict(v=2, op="leave", token=self.tokens["Cedar"], room=room))
        paused_view = self.call(dict(v=2, op="view", token=self.tokens["Maple"], room=room))
        self.assertTrue(paused_view["inLobby"])
        self.assertTrue(paused_view["paused"])
        self.assertFalse(paused_view["allPresent"])
        self.assertTrue(paused_view["roster"][1]["original"])
        self.assertFalse(paused_view["roster"][1]["present"])

        # Outsider Birch still blocked during resume lobby.
        with self.assertRaises(server.Reject) as ctx:
            self.call(dict(v=2, op="join", token=self.tokens["Birch"], invite=invite))
        self.assertIn("Only original players can rejoin", str(ctx.exception))

        # Cedar rejoins -> validated in Resume Lobby, host resumes!
        back = self.call(dict(v=2, op="join", token=self.tokens["Cedar"], invite=invite))
        self.assertTrue(back["inLobby"])
        self.assertTrue(back["allPresent"])
        resumed = self.call(dict(v=2, op="start_lobby", token=self.tokens["Maple"], room=room))
        self.assertFalse(resumed["inLobby"])
        self.assertFalse(resumed["paused"])

    def test_delete_room_creator_only_and_mixed_humans_bots(self):
        started = []
        server.engine_factory = lambda room, cap, humans, mode: started.append((room, cap, humans, mode))
        # 4-seat game with 2 humans + 2 bots
        created = self.call(dict(
            v=2, op="create", token=self.tokens["Maple"],
            capacity=4, requirePresence=True, expectedHumans=2,
            menuMode="starter", useLobby=True,
        ))
        room = created["room"]
        invite = created["invite"]
        self.assertEqual(created["expectedHumans"], 2)
        self.assertTrue(created["inLobby"])

        self.call(dict(v=2, op="join", token=self.tokens["Cedar"], invite=invite))
        # Both humans pick decks and ready up before host starts (required for starter mode).
        self.call(dict(v=2, op="select_deck", token=self.tokens["Maple"], room=room, deckId="scd:DraconicDestruction"))
        self.call(dict(v=2, op="select_deck", token=self.tokens["Cedar"], room=room, deckId="scd:FirstFlight"))
        self.call(dict(v=2, op="ready", token=self.tokens["Maple"], room=room, ready=True))
        self.call(dict(v=2, op="ready", token=self.tokens["Cedar"], room=room, ready=True))
        self.call(dict(v=2, op="start_lobby", token=self.tokens["Maple"], room=room))
        server.flush_engine_starts()
        self.assertEqual(started, [(room, 4, 2, "starter")])

        # Lobby exposes host == Maple.
        lob = self.call(dict(v=2, op="lobby", token=self.tokens["Cedar"]))
        self.assertEqual(lob["rooms"][0]["host"], "Maple")

        # Non-creator Cedar cannot delete the game.
        with self.assertRaises(server.Reject) as ctx:
            self.call(dict(v=2, op="delete_room", token=self.tokens["Cedar"], room=room))
        self.assertIn("Only the creator", str(ctx.exception))

        # Mock active provider to verify it gets closed on deletion.
        closed = []
        class FakeProv:
            def close(self):
                closed.append(True)
        server.active_providers[room] = FakeProv()

        deleted = self.call(dict(v=2, op="delete_room", token=self.tokens["Maple"], room=room))
        self.assertTrue(deleted["ok"])
        server.flush_engine_starts()
        self.assertEqual(closed, [True])
        self.assertNotIn(room, server.active_providers)
        self.assertEqual(self.call(dict(v=2, op="lobby", token=self.tokens["Maple"]))["rooms"], [])
        self.assertEqual(self.call(dict(v=2, op="lobby", token=self.tokens["Cedar"]))["rooms"], [])


if __name__ == "__main__":
    unittest.main()
