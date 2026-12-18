"""Offline regression checks for the XMage training image catalog."""
import json
from pathlib import Path
import re
import tempfile
import unittest
from unittest.mock import patch

if __package__:
    from . import atlas, stress
else:
    import atlas, stress


class AtlasTest(unittest.TestCase):
    def test_provider_coverage(self):
        source = (Path(__file__).resolve().parents[1] / "provider/Setup.java").read_text()
        literals = re.findall(r'new CardSetInfo\(\s*"([^"]+)",\s*"([^"]+)",\s*"([^"]+)"', source)
        self.assertEqual({(name, code.lower(), num) for name, code, num in literals},
                         set(atlas.PRINTINGS))

    def test_full_catalog_offline_and_repair(self):
        rows = [dict(id=code + num, name=name, set=code, collector_number=num,
                     lang="en", layout="token" if code.startswith("t") else "normal",
                     image_status="highres_scan",
                     image_uris={"large": "https://cards.scryfall.io/" + code + num},
                     artist="Example", scryfall_uri="https://scryfall.com/")
                for name, code, num in atlas.ALL]

        def mock_fetch(url, body=None):
            if body is None:
                return b"\xff\xd8" + url.encode() + b"\xff\xd9"
            self.assertEqual(url, "https://api.scryfall.com/cards/collection")
            self.assertEqual(json.loads(body), {"identifiers": [
                {"set": c["set"], "collector_number": c["collector_number"]} for c in rows]})
            return atlas.encode({"data": rows[::-1]})

        with tempfile.TemporaryDirectory() as tmp, patch.object(atlas, "fetch", side_effect=mock_fetch) as fetch:
            root = Path(tmp)
            mapping = atlas.install(root)
            self.assertEqual(fetch.call_count, 1 + len(rows))
            self.assertEqual(mapping, {c["name"]: n for n, c in enumerate(rows, 1)})
            self.assertEqual(json.loads((root / "stress.json").read_bytes()), mapping)
            self.assertEqual(json.loads((root / "names.json").read_bytes()),
                             {name: mapping[name] for name, _, _ in atlas.PRINTINGS})
            manifest = (root / "manifest.json").read_bytes()
            self.assertEqual([c["name"] for c in json.loads(manifest)], list(mapping))
            fetch.reset_mock()
            self.assertEqual(atlas.install(root), mapping)
            fetch.assert_not_called()
            (root / "3.jpg").write_bytes(b"damaged")
            atlas.install(root)
            fetch.assert_called_once_with(rows[2]["image_uris"]["large"])
            self.assertEqual((root / "manifest.json").read_bytes(), manifest)

    def test_crowd_fixture_is_local_and_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(atlas, "fetch") as fetch:
            root = Path(tmp)
            names = {name: n for n, (name, _, _) in enumerate(atlas.ALL, 1)}
            rows = [dict(name=name, type_line="Example", power="2", toughness="2",
                         layout="token" if code.startswith("t") else "normal")
                    for name, code, _ in atlas.ALL]
            (root / "stress.json").write_bytes(atlas.encode(names))
            (root / "collection.json").write_bytes(atlas.encode({"data": rows[::-1]}))
            view = stress.fixture(root)
            self.assertEqual(stress.fixture(root), view)
            fetch.assert_not_called()
            self.assertTrue(view["stress"])
            self.assertNotIn("prompt", view)
            self.assertEqual((view["me"], len(view["hand"]), len(view["seats"])), (0, 18, 4))
            objects = list(view["hand"])
            total = tokens = attachments = 0
            for seat in view["seats"]:
                self.assertIsInstance(seat["hand"], int)
                self.assertIsInstance(seat["deck"], int)
                commander, = seat["commanders"]
                self.assertEqual(commander["tax"], 2 * commander["plays"])
                self.assertTrue(commander["damage"])
                for zone in ("board", "command", "discard", "exile"):
                    objects.extend(seat[zone])
                ids = {c["id"] for c in seat["board"]}
                total += len(ids)
                for c in seat["board"]:
                    tokens += int(c["token"])
                    if "parent" in c:
                        self.assertIn(c["parent"], ids)
                        attachments += 1
            self.assertEqual((total, tokens, attachments), (185, 124, 4))
            self.assertEqual(len({c["id"] for c in objects}), len(objects))
            self.assertTrue(all(c["name"] in names for c in objects))

    def test_mismatched_metadata_rejected(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(atlas, "fetch") as fetch:
            root = Path(tmp)
            (root / "collection.json").write_bytes(atlas.encode({"data": [
                dict(set="m10", collector_number="238", name="Wrong", lang="en",
                     layout="normal", image_status="highres_scan")]}))
            with self.assertRaises(ValueError):
                atlas.install(root)
            fetch.assert_not_called()
            self.assertFalse((root / "names.json").exists())


if __name__ == "__main__":
    unittest.main()
