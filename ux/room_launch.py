"""Use the existing isolated room supervisor and seat credential pipes."""
import argparse
import functools
import os
from pathlib import Path
import signal
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "league"))
import launch
import engine

parser = argparse.ArgumentParser(description=__doc__)
sizes = parser.add_mutually_exclusive_group()
for n, word in enumerate(("two","three","four"), 2):
    sizes.add_argument("--"+word, dest="count", action="store_const", const=n)
parser.set_defaults(count=4)
modes = parser.add_mutually_exclusive_group()
modes.add_argument("--manual", action="store_true", help="Free play with separate local clients")
modes.add_argument("--humans", action="store_true", help="One authenticated Commander window per player")
parser.add_argument("--training", action="store_true", help="Use the original Rat Colony training lists")
parser.add_argument("--restart", action="store_true")
args = parser.parse_args()
size = args.count
key = ["two","three","four"][size-2]
mode = "manual" if args.manual else "humans" if args.humans else "bots"
starter = None if args.training or args.manual else Path.home()/".cache/hearth/scd/decks.txt"
if starter:
    mode += "-scd"
os.environ["XDG_STATE_HOME"] = str(Path(os.environ.get("XDG_STATE_HOME") or Path.home()/".local/state") / "ux2" / mode)
launch.CLIENT = root / "build/UX2/hearth"
signal.signal(signal.SIGTERM, signal.default_int_handler)

class Multiplayer(launch.Table):
    def automatic(self, size, rules=None, house=None):
        if args.manual:
            return super().automatic(size)
        return super().automatic(size if args.humans else 1, ("commander", False))

launch.Table = Multiplayer
engine.Provider = functools.partial(engine.Provider, seats=size, starter=starter)
sys.argv = [sys.argv[0], "--"+key] + (["--restart"] if args.restart else [])
try:
    launch.run()
except (OSError, RuntimeError, ValueError, launch.Denied) as exc:
    sys.exit(str(exc))
except KeyboardInterrupt:
    sys.exit(130)
