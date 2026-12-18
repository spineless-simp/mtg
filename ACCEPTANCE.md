# Evidence for P3 in progress and accepted P1 and P2

The full requirements in TABLETOP_GOAL.md remain authoritative. Run `./release-check` to verify the frozen executable, package allowlist and local tests. See evidence/SHA256SUMS for the build hash. Unverified items stay open.

| Gate | Evidence | Remaining |
|---|---|---|
| P1 practice and motion | evidence/P1.2/tests.txt, evidence/P1.2/table.png and P1.1 inspect.png. Synthetic mouse, mid-travel selection, successive turns, cancel, undo, reorder, pile, snap, draw through shuffle, exhaustion and reset. | P1.2 accepted by Chris |
| P1 controls | SDL virtual gamepad exercised through the client including mixed input and detach during pick. research/render contains a separate input and graphics probe. | Physical hardware |
| P1.2 motion | Mid-deal intensity switching, five modes, direct drag coordinates, velocity tilt, exact final placement, interrupted turns, equal elapsed time with different frame subdivisions and mid-flight redirection pass in evidence/P1.2/tests.txt. | P1.2 accepted by Chris |
| P1.2 timing | evidence/P1.2.csv, 300 intervals, Natural, 1280×800 Wayland OpenGL. Mean 4.851 ms, p95 10.727, p99 18.692, worst 29.433. | Short diagnostic only. |
| P1.1 timing | evidence/P1.1.csv, 300 consecutive frame intervals at 1280×800, default motion, Wayland OpenGL, VSync requested. Mean 4.809 ms, nearest rank p95 8.525, p99 10.432, worst 14.088. Ryzen AI 9 HX 370, Radeon 890M, CachyOS, Mesa 26.3.1. | Short practice baseline only. P6 benchmark open |
| P2 private table | evidence/P2-wire.txt and league/test_wire.py pass TLS, 2–4 seats, isolation, spoofing, stale and duplicate inputs, private projections, hard restart and decision recovery. | Automated native controls and launcher tests passed in evidence/P2.2-release.txt. Desktop launched three Wayland clients. Accepted by Chris |
| P2.2 feedback | Turn order, optional automatic overview, per-seat preferences, public log privacy, middle-click ping coordinates, focused audio queue and mute passed. See evidence/P2.2-release.txt. | Accepted after PipeWire unmute |
| P3.3 feedback | Native Seizan cast through payment, response and resolution with tax. Skip quiet steps stopped at main and attacker selection. Full release-check passed in evidence/P3.3/check.txt. | Hands-on acceptance open. |
| P3.2 feedback | Client renders at output pixel density. SDL driver tests quarter-turn geometry and pointer hit area, payment labels, stale keyboard inputs and window resizing at 80%, 125% and 100%. See evidence/P3.2/check.txt. | Desktop readability awaits Chris. |
| P3.1 enforced play | evidence/P3.1/check.txt, authenticated solo and three-human seat finishes, native manual payment, JVM and service restart, projection and hidden zone hashes, saved opening and rewind. | Three-human game scripted over HTTPS. Physical multi-device play unverified. |
| P3.1 Commander | research/commander/README.md documents the isolated partner, identity, singleton, mulligan, zone choice, tax and damage cases. Also observed tax +2 after a scripted Seizan cast through the authenticated service. | Training lists only. No comprehensive ban-list or arbitrary card coverage claim. |
| P3.1 casual | Eight unit tests plus three SDL clients exercised house settings, unanimous vote, rejection and draw boundary. | Numbered manual decks. |
| P4 ownership | research/catalog/evidence.txt matched independent rerun of verify.py against three set exports. | Full catalog, grants, import UI, printed contents, transactions and binder open |
| P5 history and progression | Failure cases recorded in research/REVIEW.md | Era research, enforcement, rewards, concurrency, opening and restore open |
| P6 installation | Local SDL build only | Windows, Deck, distribution, cross-play, benchmark, backup, deployment and documentation open |
| Final audit | None | All release gates and family win scenario open |

