"""Offline checks against three MTGJSON set files. No artwork or network access."""
import hashlib
import json
from pathlib import Path
import sys


def gtin(value):
    if not (value.isascii() and value.isdigit() and len(value) in (12, 13)):
        raise ValueError(value)
    if sum(int(d) * (1 if i % 2 == 0 else 3) for i, d in enumerate(reversed(value))) % 10:
        raise ValueError(value)
    return value.zfill(14)


def audit(folder):
    assert gtin("653569993414") == gtin("0653569993414")
    for bad in ["195166134537", " 195166134536", "19516613453X"]:
        try:
            gtin(bad)
        except ValueError:
            continue
        raise AssertionError(bad)
    for code, barcode, kind, expected, products in [
        ("SCD", "195166134536", "Commander Deck", (99, 1, 0), 5),
        ("WOE", "195166232324", "Starter Kit", (60, 0, 0), 1),
        ("MD1", "653569993414", "Modern Event Deck", (60, 0, 15), 1),
    ]:
        raw = (folder / (code + ".json")).read_bytes()
        data = json.loads(raw)
        print(code, gtin(barcode), data["meta"]["version"], hashlib.sha256(raw).hexdigest())
        table = data["data"]
        sealed = {p["uuid"]: p for p in table["sealedProduct"]}
        decks = [d for d in table["decks"] if d["type"] == kind]
        assert len(decks) == (2 if code == "WOE" else products)
        ids = set()
        for deck in decks:
            uid, = deck["sealedProductUuids"]
            ids.add(uid)
            assert any(ref["name"] == deck["name"] and ref["set"].upper() == code
                       for ref in sealed[uid]["contents"]["deck"])
            counts = tuple(sum(c["count"] for c in deck[z])
                           for z in ("mainBoard", "commander", "sideBoard"))
            assert counts == expected
            print(" ", uid, deck["name"], counts)
        assert len(ids) == products


if __name__ == "__main__":
    audit(Path(sys.argv[1]))
