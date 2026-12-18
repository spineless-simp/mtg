#!/usr/bin/env python3
"""Populate the private offline practice table. Never query a match or its deck."""
import hashlib
import json
import os
import sys
import tempfile
import time
from pathlib import Path
from urllib.request import Request, urlopen

CACHE = Path.home() / ".cache" / "hearth" / "ux1-faces"
# Fixed public presentation samples, independent of any opening hand or shuffle.
PRINTS = """
m10:146 znr:381 m12:165 2xm:270 m13:31 m11:97 zen:242a m12:73 m10:156 m14:169
m11:12 zen:238a m11:58 m12:182 m12:106 m11:192 m13:147 zen:230a m13:112 m10:42
m10:184 m12:39 m11:168 m10:100 m11:127 zen:246a m12:55 m12:27 m12:95 m10:1
m11:7 m13:193 m12:147 m11:70 m11:175 m13:185 m14:195 m12:140 m12:65 m11:102
""".split()


def save(path, data):
    f = tempfile.NamedTemporaryFile(dir=path.parent, delete=False)
    temp = Path(f.name)
    try:
        with f:
            f.write(data)
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


def fetch(url, body=None):
    mime = "application/json" if body else "image/jpeg"
    headers = {"User-Agent": "HearthPractice/1.0", "Accept": mime}
    if body:
        headers["Content-Type"] = mime
    with urlopen(Request(url, body, headers), timeout=25) as response:
        if response.headers.get_content_type() != mime:
            raise ValueError("Unexpected response type from Scryfall")
        return response.read()


def catalog():
    path = CACHE / "collection.json"
    if path.exists():
        raw = path.read_bytes()
    else:
        # Single request per installation. Respect the endpoint's 500ms limit
        # even when someone reruns after a failed request, and stop on 429.
        stamp = CACHE / ".request"
        if stamp.exists() and time.time() - stamp.stat().st_mtime < 31:
            raise ValueError("Please wait 31 seconds before retrying Scryfall.")
        stamp.touch()
        ids = [dict(zip(("set", "collector_number"), p.split(":"))) for p in PRINTS]
        raw = fetch("https://api.scryfall.com/cards/collection",
                    json.dumps({"identifiers": ids}).encode())
    cards = {c["set"] + ":" + c["collector_number"]: c for c in json.loads(raw)["data"]}
    for key in PRINTS:
        card = cards[key]
        if (card["lang"], card["layout"], card["image_status"]) != ("en", "normal", "highres_scan"):
            raise ValueError(f"Expected a single-face English scan for {key}")
    if not path.exists():
        save(path, raw)
    return cards


def main():
    CACHE.mkdir(mode=0o700, parents=True, exist_ok=True)
    cards = catalog()
    manifest = CACHE / "manifest.json"
    previous = json.loads(manifest.read_bytes()) if manifest.exists() else []
    assets = {item["id"]: item for item in previous}
    for n, key in enumerate(PRINTS, 1):
        c = cards[key]
        url = c["image_uris"].get("large") or c["image_uris"]["display"]
        if not url.startswith("https://cards.scryfall.io/"):
            raise ValueError("Unexpected card image host")
        path = CACHE / f"{n}.jpg"
        old = assets.get(c["id"], {})
        if (path.is_file() and old.get("path") == path.name and
                hashlib.sha256(path.read_bytes()).hexdigest() == old.get("sha256")):
            continue
        data = fetch(url)
        if not data.startswith(b"\xff\xd8") or not data.endswith(b"\xff\xd9"):
            raise ValueError(f"Incomplete JPEG for {key}")
        item = dict(id=c["id"], name=c["name"], printing=key, path=path.name,
                    creator=c["artist"], source=url, catalog=c["scryfall_uri"],
                    terms=["https://scryfall.com/docs/api",
                           "https://company.wizards.com/en/legal/fancontentpolicy"],
                    attribution=f"Art by {c['artist']}. Magic: The Gathering © Wizards of the Coast, LLC.",
                    license="Copyright retained. Private Magic practice cache only.",
                    redistribution=False, modifications="None. Original full-face JPEG.",
                    sha256=hashlib.sha256(data).hexdigest())
        save(path, data)
        assets[c["id"]] = item
        entries = [assets[cards[k]["id"]] for k in PRINTS if cards[k]["id"] in assets]
        save(manifest, (json.dumps(entries, indent=2, ensure_ascii=False) + "\n").encode())
        print(f"Cached {n}/{len(PRINTS)}", flush=True)
    print(f"{len(PRINTS)} practice scans verified in {CACHE}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError) as error:
        sys.exit(f"Private practice cache unavailable: {error}")
