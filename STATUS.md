AWAITING_PLAYTEST UX2

See [HANDOFF.md](HANDOFF.md) for the agent restart checklist.

December 18 · Chris accepted UX1 (“Advance. This looks great.”). UX1 remains tagged ux1-playtest. Original P3 signoff is separate. UX2 is the current gate. Do not advance to UX3 without explicit instruction. No active runtime goal was present.

Launch `./table` (no flags) to open the **Main Menu** (Create / Join by invite code / Resume persistent games with disconnect auto-pause, original-player-only rejoin, and animated D20 turn-order roll). Or launch `./table --four` directly for a fresh four-player XMage Commander game as Maple with three bots. Replace four with two or three for the other compositions. Add `--humans` for independent authenticated windows or `--manual` for free tables. `./table --stress` is an explicitly separate read-only layout test. All instructions, observations, evidence and limitations are in UX.md. The four feedback items in [open playtest feedback](UX.md#open-playtest-feedback) plus the Main Menu, presence-pause/rejoin, and D20 roll have been implemented and verified with automated suites; live desktop re-playtest is pending before offering the next checkpoint.

## Previous presentation checkpoint (accepted)

ACCEPTED UX1

December 17 · Current presentation gate. Run `./practice` for the fresh standalone native practice table. R deals again. Prior P3 acceptance remains pending. No explicit UX1 feedback yet beyond the requirement for official Scryfall faces, now integrated. No automatic advance. See UX.md for measurements, controls, known issues and resumption. Resume only on Chris’s explicit instruction, addressing any requested changes at UX1 first. No active runtime goal was present.

## Previous project checkpoint

AWAITING_PLAYTEST P3

P3.10 · December 17. P1 and P2 accepted. Chris wanted visible opponent plays, a clear draw and an explanation of tapped creatures. Stay at P3 pending explicit acceptance. No active runtime goal.

Standing instruction for every hands-on test is to start a fresh game from scratch and give Chris the test conditions and expected behavior before play. Never supply prepared boards, stacked hands, scripted replies or restored games for a hands-on test. Keep those fixtures confined to automated tests. Launch the fresh client when desktop access is available.

Build `build/P3.10/hearth`. Launched one fresh `./playtest --tabletop` on Wayland/OpenGL. Confirmed seven cards, empty boards and zero committed moves at handoff. Relaunch archives the old match. Append `--reset` to omit preference copies.

P3.10 shows opponent plays in order with local Pause, Next and Skip controls, highlights each draw and flags actual untaps. XMage priority remains live during playback. The table can be ahead of the presentation. Native tests over local HTTPS passed exact drawn-card identification, normal untap, ordered bot land and cast, and a live pass with playback paused. See league/LAUNCH.md and evidence/P3.10. The prior P3.2 intermittent constructed mismatch remains unexplained.

Next action is Chris’s P3 hands-on feedback. No automatic advance to P4.

## Work sharing and quota

Chris authorized Antigravity for coding as well as reviews. Delegate bounded source changes early in isolated scratch directories, supplying only necessary sanitized source and interfaces. Never send live game state, credentials, player data, full repositories or assets. Use agy usage and current Codex five-hour telemetry before large batches. At 75% Codex usage, delegate all remaining implementation to Antigravity and reserve Codex for orchestration, reviewing diffs, verification and checkpointing. If either service is unavailable or the reserve is too small to verify another batch, save progress and stop safely. No blanket approvals or unattended restart. Neither assistant is a runtime dependency.