Reproduce the baseline with `./playtest --baseline` in a working copy. It replaces the CSV. The earlier diagnostic run in evidence/with-screenshot.csv includes a 211.609 ms PNG readback/encode interval at frame 151. The final build makes that capture opt-in via HEARTH_SCREENSHOT=1. No ordinary play frame writes screenshots. The inspection screenshot is from P1.1. The table screenshot is from P1.2. The benchmark scripts a pick, drop, successive turns, inspect, draw and shuffle. It does not measure display scanout.

## P3.5 interaction playtest

Run `./playtest --tabletop`. This is an isolated 60-card exercise with two bots. Use the board for play, mana and combat. Check that a failed drop leaves the hand unchanged, that the Swamps you chose rotate as the creature resolves, and that a directed attack can be withdrawn before committing. Try a targeted block when attacked. Confirm whether the action and outcome are clear with the action list closed.

Native coverage lives in league/test_direct.py and league/test_gestures.py. The release suite also runs a creature game through process recovery and a result. See evidence/P3.5/check.txt and evidence/P3.5/SHA256SUMS. Human acceptance remains open.

## P3.6 manual steps and timed responses

Use `./playtest --tabletop` for a new 20-life game. Keep should leave the battlefield empty. Check that an ordinary step waits for Space, while a five-second response expires on its own. Cast a two-mana creature after tapping two Swamps. Confirm the spell goes directly to the stack. When testing fresh starts, close the window and run the same command again.

The native direct test uses an isolated repeatable shuffle for a specific instant and creature. It checks an opponent's turn, the original deadline after tapping, resolution on timeout, loss of unspent mana at the step boundary, and a two-mana cast with no payment prompt. The manual flow test waits beyond five seconds at upkeep. The production launcher always uses new randomness. See evidence/P3.6/check.txt. Hands-on acceptance pending.

## P3.7 opening land regression

In a fresh solo table use Keep, then Space to draw. Click or drag a highlighted Swamp. Verify that the game reaches Main 1, the exact Swamp leaves the hand and the land is untapped. In a separate turn try Space after drawing to enter Main 1 without dropping a land. The native direct test covers invalid drops, clicking and dragging on consecutive turns and pre-tapped payment. See evidence/P3.7/check.txt.

## P3.8 priority and shortcuts

