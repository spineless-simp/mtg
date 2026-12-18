"""Exercise P2 over real TLS with disposable private accounts and storage.

Run python3 league/test_wire.py from the project root. The only output is
redacted check names. Neither the application nor its database is imported.
"""
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
import http.client
import json
from pathlib import Path
import secrets
import selectors
import ssl
import subprocess
import sys
import tempfile


SERVER = Path(__file__).resolve().with_name("server.py")


class League:
    def __init__(self, storage):
        self.storage = Path(storage)
        self.process = None

    def start(self):
        self.process = subprocess.Popen(
            [sys.executable, str(SERVER), str(self.storage), "0"],
            cwd=self.storage, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True)
        with selectors.DefaultSelector() as poll:
            poll.register(self.process.stdout, selectors.EVENT_READ)
            assert poll.select(timeout=15), "server readiness timed out"
        port = self.process.stdout.readline().strip()
        assert port.isdigit(), "server did not announce a port"
        self.port = int(port)
        self.trusted = ssl.create_default_context(cafile=str(self.storage / "cert.pem"))
        self.invite = (self.storage / "register").read_text().strip()

    def stop(self):
        if self.process is None:
            return
        # Deliberately prevent any graceful shutdown or final save hook.
        self.process.kill()
        out, err = self.process.communicate(timeout=5)
        self.process = None
        assert not (out.strip() or err.strip()), "unexpected server logs, review locally"

    def post(self, op, token=None, **fields):
        body = {"v": 2, "op": op, **fields}
        if token is not None:
            body["token"] = token
        with closing(http.client.HTTPSConnection(
                "127.0.0.1", self.port, context=self.trusted, timeout=10)) as conn:
            conn.request("POST", "/", json.dumps(body), {"Content-Type": "application/json", "Connection": "close"})
            response = conn.getresponse()
            assert response.status == 200, "unexpected HTTP status"
            assert "no-store" in response.getheader("Cache-Control", "").lower()
            assert not response.getheader("ETag")
            assert not response.getheader("Link")
            return json.loads(response.read())

    def ok(self, *args, **kwargs):
        data = self.post(*args, **kwargs)
        assert "error" not in data, "operation unexpectedly refused"
        return data

    def denied(self, *args, **kwargs):
        data = self.post(*args, **kwargs)
        assert set(data) == {"error"} and isinstance(data["error"], str)
        return data["error"]


def projection(view, seat, names):
    """Use a wire allowlist. No spectator IDs, raw decks or per-seat actions."""
    fields = {"room", "rev", "capacity", "me", "paused", "versions",
              "seats", "hand", "choice", "turn", "log"}
    if not seat:
        fields.add("invite")
    assert set(view) == fields
    assert view["me"] == seat and len(view["seats"]) == len(names)
    assert set(view["versions"]) == {"protocol", "engine", "deck",
                                     "catalog", "rules", "reward"}
    assert all(type(v) in (int, str) for v in view["versions"].values())
    assert type(view["choice"]) is int and 0 <= view["choice"] <= 40
    assert len(view["hand"]) == view["seats"][seat]["hand"]
    for index, player in enumerate(view["seats"]):
        assert set(player) == {"name", "life", "deck", "hand", "board", "discard",
                               "reveal", "tokens", "die", "ping"}
        assert player["name"] == names[index]
        assert all(type(player[key]) is int for key in ("deck", "hand", "tokens", "life", "die"))
        assert player["deck"] + player["hand"] + sum(
            len(player[k]) for k in ("board", "discard", "reveal")) == 40
        known = player["discard"] + player["reveal"]
        for piece in player["board"]:
            assert set(piece) == {"id", "x", "y", "a", "down", "count"}
            assert type(piece["down"]) is bool
            if index != seat and piece["down"]:
                assert piece["id"] == 0
            else:
                known.append(piece["id"])
        if index == seat:
            known.extend(view["hand"])
            if view["choice"]:
                known.append(view["choice"])
        assert len(known) == len(set(known))
        assert all(type(i) is int and 1 <= i <= 40 for i in known)


