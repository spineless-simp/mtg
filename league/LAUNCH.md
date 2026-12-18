# Hearth P3.10 playtest

Run from the project root. Use one launcher at a time for each saved mode. All clients connect over local HTTPS. These accounts, numbered manual decks and engine practice games grant no collection items or rewards.

| Command | What opens |
| --- | --- |
| `./playtest --priority` | Fresh shuffled game with the same rules as `--tabletop` and separate archives. Add `--humans` for three local players. |
| `./playtest --tabletop` | Fresh 60-card game against two bots, 20 life and an empty battlefield. You start in solo practice. Add `--humans` for three local seats. |
| `./playtest --commander` | Full Commander with two bots. Add `--humans` for three local clients. |
| `./playtest --constructed` | Full 60-card Rat Colony test. Also supports `--humans`. |
| `./playtest --casual --life 25 --hand 5` | Manual three-seat house table. Defaults are 40 life and seven cards. Repeat settings on relaunch. |
| `./playtest --three` | Free manual table. |

Enforced games support the supplied mono-black training lists only. XMage handles validation, mulligans, priority, payment, combat and results. Commander uses Seizan. Arbitrary deck imports, concession, house overrides and takebacks in enforced games are unavailable. All three boards remain visible. Pings and automatic camera switching are manual-table features. No provider is required in either manual mode.

## Playing from the table

Keep or mulligan in the center of the table. Assisted play passes quiet priority opportunities, including upkeep or draw when there is nothing relevant to do. Your main phases remain available. If you stop on the draw step, click or drag a highlighted land to combine entering Main 1 with playing that land. An intervening decision cancels this gesture. Tap a Swamp for mana or drag a highlighted spell onto the table and choose the lands to pay. Fixed costs use floating black mana. Escape cancels an uncommitted cast where XMage offers cancellation. Right-click inspects a card. V shows all actions.

| Control | Action |
| --- | --- |
| Go to, G or E | Choose a destination, go to combat or yield through the turn. A new spell or trigger, a requested stop or a required choice interrupts the shortcut. |
| Stop | Tap a step to toggle a private one-use stop. A plus means next turn. After blocks means before damage, if that step occurs. |
| Space or controller A on Pass | Pass once. When someone else has priority, use Pass when asked on the visible stack to pass early. |
| Pass these or P | Yield to the current stack while it stays within the known sequence. Inspect stack shows individual effects. Pass repeats authorizes a matching ability from the same source. |
| Hold up, H or left bumper | Revoke automatic passes and ask for the next available priority. X cancels the current plan. Neither rewinds play. |
| Keep priority or K | Before casting, keep control after the next cast. Full ctrl or F switches to manual priority. Keys remaps the keyboard controls and Hold bumper. |
| Enter | Confirm attacks or blocks. Drag attackers onto an opponent and blockers onto attackers. Click a declared creature to withdraw it before confirming. |

**Three short tests**

Use `./playtest --tabletop` or `./playtest --priority`. Both start from scratch. Cards vary each game.

1. Keep seven. Watch for the eighth card to move into your hand. The mint DRAWN marker identifies the exact card, including a duplicate. Playing a land will reduce the count again.
2. Play a land and end your turn. Watch the opponents’ cards, attacks, blocks and life changes appear one at a time. The gold highlight points to the player and card when still in play. Pause, Next and Skip affect only this display. The live stack and controls remain available. Use Hold up to request priority.
3. Tap a land to pay for a spell, or attack with a creature. It normally stays tapped during opponents’ turns. Look for the mint UNTAPPED marker on your next turn. Diregraf Ghoul enters tapped.

The presentation can trail the live board when several plays happen together. The turn number in the Plays panel identifies the turn being shown. The current player and current priority are always shown on the live table. The last 48 presentation events are retained per seat. Other players never receive your private draw marker.

