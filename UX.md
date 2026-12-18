# Hearth presentation roadmap

Baseline 54633d7 (before-ux1) preserves the supplied P3.10 source, builds and evidence. No existing Git history was present. P1/P2 accepted, P3 awaiting user review. Current request adds these separate review gates. Never advance from a gate without explicit user direction.

1. UX1 · Use the native SDL3 client stack, Table, Pose and Gesture with a dedicated OpenGL practice renderer. Verify a fresh random deal, exact drag, reversible tap, inspection, undo, piles, mouse and gamepad, sound, screenshots and timed frames. Keep the P3.10 launcher available. No engine edits.
2. UX2 · Attach scene to seat projections. Compare wide and four-sided camera compositions. Exercise two, three and four seats, dense Commander boards, focus, privacy and reconnect. Distinguish free tables from provider-supported seats.
3. UX3 · Animate confirmed events, combat, priority, stack and cues. Replay the quiet, response and stop scenarios and interrupt effects with live actions.
4. UX4 · Carry materials and typography through menus, imports, collection, deck editor, packs and results. The supplied tree lacks P4/P5 inventory and rewards. Implement and test transaction and retry behavior before claiming preservation.
5. UX5 · Validate controller and keyboard, graphics/accessibility controls, Deck, Linux and Windows. Capture CPU/GPU timing, frame distribution, memory and crowded four-seat play.
6. UX6 · Recheck playtest feedback, package provenance and cross-platform end-to-end matches before final approval.

Reference cues from Wizards' battle design article and mobile state of the game are a quiet open center, edge-bound ornament, bottom fan and immediate inspection. Use original materials and no Arena assets. Wizards' Fan Content Policy excludes use in other games. No grants for card faces are assumed from Scryfall API access. Use local authorized scans or neutral practice substitutes.

## UX1 · AWAITING_PLAYTEST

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
