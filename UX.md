# Hearth presentation roadmap

Baseline 54633d7 (before-ux1) preserves the supplied P3.10 source, builds and evidence. No existing Git history was present. P1/P2 accepted, P3 awaiting user review. Current request adds these separate review gates. Never advance from a gate without explicit user direction.

1. UX1 · Use the native SDL3 client stack, Table, Pose and Gesture with a dedicated OpenGL practice renderer. Verify a fresh random deal, exact drag, reversible tap, inspection, undo, piles, mouse and gamepad, sound, screenshots and timed frames. Keep the P3.10 launcher available. No engine edits.
2. UX2 · Attach scene to seat projections. Compare wide and four-sided camera compositions. Exercise two, three and four seats, dense Commander boards, focus, privacy and reconnect. Distinguish free tables from provider-supported seats.
3. UX3 · Animate confirmed events, combat, priority, stack and cues. Replay the quiet, response and stop scenarios and interrupt effects with live actions.
4. UX4 · Carry materials and typography through menus, imports, collection, deck editor, packs and results. The supplied tree lacks P4/P5 inventory and rewards. Implement and test transaction and retry behavior before claiming preservation.
5. UX5 · Validate controller and keyboard, graphics/accessibility controls, Deck, Linux and Windows. Capture CPU/GPU timing, frame distribution, memory and crowded four-seat play.
6. UX6 · Recheck playtest feedback, package provenance and cross-platform end-to-end matches before final approval.

Reference cues from Wizards' battle design article and mobile state of the game are a quiet open center, edge-bound ornament, bottom fan and immediate inspection. Use original materials and no Arena assets. Wizards' Fan Content Policy excludes use in other games. No grants for card faces are assumed from Scryfall API access. Use local authorized scans or neutral practice substitutes.

## UX1 · ACCEPTED

