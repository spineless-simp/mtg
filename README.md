# Hearth

A native C++20 / SDL3 / OpenGL 3.3 tabletop **Magic: The Gathering** client backed by a local HTTPS room supervisor (Python) and an **XMage 1.4.63V2** Java rules bridge.

> **Current status:** UX1 (standalone practice table) accepted (`ux1-playtest`). **UX2** (multiplayer Commander tables, animations, settings, phase bar, history drawer) is on branch `ux2`, awaiting live playtest review.

---

## Architecture

```text
┌─────────────────────────────┐      HTTPS (loopback + pinned cert)      ┌──────────────────────────────┐
│  Native Client (C++20)      │ ◄──────────────────────────────────────► │  Room Supervisor (Python)    │
│  ux/multi.cpp               │      Authenticated per-seat views        │  league/server.py            │
│  - SDL3 / OpenGL 3.3        │      & legal actions / plans / pace      │  league/engine.py            │
│  - ux/render.hpp, scene.*   │                                          │  league/priority.py          │
│  - ux/layout.hpp            │                                          │  league/launch.py            │
│  - ux/anim.hpp              │                                          │  SQLite journal + replay     │
│  - ux/images.hpp (Scryfall) │                                          └──────────────┬───────────────┘
│  - card_audio.hpp           │                                                         │ stdin/stdout JSON
└─────────────────────────────┘                                          ┌──────────────▼───────────────┐
                                                                         │  Rules Engine Bridge (Java)  │
                                                                         │  provider/Bridge.java        │
                                                                         │  provider/Project.java       │
                                                                         │  provider/Setup.java         │
                                                                         │  provider/ReplayIds.java     │
                                                                         │  XMage 1.4.63V2 jars         │
                                                                         └──────────────────────────────┘
```

| Path | Responsibility |
| --- | --- |
| `ux/` | Native OpenGL 3.3 renderer (`render.hpp`, `scene.vert`/`frag`), full-height table layout (`layout.hpp`), interruptible animations (`anim.hpp`), multiplayer client & main menu (`multi.cpp`), standalone practice client (`practice.cpp`), private Scryfall face cache helpers (`faces.py`, `precons.py`), persistent menu launcher (`menu_launch.py`), room launcher (`room_launch.py`), and crowded stress fixture (`stress.py`). |
| `league/` | Local loopback HTTPS room server (`server.py`), XMage JVM supervisor & journal replay (`engine.py`), private priority plans/stops/assisted `autoMana` (`priority.py`), and automated protocol/rules tests. |
| `provider/` | Java adapter bridging XMage 1.4.63V2 (`Bridge.java`, `Project.java`, `Setup.java`, `ReplayIds.java`), rebuild script (`provider/build`), and package allowlist checker (`verify_package.py`). |
| `assets/` | CC0 table textures (Poly Haven leather & rosewood) and recorded card cues (Kenney Casino Audio). No Magic artwork is stored in Git. |
| `build/P3.10/` | Checked-in compiled Java bridge classes and `ids.jar`, plus the historical P3.10 client build. |
| `tests/` | UX2 geometry, controls, pending-stack, animation, settings, Starter Commander feedback probes (`test_ux2_feedback.py`), seat privacy/counts, and offscreen SDL/OpenGL input/reconnect smoke tests. |
| `table`, `practice`, `playtest` | Top-level launchers for UX2 multiplayer, UX1 practice, and the earlier P3.10 client. |

