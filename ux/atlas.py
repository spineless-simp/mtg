#!/usr/bin/env python3
"""Install all public XMage training printings independently of any game or seat.

Run once before launching clients. Renderers use names.json locally and must
treat unknown and face-down objects as unillustrated. No on-demand searches.
"""
import hashlib
import json
from pathlib import Path
import sys
import time

if __package__:
    from .faces import fetch, save
else:
    from faces import fetch, save

CACHE = Path.home() / ".cache" / "hearth" / "ux2-faces"
# Fixed slot order. Mirrors the public CardSetInfo literals in provider/Setup.java.
PRINTINGS = (
    ("Swamp", "m10", "238"),
    ("Rat Colony", "dom", "101"),
    ("Seizan, Perverter of Truth", "chk", "143"),
    ("Dark Ritual", "mir", "116"),
    ("Disfigure", "zen", "87"),
    ("Surrakar Marauder", "zen", "113"),
    ("Child of Night", "m19", "89"),
    ("Diregraf Ghoul", "m19", "92"),
    ("Walking Corpse", "m19", "126"),
    ("Typhoid Rats", "frf", "89"),
    ("Vampire Nighthawk", "e02", "23"),
    ("Vampire Interloper", "e02", "22"),
    ("Sengir Vampire", "m12", "107"),
)


# Public samples for the offline crowd test. The first 18 are shared with UX1.
SAMPLES = (
    ("Lightning Bolt", "m10", "146"),
    ("Island", "znr", "381"),
    ("Birds of Paradise", "m12", "165"),
    ("Air Elemental", "m10", "42"),
    ("Serra Angel", "m13", "31"),
    ("Grave Titan", "m11", "97"),
    ("Mountain", "zen", "242a"),
    ("Ponder", "m12", "73"),
    ("Shivan Dragon", "m10", "156"),
    ("Elvish Mystic", "m14", "169"),
    ("Plains", "zen", "230a"),
    ("Forest", "zen", "246a"),
    ("Rancor", "m13", "185"),
    ("Baneslayer Angel", "m11", "7"),
    ("Inferno Titan", "m12", "147"),
    ("Frost Titan", "m12", "55"),
    ("Sun Titan", "m12", "39"),
    ("Llanowar Elves", "m12", "182"),
    ("Trostani, Selesnya's Voice", "rtr", "206"),
    ("Niv-Mizzet, Parun", "grn", "192"),
    ("Kenrith, the Returned King", "eld", "303"),
    ("Swiftfoot Boots", "m12", "219"),
    ("Zombie", "tm11", "3"),
    ("Goblin", "tm13", "6"),
    ("Saproling", "tdom", "11"),
    ("Soldier", "tm13", "3"),
    ("Rat", "teld", "6"),
)
ALL = PRINTINGS + SAMPLES


def encode(obj):
    return (json.dumps(obj, ensure_ascii=False, indent=2) + "\n").encode()


def catalog(root):
    path = root / "collection.json"
    if path.exists():
        data = path.read_bytes()
    else:
        # One batched metadata query. Do not retry errors or hammer a rate limit.
        stamp = root / ".request"
        if stamp.exists() and time.time() - stamp.stat().st_mtime < 31:
            raise ValueError("Wait 31 seconds before retrying the atlas download")
        stamp.touch()
        ids = [{"set": code, "collector_number": number} for _, code, number in ALL]
        data = fetch("https://api.scryfall.com/cards/collection", encode({"identifiers": ids}))
    records = json.loads(data)
    cards = {(c["set"], c["collector_number"]): c for c in records["data"]}
    for name, code, number in ALL:
        c = cards[code, number]
        if (c["name"], c["lang"], c["layout"], c["image_status"]) != (
                name, "en", "token" if code.startswith("t") else "normal", "highres_scan"):
            raise ValueError(f"Unexpected printing for {name}")
    if not path.exists():
        save(path, data)
    return cards


def install(root=CACHE):
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    cards = catalog(root)
    manifest = root / "manifest.json"
    old = json.loads(manifest.read_bytes()) if manifest.exists() else []
    entries = {item["id"]: item for item in old}
    source = root.parent / "ux1-faces"
    index = source / "manifest.json"
    practice = {c["id"]: c for c in json.loads(index.read_bytes())} if index.is_file() else {}
    mapping = {}
    for slot, (name, code, number) in enumerate(ALL, 1):
        mapping[name] = slot
        c = cards[code, number]
        path = root / f"{slot}.jpg"
        previous = entries.get(c["id"], {})
        if (previous.get("path") == path.name and path.is_file()
                and hashlib.sha256(path.read_bytes()).hexdigest() == previous.get("sha256")):
            continue
        url = c["image_uris"].get("large") or c["image_uris"]["display"]
        if not url.startswith("https://cards.scryfall.io/"):
            raise ValueError("Unexpected Scryfall image host")
        data = None
        cached = practice.get(c["id"])
        if cached and cached["path"] in {f"{n}.jpg" for n in range(1, 41)}:
            src = source / cached["path"]
            if src.is_file():
                raw = src.read_bytes()
                if hashlib.sha256(raw).hexdigest() == cached["sha256"]:
                    data = raw
        if data is None:
            data = fetch(url)
        if not data.startswith(b"\xff\xd8") or not data.endswith(b"\xff\xd9"):
            raise ValueError(f"Incomplete JPEG for {name}")
        entries[c["id"]] = dict(
            id=c["id"], name=name, slot=slot, printing=f"{code}:{number}",
            creator=c["artist"], path=path.name, source=url, catalog=c["scryfall_uri"],
            stress_only=slot > len(PRINTINGS),
            license="Copyright retained. Private Magic training cache only.",
            terms=["https://scryfall.com/docs/api",
                   "https://company.wizards.com/en/legal/fancontentpolicy"],
            attribution=f"Art by {c['artist']}. Magic: The Gathering © Wizards of the Coast, LLC.",
            redistribution=False, modifications="None. Original full-face JPEG.",
            sha256=hashlib.sha256(data).hexdigest())
        save(path, data)
        save(manifest, encode(sorted(entries.values(), key=lambda item: item["slot"])))
    live = {name: mapping[name] for name, _, _ in PRINTINGS}
    for filename, obj in (("names.json", live), ("stress.json", mapping)):
        path = root / filename
        if not path.exists() or path.read_bytes() != encode(obj):
            save(path, encode(obj))
    return mapping


if __name__ == "__main__":
    try:
        mapping = install()
        print(f"{len(PRINTINGS)} XMage scans and {len(SAMPLES)} crowd samples verified in {CACHE}")
    except (OSError, ValueError, KeyError) as error:
        sys.exit(f"Training atlas unavailable: {error}")