Chris clarified that this existing Magic client must use official art through [Scryfall](https://scryfall.com/docs/api). This supersedes the provisional substitute plan above. The implementation uses full Magic faces for private Magic play. No substitute paintings remain. No cards, scans or diagnostic captures belong in a release package.

**Run** `./practice` on this CachyOS workstation. The executable is `build/UX1/hearth`. The launcher builds on demand with GNU make, C++20, pkg-config, SDL3, SDL3_ttf, GLEW, OpenGL 3.3 and libturbojpeg 3. It verifies the local cache with Python 3. An empty cache needs internet for the initial fixed-order download before launch. The fallback for unavailable scans is a numbered card. A complete cache works offline. DejaVu Serif and Sans use the installed Linux fonts. F11 toggles fullscreen. Default swap interval is one, and `./practice --uncapped` requests zero.

Start with a new shuffled 40-card sample deck, seven in hand, no permanents and no moves. The fixed set of printings is for handling tests only. This is free practice without rules or rewards. The unmodified `./playtest --tabletop` remains the XMage match client. The P3.10 UI has yet to receive the renderer.

- Hover, drag a card to the mat, click it to tap, press T again while moving. Right-click inspects. Esc cancels. Drag beneath the rail to return or reorder. Wheel and F adjust spacing.
- Space, D or the library draws. U undoes safe moves. G switches between rows and free placement. Stack cards together and use P to mix a pile. S shuffles the library. R deals fresh. M cycles motion including Reduced and Instant. V cycles volume.
- Stick or D-pad moves, A picks up or drops, X taps, Y inspects, B cancels, RB draws, LB undoes, Start changes the fan, Back shuffles. Controller focus navigation remains due at UX5.

### Presentation and provenance

The existing Table and Gesture own practice state and time-based movement. Controls tracks live pick poses separately. The OpenGL shader projects world-space card corners from a fixed oblique camera, using layered faces and edges, soft analytic shadows, a normal-mapped leather inset, rosewood, brass and animated lights. The draw order is explicit. Card stock and candles use layered geometry, not a rigid-body simulation. Sleeve highlights stay outside unmodified artwork. Individual foil finishes, double faces and multiplayer effect integration are pending.

The project uses an original layout. [Wizards’ desktop examples](https://magic.wizards.com/en/news/mtg-arena/we-put-battles-on-mtg-arena-what-was-that-like), [mobile guidance](https://magic.wizards.com/en/news/mtg-arena/mtg-arena-state-game-january-2021-01-21) and [gameplay storyboard frames](https://www.youtube.com/watch?v=g0dTL9wyscQ) informed the quiet center, foreground fan, inspection and peripheral deck. No assets were taken from Arena. Storyboards cannot verify sound or exact timing.

- `assets/table/manifest.json` and `assets/audio/manifest.json` record the Poly Haven leather and wood and Kenney Casino Audio. `python3 ux/check_assets.py` checks hashes and rejects unexpected media. SDL mixes four limited voices. Listening quality needs hands-on review.
- `~/.cache/hearth/ux1-faces/manifest.json` records each face, artist, source, credit, checksum and restriction. `ux/faces.py` uses one fixed collection query and the returned image URLs. All 40 full 672×936 faces verified. No hand, deck order, match or account informs requests. Decode and mip generation use a worker and three queued results, with at most one upload per frame. This bounded practice cache is unsuitable for a full catalog without an eviction policy.
- Hearth is unofficial Fan Content permitted under the Fan Content Policy. Not approved/endorsed by Wizards. Portions of the materials used are property of Wizards of the Coast. ©Wizards of the Coast LLC. [Terms](https://company.wizards.com/en/legal/fancontentpolicy). No redistribution rights for Magic artwork are claimed. Scryfall does not endorse this client.

### Validation

Run `make -f ux1.mk check`, `./practice --capture`, `./practice --bench` and `python3 ux/stats.py`. The latter two launcher modes automate interactions in an isolated fresh practice process. Images in evidence/UX1 (opening, fan, table, inspect) are local-only. No fixture is used in the interactive launcher.

Radeon 890M, Ryzen AI 9 HX 370, Mesa 26.3.1, native Wayland. The compositor resized the window, so benchmark mode renders to a fixed 1920×1080 framebuffer, then scales it to the actual window. It requests uncapped swaps and simulates a 120 Hz timestep. 1,200 measured intervals after texture loading and warm-up averaged 1.191 ms, p99 2.894 ms, worst 11.503 ms. One exceeded 8.33 ms. Mean throughput 839.9 FPS, slowest 1% by mean duration 222.8 FPS. GL timer queries measured mean scene GPU time 0.913 ms, p99 2.131 ms, excluding blit and display. CPU submission averaged 0.017 ms excluding swap and delayed query retrieval. See frames.csv and timing.txt. These are short practice measurements, not displayed refresh rates or sustained match targets. P3.10 baseline.csv used a different load and requested vsync, so no speedup is inferred.

The frozen baseline rebuilt identically. The original release check emitted 64 PASS lines through its final summaries. The supervising process returned 143 and a second run was interrupted, so the final suites were repeated separately with exit 0. See regression.log, recovery.log, commander.log and practice.log. The independent Commander audit used installed jars. Original archive unavailable for revalidation. Seat privacy, reconnect, combat and priority are existing-client tests. The new renderer has no connection to those data paths yet. Physical controllers, Windows, Steam Deck, cross-device synchronization and P4/P5 persistence remain unverified.

Independent QA exercised the Wayland build through injected SDL pointer and resize events and ran randomized input under sanitizers. Visual review found clipped card bottoms, excessive orange light, a slab-like library and mismatched drop previews. Raised the hand, toned down the wood, varied library layers and shared placement calculations. Repeated captures and tests. Standalone Gemini was absent. The official temporary v0.74.1 bundle ran version/help, but plan mode lost trust and authentication was unavailable. Two text-only Antigravity 1.6.0 Gemini 4 Hydrogen High reviews recommended stable hover footprints, DPI testing, bounded uploads, privacy isolation and atomic reward retries. Applied the rendering advice and deferred reward tests to inventory implementation. No credentials, card assets or player records were shared.

On explicit resume, read STATUS.md, UX.md, PRIORITY_UX.md and feedback. Keep the baseline tag and UX1 build. UX2 needs a renderer adapter for existing per-seat projections and player-count-specific layouts, plus crowded-board and privacy tests. Do not infer acceptance of prior P3 from UX1.

## UX2 · AWAITING_PLAYTEST · December 18

Chris accepted UX1. The release tag is `ux1-playtest`. The new native client `build/UX2/hearth` shares the UX1 camera, card renderer, materials, texture worker, audio and shaders. `./practice` and `./playtest` are still available.

### Playtest

Run from this project root on CachyOS. The existing XMage installation and Java runtime are required for enforced games. Build dependencies include the UX1 development libraries, libcurl and JsonCpp. The launcher builds the C++ client as needed. The checked-in Java adapter is already compiled. Use `provider/build` with the installed JDK to rebuild from source when needed.

| Command | Expected behavior |
| --- | --- |
| `./table --two`, `./table --three`, `./table --four` | Fresh, full XMage Commander game with one person and one, two or three training bots. Default is four. |
| `./table --four --humans` | Four independently authenticated local windows. Each sees its own hand, public opponents, and only its own prompts. Works with the other counts too. |
| `./table --four --manual` | Four free-play seats with the 40-face practice catalog. Manual moves are server-authorized. No enforced rules, Commander zone or reward settlement in this mode. |
| `./table --stress` | Inspect a static, deterministic four-seat layout, 185 objects, 124 tokens, four attachments, counters and an 18-card hand. No game, accounts, rewards or simulated opponent replies. |
| `./table --four --restart` | Restart only the HTTPS service of the matching running mode. Include --manual or --humans if used. L toggles a single client’s connection. |

Close all windows in the chosen mode and relaunch for a fresh match. The supervisor archives previous playtest state in the separate ux2 subtree of XDG_STATE_HOME (normally ~/.local/state). No live game uses a prepared board. A roll may present a starting-player choice before cards are dealt. The dash for life at that step means the game has not initialized life totals yet.

1. Choose Maple if asked who starts. Select Keep or Mulligan. Check the commander and face-down opposing hands. Click a name or open battlefield to focus. Click the header again or press Esc to return. Right-click a face to inspect. Click graveyard, exile or command to browse occupied zones. Library identities remain hidden.
2. Use the legal choices at lower right or keys 1–4. Page Up/Down or the wheel over the choices changes the page. Space passes only at a live priority prompt. Drag an eligible Swamp to your own region when legal. Rearrange the hand by dropping back in the fan. In manual mode click a permanent to tap, Shift-drop for face down, F to flip, C or Shift+C for counters, G to discard, R to show, H to return, D to draw and +/- for life.
3. In the separate crowded layout, click a token count to expand that seat, E to toggle grouping, right-click to inspect and Esc to back out. Grayscale battlefield faces indicate summoning sickness. Inspection retains full color. Controller stick or D-pad moves, A picks or confirms, B backs out and Y inspects. Full directional focus and platform testing remain at UX5.

### Design and authority

[Layout comparison](ux/layout.md) records measured alternatives. The wide arrangement preserves more local manipulation space and uprights. Focus recovers opponent detail. Colors stay bound to absolute seats. Layout uses per-board indices for geometry only. Authenticated snapshots supply faces and counts. Identical offline tokens group only on matching projected characteristics, with attachments excluded. Real training lists contain no token armies or attachments, and the existing engine projection does not certify interchangeable actions or report attachment parents. Live objects stay separate when equivalence is unknown. Do not infer grouping from shared names or artwork. General live token identity and attachment links need further provider work when enabling broader catalogs.

The adapter now validates and stores two to four seats. Legacy engine journals default to three. Existing account, server projection, manual authority and journal paths still govern commands. The bridge change and its compiled class are versioned. The current release check uses evidence/UX2/SHA256SUMS with the revised adapter, supervisor and check script. The prior evidence/P3.10 manifest is untouched. The texture worker loads only the 13 fixed training faces in enforced rooms. No network request depends on a match projection. The separate private cache at ~/.cache/hearth/ux2-faces/manifest.json records exact printings and licenses for 13 provider faces and 27 stress examples from Scryfall. No Magic media is in Git.

### Evidence and open checks

- `./release-check` exited 0 in an isolated copy, with 64 PASS lines including privacy, assisted priority, native combat, reconnection and journal recovery. Original archive absent. The earlier installed-jar Commander audit remains in evidence/UX1. Inventory and reward persistence still have no supplied implementation to test.
- `make -f ux1.mk check` and `make -f ux2.mk integration` cover input, assets, layout geometry, catalog validation, client transport, legal play, projection privacy, recovery and full game results. See evidence/UX2. Reproducible smoke tests inject events only in a disposable build. The renderer consumes live engine queries. UX3 will extend the basic action list, stack and priority presentation and restore advanced shortcut UI inside this new client. The previous P3 client retains its advanced controls.
- The local captures live-2-0.png, live-3-0.png, live-4-0.png through live-4-3.png and crowded/focus/expanded.png are excluded from version control. The four-window Wayland automated capture hit its timeout after three windows completed. The independent four-window offscreen GL run captured all four. Cross-device networking, Windows, real controller and Steam Deck remain unverified. The service is loopback only.
- Run `./table --stress --capture` to refresh layout images. Run `./table --stress --bench` then `python3 ux/stats.py evidence/UX2/stress.csv`. On Radeon 890M Wayland, 1,200 uncapped warmed 1920×1080 intervals averaged 1.526 ms with p99 4.308 ms, worst 6.222 ms and zero above 8.33 ms. Mean throughput 655.2 FPS, slowest 1% 192.5 FPS. CPU submission averaged 0.305 ms, delayed GPU queries 1.209 ms. This measures a short offline focus, hover and expansion run, excluding initial decode, live network traffic, combat effects and physical display limits. See timing.txt and stress.csv. No release performance claim.
- Independent Codex checks found a reconnect key filtered out while disconnected and release/cancel ordering problems. Both were fixed and retested through SDL. Screenshot review led to moving candles outside the seat areas, replacing empty shadow blocks with engraved outlines and separating creature stats from group counts. Gemini 4 through Antigravity reviewed a sanitized brief, recommending projection, stale-version, control-mode and expanded-stack tests. Checked actor-only replies, stale rejection and layout identity. The standalone Gemini bundle still lacks authentication. No match data was shared.

Resume at this gate only on explicit direction. Next is UX3 animation, rules-driven effects, combat, stack, priority and sound. Preserve the separate interactive and stress launch paths.

### Starter Commander update · December 18

The default two through four seat games use the first N of Draconic Destruction, First Flight, Grave Danger and Token Triumph (2022 SCD). Use ./table --four --training for Rat Colony. Private ~/.cache/hearth/scd contains MTGJSON deck JSON, the flattened seat lists, names, provenance manifest and 272 Scryfall normal faces. ux/precons.py fetches the entire fixed lineup independently of matches. Missing scans retry on subsequent launches. Images are keyed by name, so alternate basic land art shares a representative printing. Generated tokens outside the lineup may lack images. No downloaded content goes into Git. The private journal stores the unshuffled lists for replay.

XMage validated all four lists. Four-seat bot and human games passed private projection, land, stale answer and forced replay checks. Repeat after populating the cache with
`PYTHONPATH=league:tests HEARTH_BOT_PACE=0 python3 -B -c 'from test_seat_counts import *; d=Path.home()/".cache/hearth/scd/decks.txt"; run(4,1,d); run(4,4,d)'`.
A disposable bot smoke test advanced through 18 decisions. Layout and atlas checks and release hashes passed. Full release regression and complete SCD matches remain open. The training bots now use XMage mana payment on these lists but still favor main-phase spells. Complex targets, allocations, tokens and timing need more testing. No changes to inventory or rewards.

## Open playtest feedback

December 18, 2026 · UX2 · Four-player Starter Commander, Maple versus three bots. These observations are recorded for follow-up. No behavior changes have been made for these three issues.

1. **Unnecessary response stop.** Cedar cast Talisman of Progress. Maple had one untapped Mountain, no castable response and no private stops or full control. The live decision classified the Mountain as an ordinary ability and waited for Continue. Reproduce with each basic land. In assisted play, skip a stop when only routine mana production is available. Verify real responses, unusual mana abilities, explicit stops and full control still work. Check provider/Bridge.java and league/priority.py. Preserve the existing rules and private plans.
2. **Pending spell visible only as text.** The lower-right corner said “Pending · Talisman of Progress” but Chris could not find the spell on the table. Show the public card face and caster while pending, with hover and inspection. Check that multiple pending objects are readable in order. Move the artifact to Cedar’s battlefield only on confirmed resolution. Check a countered spell and rapid automatic passes as well. Never delay legal input for an animation.
3. **Redundant mana payment.** Maple tapped Mountain and Game Trail before casting Return to Nature. The pool showed one red and one green. The client still offered “Spend green”, “Spend red” and “Cancel payment” for {1}{G}. Reproduce with that exact pool. In assisted play, use green for {G} and red for {1} without prompting when the engine confirms the payment is legal and unambiguous. Verify no second tap, no extra charge, normal targeting and correct cancellation. Preserve meaningful spending choices, restricted mana, variable costs and manual control. Check the Starter Commander payment path independently of the black-only training shortcut.