def exercise(api):
    with closing(http.client.HTTPSConnection("127.0.0.1", api.port, timeout=5)) as conn:
        try:
            conn.connect()
        except ssl.SSLCertVerificationError:
            pass
        else:
            raise AssertionError("untrusted endpoint was accepted")
    names = ["Oak", "Pine", "Ash", "Elm"]
    password = [secrets.token_urlsafe(24) for _ in names]
    api.denied("register", invite="fake", name=names[0], password=password[0])
    tokens = [api.ok("register", invite=api.invite, name=n, password=p)["token"]
              for n, p in zip(names, password)]
    assert len(set(tokens)) == len(names)
    api.denied("register", invite=api.invite, name=names[0], password=password[1])
    api.denied("login", name=names[0], password=password[1])
    api.denied("lobby")
    api.denied("lobby", tokens[0], v=1)
    api.denied("create", tokens[0], capacity=5)
    api.denied("join", tokens[1], invite=api.invite)
    print("PASS pinned TLS, private signup, login checks, protocol mismatch")

    # Exercise smaller/larger capacities in disjoint rooms.
    for size in (2, 4):
        created = api.ok("create", tokens[0], capacity=size)
        for idx in range(1, size):
            joined = api.ok("join", tokens[idx], invite=created["invite"])
            projection(joined, idx, names[:idx+1])
        assert len(joined["seats"]) == size

    initial = api.ok("create", tokens[0], capacity=3)
    room = initial["room"]
    api.denied("view", tokens[1], room=room)
    api.denied("join", tokens[1], invite=room)
    api.ok("join", tokens[1], invite=initial["invite"])
    api.ok("join", tokens[2], invite=initial["invite"])
    api.denied("join", tokens[3], invite=initial["invite"])
    api.denied("view", tokens[3], room=room)
    assert room not in {r["room"] for r in api.ok("lobby", tokens[3])["rooms"]}
    assert room in {r["room"] for r in api.ok("lobby", tokens[0])["rooms"]}
    print("PASS two, three and four seats, invitation capacity and unrelated rooms")

    def view(i):
        result = api.ok("view", tokens[i], room=room)
        projection(result, i, names[:3])
        return result

    def act(i, cmd, **fields):
        prev = view(i)
        result = api.ok("action", tokens[i], room=room, rev=prev["rev"],
                        request=secrets.token_hex(16), cmd=cmd, **fields)
        projection(result, i, names[:3])
        assert result["rev"] == prev["rev"] + 1
        return result

    def reject(i, cmd, **fields):
        prev = view(i)
        api.denied("action", tokens[i], room=room, rev=prev["rev"],
                   request=secrets.token_hex(16), cmd=cmd, **fields)
        assert view(i) == prev

    reject(1, 'pass')
    for idx in range(3):
        passed=act(idx,'pass')
        assert passed['turn']==(idx+1)%3
        assert passed['log'][-1]==[names[idx], 'Passed the turn']
        assert view((idx+1)%3)['log']==passed['log']
    print('PASS authorized turn rotation and identical public event logs')
    start = view(0)
    assert len(start["hand"]) == 7
    assert all(view(i)["seats"] == start["seats"] for i in (1, 2))
    api.denied("view", tokens[1], room=room, seat=0)
    api.denied("action", tokens[3], room=room, rev=start["rev"],
               request=secrets.token_hex(16), cmd="draw")
    reject(1, "draw", seat=0)
    reject(0, "place", id=41, x=500, y=300, a=0, down=False)
    reject(0, "life", delta=True)
    reject(0, "hand", id=start["hand"][0], index=-1)
    reject(0, "turn", id=start["hand"][0])
    print("PASS per-account ownership, invalid actions and seat impersonation rejected")

    # Neither a stale nor a future revision can overwrite a more recent change.
    packet = dict(room=room, rev=start["rev"], request=secrets.token_hex(16), cmd="draw")
    api.denied("action", tokens[0], **dict(packet, rev=start["rev"] + 5))
    changed = api.ok("action", tokens[0], **packet)
    assert len(changed["hand"]) == 8
    api.denied("action", tokens[0], **packet)
    api.denied("action", tokens[0], **dict(packet, rev=changed["rev"]))
    api.denied("action", tokens[0], **dict(packet, request=secrets.token_hex(16)))
    assert view(0) == changed

    # The same request ID belongs to a different caller. Even if the
    # revision is corrected, a receipt must never replay the host response.
    api.denied("action", tokens[1], **packet)
    second = view(1)
    other = api.ok("action", tokens[1], **dict(packet, rev=changed["rev"]))
    projection(other, 1, names[:3])
    assert other["hand"][:-1] == second["hand"]
    assert view(0)["hand"] == changed["hand"]
    api.denied("action", tokens[1], **dict(packet, rev=other["rev"]))
    changed = view(0)
    print("PASS cross-seat request reuse exposes only the caller's own projection")

    def competing(i):
        return api.post("action", tokens[i], room=room, rev=changed["rev"],
                        request=secrets.token_hex(16), cmd="life", delta=1)

    with ThreadPoolExecutor(max_workers=2) as executor:
        results = list(executor.map(competing, (0, 1)))
    assert sum("error" in r for r in results) == 1
    assert view(0)["rev"] == changed["rev"] + 1
    print("PASS stale, future and duplicate messages, competing writers ordered once")

    card = changed["hand"][0]
    observer_before = view(1)
    act(0, "hand", id=card, index=3)
    observer_after = view(1)
    assert observer_after == dict(observer_before, rev=observer_before["rev"] + 1)
    assert view(0)["hand"][3] == card
    act(0, "place", id=card, x=500, y=300, a=0, down=True)
    assert view(1)["log"][-1] == ["Oak","Played face down"]
    reject(1, "flip", id=card)
    act(0, "turn", id=card)
    act(0, "counter", id=card, delta=1)
    for i in range(3):
        assert view(i)["seats"][0]["board"] == [
            dict(id=card if i == 0 else 0, x=500, y=300, a=90, down=True, count=1)]
    act(0, "place", id=card, x=510, y=320, a=90, down=True)
    assert view(1)["seats"][0]["board"][0]["count"] == 1
    act(0, "flip", id=card)
    assert view(1)["seats"][0]["board"][0]["id"] == card
    act(0, "discard", id=card)
    assert view(1)["seats"][0]["discard"] == [card]
    act(0, "hand", id=card, index=0)
    act(0, "reveal", id=card)
    assert view(2)["seats"][0]["reveal"] == [card]
    act(0, "hand", id=card, index=1)
    act(0, "place", id=card, x=450, y=350, a=0, down=True)
    act(1, "token", delta=1)
    assert view(2)["seats"][1]["tokens"] == 1
    assert 1 <= act(2, "roll")["seats"][2]["die"] <= 6
    act(1, "ping", target=2, x=230, y=300)
    assert view(0)["seats"][1]["ping"] == [2, 230, 300, view(0)["rev"]]
    act(1, "ping", target=-1, x=0, y=0)
    assert view(2)["seats"][1]["ping"] is None
    observer_before = view(2)
    act(0, "shuffle")
    assert view(2) == dict(observer_before, rev=observer_before["rev"] + 1)
    print("PASS exact response allowlists, face-down redaction, hand and public zones, counters, tokens, dice and pings")

    pending = act(0, "peek")
    assert pending["choice"] and not view(1)["choice"] and not view(2)["choice"]
    assert view(2) == dict(observer_before, rev=observer_before["rev"] + 2)
    reject(0, "draw")
    reject(1, "keep")
    old_session = tokens[0]
    api.ok("logout", old_session)
    api.denied("view", old_session, room=room)
    tokens[0] = api.ok("login", name=names[0], password=password[0])["token"]
    assert view(0) == pending
    act(1, "suspend")
    reject(0, "keep")
    reject(2, "roll")
    snapshots = [view(i) for i in range(3)]
    assert all(s["paused"] for s in snapshots)
    lobbies = [api.ok("lobby", token) for token in tokens]
    api.stop()
    api.start()
    assert [view(i) for i in range(3)] == snapshots
    assert [api.ok("lobby", token) for token in tokens] == lobbies
    api.denied("view", old_session, room=room)
    api.denied("view", tokens[3], room=room)
    act(1, "resume")
    act(0, "keep")
    api.denied("action", tokens[0], **dict(packet, rev=view(0)["rev"]))
    assert act(0, "draw")["hand"][-1] == pending["choice"]
    bottom = act(0, "peek")["choice"]
    act(0, "bottom")
    while view(0)["seats"][0]["deck"]:
        final = act(0, "draw")
    assert final["hand"][-1] == bottom
    reject(0, "draw")
    print("PASS logout and seat reclaim, pending choices, suspended hard restart, duplicate after restart, deck order, exhaustion and clean logs")


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("run without -O to enable assertions")
    with tempfile.TemporaryDirectory(prefix="hearth-wire-") as folder:
        league = League(folder)
        try:
            league.start()
            exercise(league)
        finally:
            league.stop()