### Key privacy & rules boundaries
- Each seat receives only its own authenticated view from `provider/Project.java` (never other players' hands, library order, or hidden face-down identities).
- Private Scryfall scans, MTGJSON decklists, match SQLite journals, and PNG captures stay outside Git under `~/.cache/hearth/` and `${XDG_STATE_HOME:-~/.local/state}/hearth/`.
- Hearth is unofficial Fan Content permitted under the Wizards of the Coast Fan Content Policy.

---

## Prerequisites

### Linux (CachyOS / Arch / Debian / Ubuntu)
- **Compiler & build tools:** `g++` (C++20), `make`, `pkg-config`, Python 3
- **Client libraries:** `SDL3`, `SDL3_ttf`, `GLEW`, `OpenGL 3.3`, `libturbojpeg`, `libcurl`, `jsoncpp`
- **Fonts:** DejaVu Sans & Serif (`/usr/share/fonts/TTF/` or `/usr/share/fonts/truetype/dejavu/`)
- **Rules engine (for enforced games):** Java runtime (`java`) and XMage 1.4.63V2 jars in `~/.cache/hearth/xmage-1.4.63V2` (override with `XMAGE_LIB`; see [provider/README.md](provider/README.md)). A JDK (`javac`) is only needed when rebuilding `provider/*.java` via `./provider/build`.

### Windows (x64)
Prebuilt Windows binaries are produced via GitHub Actions ([`.github/workflows/windows.yml`](.github/workflows/windows.yml)) using MSYS2 (`UCRT64`) because this Linux dev workstation does not have a MinGW cross-compiler or Windows SDK libraries installed.

1. Open the repository's **Actions** tab on GitHub, select the **Windows Build** workflow, and download the **`hearth-windows-x64`** artifact zip (contains `hearth.exe`, `hearth-practice.exe`, bundled runtime DLLs, `assets/`, `ux/scene.*`, compiled Java bridge, and `league/`).
2. Or build locally in an **MSYS2 UCRT64** shell:
   ```sh
   pacman -S mingw-w64-ucrt-x86_64-{gcc,pkgconf,sdl3,sdl3-ttf,glew,libjpeg-turbo,curl,jsoncpp}
   g++ -std=c++20 -O2 -Wall -Wextra -pthread ux/multi.cpp -o hearth.exe \
     $(pkg-config --cflags --libs sdl3 sdl3-ttf glew libturbojpeg libcurl jsoncpp) -lopengl32 -lws2_32
   g++ -std=c++20 -O2 -Wall -Wextra -pthread ux/practice.cpp -o hearth-practice.exe \
     $(pkg-config --cflags --libs sdl3 sdl3-ttf glew libturbojpeg) -lopengl32
   ```
3. Windows uses bundled `assets/fonts/` if present, otherwise falls back to `georgia.ttf`, `segoeui.ttf`, or `arial.ttf` under `C:\Windows\Fonts\`. Client settings are stored in `%APPDATA%\hearth\settings.json`.
4. Note: Cross-platform Windows end-to-end playtesting is still an open UX5 verification item.

---

## How to Run

From the repository root on Linux:

| Command | Mode |
| --- | --- |
| `./table` | Opens the **Main Menu** to **Create**, **Join** (by invite code), or **Resume** persistent games. Games pause automatically on disconnect, allow only original players to rejoin, and play an animated **D20 dice roll** to determine turn order at game start. |
| `./table --four` | Fresh 4-player XMage **Starter Commander** game (*Draconic Destruction*, *First Flight*, *Grave Danger*, *Token Triumph*) as Maple vs. 3 bots. |
| `./table --two` / `./table --three` | Same with 2 or 3 seats. |
| `./table --four --humans` | Independent authenticated local windows for each seat (works with `--two` / `--three`). |
| `./table --four --training` | Earlier Rat Colony / Swamp training decks. |
| `./table --four --manual` | Free-play server-authorized table (no enforced rules). |
| `./table --stress` | Read-only 185-object crowded layout stress view. |
| `./table --four --restart` | Restart only the local HTTPS service for that matching mode. |
| `./practice` | Standalone UX1 40-card practice table (no rules or engine). |
| `./playtest --tabletop` | Historical P3.10 client. |

On first launch, `ux/precons.py` (for Starter Commander) or `ux/faces.py` (for practice/training) caches official Scryfall card scans privately under `~/.cache/hearth/`. Once populated, tables work offline.

### Hosting for Friends (Tailscale Funnel — no Tailscale required for friends)

Only your server needs Python — `ux/host_server.py` automatically downloads and SHA-256-verifies a portable OpenJDK 27 JRE (if system Java 27+ is missing on Linux x86_64/aarch64), the pinned XMage 1.4.63V2 server JARs, and the Starter Commander deck cache on first launch (pass `--no-bootstrap` to skip). Friends only need a browser (or the native client `hearth --remote` / `hearth.exe --remote`) — no Tailscale, port forwarding, Java, or XMage needed on their machines.

1. On your server:
   ```sh
   python3 -B ux/host_server.py --port 8443
   # In a second terminal (exposes ONLY port 8443 publicly with automatic HTTPS):
   tailscale funnel --bg 8443
   ```
   The server prints your **Registration code** (also retrievable anytime with `python3 -B ux/host_server.py --print-invite`). It binds to `127.0.0.1` by default and refuses plain HTTP on non-loopback addresses without `--tls`.
2. Share your `https://<host>.<tailnet>.ts.net` URL and registration code with friends.
3. **Play in any browser (recommended — zero installs, works on Windows/Mac/Linux/tablets):**
   Open **`https://warehouse.tail143142.ts.net/`** (served straight from `web/` and `assets/` on the same origin by `ux/host_server.py`). Enter a username, password (8+ chars), and the **Server Code**, then click **Register** (**Sign In** on later visits). Built-in server decks live on the host (`~/.local/state/hearth/server/decks/` + Starter Commander cache) and are listed automatically via `op: "decks"`. Each player's browser loads card faces directly from Scryfall and plays the bundled Kenney Casino Audio cues.
   - *(The native desktop client `./build/UX2/hearth` / `hearth.exe` also still works against the exact same server URL.)*

---

## Controls

- **Board & hand:**
  - Drag a card from the left hand rail onto your playmat to play/cast it; drag up/down inside the rail to reorder.
  - Click a legal land/permanent to activate/tap it; **right-click** (or **`I`**) to inspect any public face.
  - Click a player's header or open playmat to focus that seat (**`Esc`** returns to all players).
  - Click **Command**, **Grave**, or **Exile** in a seat's zone rail to browse its cards.
  - Mouse wheel over the left hand rail adjusts spacing; over the action panel pages choices; over the history drawer scrolls history.
- **Turn & actions:**
  - **`Space`** or the lower-right advance button (`To combat` / `Continue`) advances ordinary priority; **`Tab`** toggles the full legal choice list for hard-to-reach sources; **`1–4`** pick visible choices.
  - **Center bar:** click an upcoming phase pill (**`Upk Draw M1 Cbt Atk Blk Dmg M2 End Pass`**) to jump ahead (skips combat cleanly when the stack is empty and full control is off); **right-click** a pill to toggle a stop dot.
  - **History drawer:** click the live action ticker or **`Log · N`** (or press **`H`**) to slide out the full live game history (`Esc` or `×` closes).
  - **Respond flow:** When the server strictly verifies you have a legal non-mana response to a pending spell/ability, the card expands to center screen with a countdown (`5s` default, adjustable in **Settings**). Press **`R`** / click **Respond** to hold priority, or **`Space`** / wait for expiry to pass.
  - **Drag to attack / block:** Drag a legal creature upward toward an opponent during `Select attackers` or `Select blockers` (shows a targeting arrow).
  - **Settings:** click **`Settings · O`** (always visible in-game, top-right when focused) or press **`O`** / **`F2`** to adjust **Animation speed** (`0.5×`–`2×`), **Motion style** (`Natural` / `Reduced` / `Instant`, **`M`**), live **Turn speed** (`Instant`–`Slow`), **Audio volume** (**`V`**), **Respond timer** (`Off` / `3s`–`12s`), and **Opponent mats** (`Tabletop` 180° / `Upright`).
  - **`L`** toggles disconnect/reconnect on a single client; **`F11`** toggles fullscreen; **`E`** toggles token grouping.

---

## Building & Testing

```sh
# Rebuild the Java rules bridge after editing provider/*.java
./provider/build

# Quick UX2 client build + layout & atlas tests
make -f ux2.mk check

# Full UX2 integration suite (controls, pending stack, animations, seats, offscreen SDL input/reconnect)
make -f ux2.mk integration

# UX2 Starter Commander playtest feedback probe (real XMage checks)
python3 -B tests/test_ux2_feedback.py

# UX1 practice checks
make -f ux1.mk check

# Full P1/P2/P3/bridge/manifest integrity suite
./release-check
```

See [UX.md](UX.md), [STATUS.md](STATUS.md), and [HANDOFF.md](HANDOFF.md) for current gate status, playtest notes, and known limitations.