The game has no response clock. The authority asks XMage for each legal decision. See [Comprehensive Rules 117 and 733, effective November 6, 2026](https://media.wizards.com/2026/downloads/MagicCompRules%2020261106.txt) for priority, resolution and shortcuts. Assisted passes, private stops and the post-cast default are table controls. They do not change what XMage allows.

Closing and relaunching archives the previous playtest and creates a fresh shuffled game. Settings carry over unless you append `--reset`. A running game's `--restart` reconnects its existing clients. The old `--scenario` and `--quick` commands now start ordinary games. The separate account lobby retains its rooms.

On a casual table the actor can request an undo of the latest life, token, counter, rotation or turn change. All other seats must approve. Any decline ends the vote. Drawing, peeking, revealing, moving cards, rolling and shuffling cannot be undone. A revealed card stays known.

## Free table controls

From the repository root run `./playtest --three`. Maple, Cedar and Birch each sign in independently and sit together. The launcher stays running until the last client closes. Run the same command again for a new room. Use `--two` or `--four` instead for separate groups.

- To test durable recovery, make a private choice pending, then run `./playtest --three --restart` from a second terminal. Only this group's server restarts. The windows stay open and the certificate, database and port stay the same.
- To begin with untouched accounts, first close the group's windows and run `./playtest --three --reset`. The previous group is archived under a new name. No database commands are necessary.
- To try registration, sign-in and private invitations, run `./playtest --lobby` from a terminal. Register a test name with a disposable password of at least eight bytes. Create a room, then use the terminal again to register another test player. Choose Join and paste the host's private invitation into the hidden prompt. Each player opens a separate window. Keep invitation text private. Choose Q to finish opening windows, then close the windows to exit. Relaunch and sign in to see existing rooms by number. Use the same restart or reset flags with `--lobby`.

## Isolation

These four modes use separate subdirectories in `${XDG_STATE_HOME:-~/.local/state}/hearth-p2/`. The parent directory is private to the desktop user. Each mode starts a local Python service on an ephemeral IPv4 loopback port. TLS validates the generated certificate for 127.0.0.1. A private Unix socket controls server restarts within a running mode. No Warehouse services or external addresses are used.

The automatic seats have random, local-only convenience passwords stored in their mode's private directory. Interactive lobby passwords are entered in a terminal and sent directly to the service. Session tokens reach the native clients via individual stdin pipes. Anyone sharing this OS user can access local test data. Do not use personal passwords, real collections or an untrusted desktop. No production deployment or cross-device setup is implied.

The launcher needs Linux, Python 3, OpenSSL, libsodium and the compiled SDL client. For an isolated run, set `XDG_STATE_HOME` to the absolute path of a fresh temporary directory in both terminals. The direct launcher command is `python3 league/launch.py --three`.

## At the table

Click a name across the top to see that player's public board. Press Esc to return. The numbers 1–4 select seats. Only your own board accepts moves. Drag a card out of your hand, or drag it back below the rail. Right-click to inspect. Choose Face down **before** placing a card you want to keep private. The setting stays active until you click it again. Select a permanent and use Flip to change its visibility. Flip exposes the card to everyone.

Click a card once to select it, then use the bottom controls. Reveal moves it to the public Shown zone. Discard is also public. Open either zone and click your own card to return it to hand. Middle-click the board or press Q to ping. Press W to clear early. Normal pointer travel stays local. The d6, life total and token count appear in the seat headings. Card counters stay attached when moving a permanent. For simultaneous changes a stale action can be rejected. Review the updated board and try again.

Peek starts a private top-card choice. L disconnects or reconnects just the current seat. Z suspends or resumes the whole room, even during the choice. Keep on top leaves the card there for the next draw. Put on bottom moves it to the bottom. Sessions expire after 24 hours. Use the lobby to sign in again. There is no timer on the game itself.

This is an offline-hosted free table with numbered cards. It has no automated Magic rules or rewards. The installed system dependencies also include SDL3_ttf, DejaVu Sans, libcurl and JsonCpp. Build from source with make and run ./release-check from the project root. The native test driver is a separate test executable compiled in a temporary directory. It exercises the client controls with a software renderer and real loopback HTTPS. The launcher smoke test uses the actual build with SDL dummy video.

## Turn visibility and activity

Use Pass turn (P) in the active seat. This manual marker rotates between seats and leaves everyone free to move cards. Auto view defaults on. It shows the whole table between turns and returns to your seat on your turn. Click My seat or Whole table (Y toggles), or click a board to focus it. Auto view and chime preferences are saved per local playtest account. The right-hand log shows the last 80 public events, newest first. Scroll with the wheel over the sidebar or use Up and Down. Private peeks and hand reorders stay out of the log.

Pings pulse in the sender's color, fade after 3.2 seconds and chime in the focused playtest window. Reduced and Instant modes use a static marker. The multi-window launcher simulates separate machines for testing only. Actual games target one client on each player's computer.
