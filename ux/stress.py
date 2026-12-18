#!/usr/bin/env python3
"""Print one deterministic, offline Commander layout fixture as a seat projection.

The schema follows provider/Project.java and league/server.py project(). Each
board item has a unique synthetic public ID. An attachment's optional "parent"
is its host ID. "token", "counters", "sick", "tapped" and "pt" distinguish
otherwise-identical objects. "command" holds cards physically in the command
zone. "commanders" holds tax and damage dealt to each listed seat.

The top-level "stress" flag means there is no transport or authority. This is a
static layout sample, never a replay, game decision, reward or log of outcomes.
Only the local hand is present. No draw order or other private zones exist.
Run ux/atlas.py once to prepare the public scans and printed characteristics.
"""
import json
from pathlib import Path
import sys

CACHE = Path.home() / ".cache" / "hearth" / "ux2-faces"
PLAYERS = ("Maple", "Cedar", "Birch", "Pine")


def fixture(root=CACHE):
    # No network operations or game files. Slots are fixed by ux/atlas.py.
    slots = json.loads((root / "stress.json").read_bytes())
    rows = json.loads((root / "collection.json").read_bytes())["data"]
    catalog = {slots[c["name"]]: c for c in rows if c["name"] in slots}
    serial = 0

    def card(slot, *, tapped=False, sick=False, plus=0, parent=None):
        nonlocal serial
        serial += 1
        c = catalog[slot]
        result = dict(id=f"{serial:04x}0000-0000-4000-8000-000000000000",
                      name=c["name"], text=c.get("oracle_text", ""),
                      cost=c.get("mana_cost", ""), type=c["type_line"],
                      down=False, tapped=tapped, sick=sick, damage=0, pt="",
                      token=c["layout"] == "token", counters={})
        if "power" in c:
            result["pt"] = f"{int(c['power']) + plus}/{int(c['toughness']) + plus}"
        if plus:
            result["counters"]["+1/+1"] = plus
        if parent:
            result["parent"] = parent["id"]
            if c["name"] == "Rancor":
                power, toughness = parent["pt"].split("/")
                parent["pt"] = f"{int(power) + 2}/{toughness}"
        return result

    def army(slot, count):
        # Four distinct states must survive collapsing the identical tokens.
        return ([card(slot) for _ in range(count - 7)]
                + [card(slot, tapped=True) for _ in range(4)]
                + [card(slot, sick=True) for _ in range(2)]
                + [card(slot, plus=2)])

    def lands(*numbers):
        return [card(slot, tapped=i < 3) for i, slot in enumerate(numbers)]

    hand = [card(i) for i in (14, 25, 6, 12, 23, 1, 18, 20, 4, 21, 13, 24, 5, 15, 28, 31, 8, 9)]
    angel = card(27, plus=2)
    maple = [angel, card(35, parent=angel), card(26, parent=angel), card(16),
             card(22, tapped=True), card(29), card(35), card(30, plus=1),
             *army(39, 26), *lands(1, 15, 20, 24, 25, 24, 25, 15, 1, 20)]
    cedar = [card(19), card(35), card(10), card(11, tapped=True), card(12),
             card(13, plus=2), *army(36, 20), *army(40, 15), *lands(*([1] * 8))]
    serra = card(18)
    birch = [serra, card(26, parent=serra), card(35), card(23), card(27),
             card(30, tapped=True), card(31, sick=True), *army(38, 34),
             *lands(24, 25, 25, 24, 25, 24, 25, 24, 25)]
    dragon = card(22)
    pine = [dragon, card(35, parent=dragon), card(35), card(28), card(29),
            *army(37, 29), *lands(15, 20, 15, 20, 15, 20, 15, 20)]
    seats = []
    for i, board in enumerate((maple, cedar, birch, pine)):
        command = [card((34, 3, 32, 33)[i])]
        plays = (2, 1, 3, 2)[i]
        recipient = (i + 1) % 4
        damage = dict(seat=recipient, name=PLAYERS[recipient], amount=(10, 6, 4, 5)[i])
        commander = dict(seat=i, ordinal=0, plays=plays, tax=2 * plays, damage=[damage])
        discard = [card(n) for n in ((7, 10), (4, 5, 8), (24, 25), (21, 14))[i]]
        exile = [card(n) for n in ((17,), (9,), (25,), (20,))[i]]
        size = (len(hand), 7, 5, 9)[i]
        library = 99 - size - len(discard) - len(exile) - sum(not c["token"] for c in board)
        seats.append(dict(name=PLAYERS[i], life=(32, 24, 51, 29)[i], deck=library,
                          hand=size, board=board, command=command, commanders=[commander],
                          discard=discard, exile=exile, lost=False, counters={},
                          mana=dict(W=0, U=0, B=2 if i == 1 else 0, R=0, G=0, C=0)))
    return dict(stress=True, engine="Ready", format="commander", quick=False,
                capacity=4, humans=4, me=0, rev=1, sequence=1, paused=False,
                seats=seats, hand=hand, actor=1, active=1, prioritySeat=1,
                priority={"open": True, "pass": False, "version": 0},
                turn=50, phase="Precombat Main", combat=[], stack=[], history=[], result="")


if __name__ == "__main__":
    try:
        print(json.dumps(fixture(), ensure_ascii=False, separators=(",", ":")))
    except (OSError, ValueError, KeyError) as error:
        sys.exit(f"Prepare the public training catalog with python3 ux/atlas.py. {error}")
