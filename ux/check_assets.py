"""Check packaged practice assets against their license inventories."""
import hashlib
import json
from pathlib import Path

root = Path("assets")
table = json.loads((root / "table/manifest.json").read_text())
audio = json.loads((root / "audio/manifest.json").read_text())
assert audio["redistribution_permitted"] and audio["license"] == "CC0-1.0"
assert all(x["redistribution"] and x["license"] == "CC0-1.0" for x in table)
expected = set()
for entry in table + audio["assets"]:
    path = Path(entry["path"])
    assert path not in expected and path.resolve().is_relative_to(root.resolve())
    assert hashlib.sha256(path.read_bytes()).hexdigest() == entry["sha256"], path
    expected.add(path)
assert expected == {p for p in root.rglob("*") if p.is_file() and p.name != "manifest.json"}
print(f"PASS {len(expected)} CC0 textures and recordings, no extra media")
