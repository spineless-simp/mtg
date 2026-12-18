# Independent reviews

Gemini was absent from PATH, login Bash, Fish and the desktop environment. Version and help returned command not found. The standalone gemini.js recovery URL returned HTTP 404. Chris substituted Antigravity. Used agy from a separate temporary directory with short text-only summaries, no player data or repository. The first invocation warned that disabling slash commands neutralized plan mode. Repeated with plan mode alone for failure cases and the P1 review. No blanket approvals.

* Architecture review recommended command/snapshot separation. Kept the offline Table model separate from presentation and retarget poses by identity. The local practice process still owns the deck and renders from local state. Require explicit seat projections before network use.
* Failure review recommended stripping all hidden IDs and seeds before serialization, comparing seat payloads after switching seats, and testing commit-before-ack crashes. Accepted for P2/P5 because rendering alone cannot protect private data. Reject using a client retry ID alone as the grant key. Enforce one settlement per match, one grant group per seat and kind, and distinct indexed pack slots within each group. Persist outcomes and receipts atomically, reject mismatched retries and replay only authorized receipts. Test concurrent attempts and failures after commit. These remain proposed checks.
* P1 review recommended mixed input, unplug mid-grab and shuffle/undo tests. Implemented virtual disconnect, input ownership, snap/undo and shuffle boundary checks. Hardware remains open.
* Fresh Codex review found click history, sticky grabs, missing mouse turning, key collisions, sleep arithmetic and separate pile shuffle issues. Corrected and reran the tests. A second fresh review found no critical breakage. Full release review remains due at P6.

* P1.2 fresh review reproduced a 50-pixel jump when changing intensity mid-deal. Rebase each movement at its live pose on mode change. Added a zero-time continuity regression and reran the suites.

* P2 Antigravity plan-mode review flagged cross-seat replay, stable hidden IDs, seat spoofing and peek races. Wire tests exercise projection allowlists, spoofing and scoped request IDs. Timing side channels remain unmeasured.

## P3 coding handoff, Dec 15

Chris authorized Antigravity implementation work. Used agy accept-edits with two isolated source files and explicit paths after a first attempt could not locate the files. Integrated its public commander watcher projection and paged SDL panel. Built both locally and reran the authenticated finish and one- and three-seat process recovery checks. No live game data supplied. A separate text-only agy run authored the offline archive helper. Corrected the brief's omission of the plugins directory and ensured verification and extraction use the same bytes. Verified a clean install, identical reinstall, rejection of altered cache bytes and rejection of a mismatched archive. No blanket approvals.

## P3.1 integration review

Antigravity wrote the isolated casual takeback module and unit tests from a bounded rule excerpt. Added a guard against opening a vote while a private peek needs resolution. Verified with unit tests and three SDL seats. Antigravity also wrote a saved opening and checkpoint validation in a scratch copy of the supervisor. Corrected the format casing and nested prompt schema, integrated hidden-zone commitments and verified resume and rewind through HTTPS. No match data shared. The fresh candidate reviewer found a stale private preview after disconnect and ambiguous tapped attackers. Cleared the preview on connection loss, added a regression assertion and preserved the public short identifiers on cards and in combat text.

## P3.2 playtest feedback

Antigravity drafted action labels and short instructions from the public UI schema in text-only plan mode. Integrated them with local naming, remaining mana and action footers. Removed engine ID fragments from visible card labels, choices, payment and combat. A fresh reviewer identified a race between a network update and the previous frame's click targets. Manual input now checks the displayed revision. Pointer checks use the inverse current card rotation. The SDL driver exercises stale keyboard rejection, a rotated card and resize across three output scales. Screenshot inspection caught incomplete rounded edges at fractional pixel sizes. Quantized shared edges and repeated the captures.

P3.2 release-check first run stopped on a full constructed replay mismatch. The provider preserved the journal and refused to continue. Ten synthetic fixed seeds and six random pairs of full constructed JVMs agreed through the first six decisions. The full second release-check passed including recovery. The reason for the original failure remains unknown. Antigravity suggested sorting tied bot choices by ID. Deferred that change without evidence relating the mismatch to a bot tie, as changing bot selections would also risk existing journal compatibility.

## P3.3 flow

Antigravity produced independent patches for remaining mana, stack and resolution feedback and optional quiet-step handling. Merged the two choice label branches and retained the contextual phase labels. Antigravity also wrote test_cast.py and test_flow.py. Both ran against the native SDL driver and real provider. Inspected payment, response and battlefield entry captures. The skip option defaults off and explicitly stops on stack objects and unknown actions.

## P3.4 combat timing research

[Wizards on attacking and blocking](https://magic.wizards.com/en/news/feature/attacking-and-blocking-2015-07-27) explains the active player acts first after attackers are declared, before blockers. Attacking does not put a spell on the stack. [Arena smart priority](https://magic.wizards.com/en/news/mtg-arena/announcements-october-27-2025) uses contextual stops with full control exceptions. [Magic Online](https://www.mtgo.com/getting-started/getting-started-tips-tricks) allows changing stops on a phase bar. [Runeterra](https://playruneterra.com/ja-jp/news/open-beta-patch-notes/) maps Space to a contextual action. [Hearthstone](https://hearthstone.blizzard.com/en-us/news/24187196/) highlights playable cards. Preserve the existing gold availability cues and contextual Space action. Use visible phases, deliberate stops, and conservative automated passing in empty windows with only land mana available. Keep all payment, spell responses and attacker/blocker decisions manual.

## P3.5 interaction review, Dec 16

Antigravity drafted the combat line renderer and the native directed combat test in isolated workspaces. Integration corrected the test's view handling and wait conditions. An independent read-only review identified an assigned blocker that could no longer be selected. The bridge now keeps a declared blocker selectable for withdrawal in new games and the native test exercises withdrawal after a targeted block. Older journals retain their recorded option ordering.

The creature table isolates a question for playtesting. Can someone see which opponent is under attack, which creature is blocking, what paid for a spell and where the spell went without reading a list of numbered actions? The full controls remain available with V. Automation is restricted to quiet windows and the known practice list's mana-only responses. Human judgment on the resulting pace is still pending.

## P3.6 feedback, Dec 16

The previous practice fixture placed cards from the library after Keep. The launcher now uses normal opening hands in every playable rules mode. Prepared Commander positions remain only in disposable automated tests. Two separate launches under an isolated state root produced distinct room IDs and shuffle seeds, one archive, seven cards and empty boards.

Antigravity contributed the countdown drawing function through a source-only prompt. Integration added live server timing, contextual labels and early pass. The response authority checks a late answer under the database write lock and records exactly one pass. A Swamp activation preserves the existing deadline. The native test exercises an instant followed by expiry with unspent mana. The pinned adapter currently recognizes XMage's English mana-loss warning, which requires retesting if the provider changes.

## P3.7 draw-step blocker

The stopped game was in the draw step, after the draw but before Main 1. The previous regression test passed priority before trying a land, missing the gesture that failed in play. The revised test explicitly tries the upkeep, invalid drop, draw-step drag and next-turn click paths. A separate three-client run verified that an intervening human priority prompt cancels the pending land. The card remained in hand through the following Main 1. In that case the player must choose the land again.