The P3.6 timer expectation is historical. Chris requested its removal after P3.7. P1 and P2 remain accepted. P3 awaits hands-on feedback. The rules reference is [Wizards’ Comprehensive Rules, November 6, 2026](https://media.wizards.com/2026/downloads/MagicCompRules%2020261106.txt), especially 117.3–5 and 733.2. XMage supplies legal choices and order. Private shortcuts and assisted passes are application settings for these training decks.

| Requirement | Evidence under evidence/P3.8 | Result |
|---|---|---|
| Quiet turn and three human seats | priority-final.txt | Swamp followed by End turn with matching passes reached the next turn without intermediate confirmation. A real opportunity stayed open 30 seconds. |
| Fresh opportunities and privacy | priority-final.txt, intent.txt | Nontargeted reply, targeted response to a response, simultaneous early passes, stale messages, private targeting, recovery, cancellation and a delayed Hold after Go passed. |
| Native interaction | shortcuts.txt, main.png, response.png, blocks.png | SDL test selected a stop, used Main 1, dragged a spell, paid and saw Cedar respond. In another game End turn paused for attackers, then the selected stop returned control after a bot block and before damage. |
| Crowded turn | comparison.txt, priority-final.txt | With two landfall triggers, each of three players chose Pass these once and skipped the second round. Full control took six individual passes. Two required setup decisions were counted in each run. Actual stack handling took 0.196 s assisted and 0.258 s full control with automated input and direct dispatch. No timer waits. Replaying those six prompts through the archived P3.7 timer took 30.028 s unattended. Six prompt clicks could avoid that wait in P3.7. This comparison isolates the old timer, not an end-to-end benchmark. |
| Regression | regression.txt, engine.txt, casual.txt, provider.txt | SDL software rendering, manual and casual seats, casting, combat, recovery, XMage and full-length solo formats. Socket-free runs use real dispatch and disposable accounts. They do not establish network or physical-device behavior. |
| Package and interactive launch | SHA256SUMS, check.txt, launch.txt | Build, package allowlist, hashes and SDL input passed. Socket binding denied in this session. Normal HTTPS wire and launcher checks remain open. No desktop window was available. |

Run `./release-check` on an unrestricted local desktop. To reproduce the focused checks without a listener use `python3 -B league/test_local.py test_priority.py test_intent.py test_shortcuts.py`. The test-only transport is excluded from the shipping binary. See league/LAUNCH.md for the interactive tests.

## P3.9 fresh hands-on playtests

Chris requires fresh games and explicit test conditions for every hands-on playtest. The prepared P3.8 scenario is for automated checks only. Both interactive flags now start shuffled games from an empty battlefield. See evidence/P3.9/fresh.txt for the launcher selection, archive and retained-card tests, keep.png for the opening checklist and direct.txt for native interactions. The test driver uses isolated pipes because this session cannot bind local sockets. P1 and P2 remain accepted. P3 hands-on review remains open.

## P3.10 visible plays, draws and untaps

| Check | Evidence under evidence/P3.10 |
|---|---|
| Keep seven, draw an eighth, mark the new ID and play a land | direct.txt, draw.png, land.png, plays.txt |
| Watch opponent plays that arrive between client updates | plays.txt and opponent.png. A solo game yielded a land then a creature spell. The driver paused for over two seconds, stepped to the next card, passed at a live decision while playback was paused and skipped the remaining display. |
| Tapped permanents | direct.txt. The native driver checked the same land across a tap, opposing turns and the subsequent untap. |
| Private events and response timing | intent.txt and priority.txt. Other seats saw no tentative targeting event. Three-seat priority and the 30-second open choice passed over HTTPS. |
| Fresh launch | fresh.txt and keep.png. A separate Wayland/OpenGL client launched a new shuffled game at the opening choice with no moves committed. |

The table stays live during the presentation. The play sequence can run behind the current board. Only visible events at the provider’s decision boundaries are reconstructed. P3 remains open for Chris’s feedback.

## UX1 · AWAITING_PLAYTEST

| Requirement | Evidence | Open |
| --- | --- | --- |
| Fresh 3D practice with official faces | `./practice`, private cache manifest, local evidence/UX1/*.png | Visual and sound approval |
| Live interactions and audio | evidence/UX1/practice.log, ux/control_test.cpp, tests/card_audio.cpp | Physical gamepad |
| Unchanged rules, privacy and recovery | evidence/UX1/regression.log, recovery.log and commander.log | Network presentation in UX2, unavailable archive |
| Frame pacing | evidence/UX1/frames.csv and timing.txt, methodology in UX.md | Sustained stress, Deck and Windows |
| Collections and rewards | P4/P5 absent in supplied source | Cannot verify yet |

## UX2 · AWAITING_PLAYTEST

UX1 accepted by Chris. The existing P3 review remains separate.

| Area | Evidence | Open |
| --- | --- | --- |
| Two, three and four seats | ux/layout.md, evidence/UX2/layout.log, local live captures | Human composition review |
| Authenticated Commander, manual and bot games | evidence/UX2/seat-counts.log, finishes.log, input.log and regression.log | Other devices, wider card catalogs |
| Grouping, focus and inspection | `./table --stress`, ux/stress.py, tests/ux2_controls.cpp | Live provider token equivalence and attachment metadata |
| GPU and frame pacing | evidence/UX2/stress.csv and timing.txt | Sustained, end-to-end and handheld benchmarks |
| Asset and hidden-state checks | ux/test_atlas.py, tests/test_seat.py, tests/test_seat_counts.py | Platform packaging |
