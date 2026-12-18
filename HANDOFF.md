# Resume here · 18 December 2026

Branch `ux2`, checkpoint `ux2-playtest`. UX1 was approved. **UX2 is waiting for Chris to playtest.** The usage-limit handoff does not approve UX2. The overall project is open. Read the latest user message first. For fixes, stay at this gate and record feedback in STATUS.md. Start UX3 only after explicit approval. P3 gameplay signoff is separate.

## First five minutes

1. Run `git status -sb` and `git log -1 --oneline`. Preserve any later work. Read the top of STATUS.md, the UX2 section of UX.md and ux/layout.md. TABLETOP_GOAL.md, PRIORITY_UX.md and ACCEPTANCE.md describe earlier contracts.
2. For hands-on review run `./table --four` from the repository on the Linux desktop. Leave choices to the user. Use `--two` or `--three` instead to change player count. Add `--humans` for separate authenticated local windows. Use `./table --stress` separately for the read-only 185-object layout. See UX.md for keys and expected behavior. Keep automated input in disposable tests.
3. The last complete `make -f ux2.mk integration` exited 0, including the final live SDL reconnect check. See evidence/UX2/integration.log, regression.log and timing.txt. No test is pending. For quick edits run `make -f ux2.mk check`. For a gate repeat integration, `make -f ux1.mk check` and `./release-check`. Keep release integrity checks and historical manifests intact.
4. Keep private Scryfall images, match data and captures out of Git. The launcher fills the local image cache. Preserve exact official printings and the hidden-information boundary. No AI artwork or audio, extracted Arena media, or redistribution. Use independent Codex agents and Gemini for reviews. Standalone Gemini lacked credentials here. The installed Antigravity CLI ran Gemini on a sanitized brief.

## Where to work after approval

- Start with the authenticated snapshot and input loop in ux/multi.cpp and transport in ux/seat.hpp. ux/render.hpp is shared with UX1. ux/layout.hpp handles geometry. ux/room_launch.py hosts through league/launch.py. league/engine.py and provider/Bridge.java persist the supported player count. Keep the compiled bridge aligned with source.
- For UX3 first test interruptible transitions from confirmed changes, including rapid updates and reconnect resets. Keep legal actions immediate. Check the existing P3 client and PRIORITY_UX.md for advanced priority controls before adding stack, combat, effects and recorded sound. No forced waits or inference from hidden cards. Pause again for a playable UX3 review.
- The training decks are narrow. Only the stress fixture exercises grouped tokens and attachments. Live equivalence and parent links need provider support. Multiplayer is local loopback. Hardware controller, Deck, Windows and cross-device checks remain open. The short offline GPU run does not establish release performance. Inventory and reward systems were absent from the supplied baseline. See UX.md for UX4–UX6 and exact evidence limits.

## UX2 desktop feedback follow-up

The branch head after ux2-playtest contains the desktop changes. Chris requested consistent rows and maximized containment, with Deck refinement deferred. All engine seats use upper creatures, middle support permanents and lower lands, with attachments following hosts. Manual free play retains placement. The stress fixture now includes loose Swiftfoot Boots per seat. Check the local desktop.png produced by ./table --stress --capture. Layout tests exercise four widths, all seat counts and focus. Integration passed during the changes. Final badge and fixture edits were checked via layout and atlas tests and offscreen captures. Physical desktop maximize still needs user review. An already running client retains the previous executable. Preserve live sessions.

## UX2 Starter Commander follow-up

Summoning sickness now renders grayscale. Chris found the training lists repetitive. The default ./table --four now launches Draconic Destruction, First Flight, Grave Danger and Token Triumph in that order. Use --training for old fixtures. Modes have separate saved state. Read UX.md for validation and limitations. Still awaiting UX2 review.

UX2 wording feedback — TableCopy in ux/multi.cpp translates the displayed phase, prompts and actions. Keep protocol strings and answer indices unchanged. Tests in tests/ux2_controls.cpp cover Forest, pending spells, opposing turns and target selection. Unrecognized card-specific questions retain engine wording. The UX2 gate is still open.

Latest UX2 feedback supersedes the previous wording pass. During ordinary play show a single advance button and no suggested actions. Select cards directly. Tab or controller Back toggles the full list for hard-to-reach sources. Mandatory decisions still display their choices.

The four issues in [open UX2 playtest feedback](UX.md#open-playtest-feedback) plus the Main Menu (`./table` via `ux/menu_launch.py`), resumable/reconnectable disconnect-paused games with original-player-only rejoin (`league/server.py`, `network.hpp`, `ux/seat.hpp`), and animated D20 turn-order roll (`league/engine.py`, `ux/multi.cpp`) have been implemented and verified (`tests/test_lobby_presence.py`, `tests/test_ux2_feedback.py`, `tests/ux2_controls.cpp`, `tests/ux2_input.py`, `make -f ux1.mk check`, `make -f ux2.mk check`, `test_seat.py`, `test_seat_counts.py`, `test_ux2_finish.py`, `league/test_wire.py`, `league/test_priority.py`, `league/test_launch.py`, `provider/verify_package.py`, and `evidence/UX2/SHA256SUMS`). `.github/workflows/windows.yml` also bundles `ux/menu_launch.py`. Still awaiting Chris's UX2 live desktop re-playtest; do not advance to UX3 without explicit approval.
