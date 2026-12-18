# A private table for three

You are the lead engineer. Build, run, test and package this application in the current project. I’m Chris. My brothers play on Windows. I use CachyOS and a Steam Deck. I’m learning Magic: The Gathering and we live apart. The most important question is whether we can sit down, handle our own cards and talk through a turn as easily as we could in the same room.

## The win scenario

On a fresh private server, my brothers and I register, each choose three decks and join the same room from two Windows clients and one native Linux client. One of us enters a physical deck’s UPC, confirms the product and brings that deck to the table. We play a three-player Commander game through the rules integration. One person disconnects mid-decision and comes back. We suspend the match, restart the server, resume with the same choices and hidden information, then play to a real finish. Nobody has to edit a file, run a database command or use the engine’s own client to play.

The result produces **nine unopened boosters across the three accounts and exactly one additional deck for the winner**. We open packs, edit a deck using the new cards, sign out and come back. Our collections, saved decks and remaining packs are correct. I rejoin from a Steam Deck and can play with just its controls. We also complete an older-era game with a verifiable change in the rules, and I finish a solo bot game for reduced rewards.

This is a single implementation goal. Keep working through the release checks below. A design, successful compile, video, scripted demo or early playable milestone cannot satisfy it.

## How to run this project

1. Read project instructions and inspect the repository, existing changes, tools, runtimes, display, GPU and available test hosts. Preserve unrelated work. Use the existing stack if it can meet these requirements. In an empty repository start with a minimal working client and test harness immediately. Make reasonable reversible decisions without a planning approval round.
2. **Spawn Codex sub-agents in parallel.** Ask one to prove that the rules engine can handle three seats, another to verify the catalog and product data, and a third to test rendering performance and input. Use available slots and stagger tasks if needed. The lead owns integration, the runnable build and the first hands-on interaction. Give each worker a bounded deliverable, file ownership, tests and a reporting deadline tied to its dependency. Work on the critical path while they run.
3. Agree on small shared interfaces before concurrent edits. Use separate branches, worktrees or disjoint files. Have workers return changes, commands, results and remaining risks. Inspect the changes and rerun tests after integration. Use a fresh sub-agent to try to break each candidate build. Keep one coherent application. Do not let workers recursively expand the team.
4. **Actually use the installed Gemini CLI** for an independent architecture critique, a failure-case review of hidden state and duplicate rewards, and a release review. Check `command -v gemini`, `gemini --version` and `gemini --help`. Use supported noninteractive, read-only options from an isolated directory with a small, sanitized brief. For example, if supported, run the following against a review packet you prepared.

   ```sh
   gemini --approval-mode plan -p "Review the attached design as text only. Find a reproducible failure after a crash between awarding packs and acknowledging the result. Give an invariant and a test for each issue. Do not modify files." < review-packet.txt
   ```

   Use Gemini for engineering advice only. Share no secrets, private addresses, player data, full repository, card images or personal material. Never enable blanket approvals. Verify advice yourself. Log substantive recommendations, what you accepted or rejected and why. If a tool is unavailable, check the cause, try a supported recovery, report the exact limitation and keep making progress with independent local review. Retry when available. Never claim an invocation that did not happen. Neither Codex nor Gemini is a runtime dependency.
5. Keep a short `STATUS.md` with the build ID, current checkpoint, latest explicit playtest response, decisions, unresolved issues, test results, artifact paths and next action. Keep a requirements-to-evidence table in `ACCEPTANCE.md`. Update both after meaningful progress and before pauses or context handoffs. On restart, read them and this brief, inspect the working tree, then resume at the first unmet requirement. Record my later changes separately. Never edit these acceptance criteria down to match the build.
6. Work autonomously between playtests. Run the software, reproduce failures, fix them and rerun relevant tests. Try alternative implementations when an approach fails. Avoid repeated progress reports without new evidence. If a dependency blocks a checkpoint, keep that check open and build independent features in parallel. Exhaust independent work before asking about an external blocker. Respect permissions and resource limits. Do not publish, pay for services, alter live infrastructure, expose ports to the internet or overwrite personal data.

## Explicit requests to pause

I request that you **pause the active goal at each of P1, P2, P3, P4, P5 and P6** when that checkpoint is ready for my hands-on test. These are six separate requests. Resuming one checkpoint lets you proceed to the next. Do not stop for research, scaffolding, a test suite alone or another noninteractive step.

- First run the checkpoint yourself and fix anything that prevents the advertised interaction. Provide a stable, versioned build and a one-command launcher that works from the repository root on CachyOS. Start it for me if you have access to my interactive desktop. Keep a relaunchable copy if processes will end with your session. Use isolated playtest accounts, ports and storage. I should be able to test without my brothers being online.
- Save the exact state as `AWAITING_PLAYTEST Pn`, finish or park all worker edits and stop changes to this build, server and test data. Give me the build path, exact launch and reset commands, controls, three things to try in under five minutes, known limitations and the next milestone. State which tests you already ran.
- Use the runtime’s actual goal pause control if available and confirm its status. If it cannot pause on your behalf, explicitly tell me to use `/goal pause` and leave the checkpoint awaiting input. Never mark the goal complete to force a stop. No timed auto-resume, polling loops, background edits or silent timeout approvals.
- Wait for an explicit resume or instruction to skip that playtest. Where goal mode is active I can use `/goal resume`. Read my latest feedback before doing more work. If I request fixes, fix and retest the same checkpoint, then offer the revised build again. A question or bug report alone is not approval to advance. Record completed checkpoints so an interruption cannot cause a repeat or a skip. Skipping my playtest never waives technical checks.
- After I resume P6, complete the final audit. A change that materially alters the tested experience requires a replacement P6. Documentation and packaging fixes need regression checks without another routine pause.

## Product boundaries and research

Build an original, general-purpose virtual tabletop and private league for our own decks. Use an existing, separately licensed rules engine for Magic compatibility. Keep its rules and bot logic behind an adapter. Give the tabletop an original visual identity. Do not clone a commercial game, reproduce a branded interface, or ship protected card faces, backs, rulebooks or product art without permission. Work with user-supplied materials and authorized data sources. A missing image must never prevent play.

**No AI-generated artwork, even temporarily.** This applies to all agents, mockups, tests, textures, UI illustrations, icons, promotional material and placeholders. Use only permitted official material and licensed, human-made assets from traceable repositories. Plain type and simple geometry are sufficient while assembling the scene. Lighting, shaders and physical motion are fine. Keep a manifest of source URLs, creators, permissions, attribution, checksums and local-only restrictions. Skip assets of uncertain provenance. Build a check that flags untracked assets in release packages.

Start with the following sources. Inspect actual versions, schemas, usage terms and upstream code before committing. Record the revisions and the results of each feasibility test.

- Evaluate [XMage](https://github.com/magefree/mage) first and [Forge](https://github.com/Card-Forge/forge) as an alternative. Prove that a supported adapter can start a real three-seat match, deliver a different private view to each seat, handle a decision, receive a result and recover after a disconnect. Investigate save and restore early. Never assume a convenient web API, deterministic replay or historical rules support. Prefer a small bridge in the engine’s language over coupling the client to its internal objects. Keep one authority per match.
- Check [current rules](https://magic.wizards.com/en/rules), the [Commander format](https://magic.wizards.com/en/formats/commander) and applicable ban lists. Use dated primary sources for historical profiles. The [rules history archive](https://github.com/LaurieCheers/CompRulesHistory) is a research lead. Verify early periods separately.
- Evaluate [MTGJSON decks](https://mtgjson.com/data-models/deck/), [sealed products](https://mtgjson.com/data-models/sealed-product/), [product contents](https://mtgjson.com/data-models/sealed-product/sealed-product-contents/), [identifiers](https://mtgjson.com/data-models/identifiers/) and [booster models](https://mtgjson.com/data-models/booster/). Check [Scryfall bulk data](https://scryfall.com/docs/api/bulk-data) for authorized metadata. Separate permission to use factual data from permission to use art. Keep external requests out of the match loop.
- For a fresh project, prefer a native Godot 4 client, a small authoritative league service and PostgreSQL via Docker Compose. Verify export, gamepad support and renderer performance early. Package the server to run privately on my existing Warehouse host over LAN or Tailscale. Test in isolation. Do not assume access to Warehouse. Explain any stack change with evidence and proceed.

## Implementation order and playable checkpoints

### P1 · Let me feel the cards

Launch the real client straight into a practice session at a warmly lit table with a shuffled practice deck and a hand. I can draw, fan and reorder my hand, lift a card to inspect it, turn it sideways, place it anywhere, collect it into a pile and shuffle. Include cancel, undo for safe moves, reset and a way to deal again. Both mouse and controller must work. Provide a baseline frame-time capture.

- Use a stable, gently angled camera, legible full card proportions, subtle edge thickness, soft contact shadows, readable piles, sleeves and restrained foil reflections that respond to tilt. Prefer a single convincing room over a menu of unfinished backdrops. Use quiet, adjustable card sounds and a cinematic environment that keeps the table in focus. Keep faces readable under every light.
- Dragging must track the pointer directly. Clicking a moving card must act on its current identity. Make inspection immediate, high resolution and dismissible without losing selection. Offer optional snap-to-row and free placement. Preserve deliberate arrangements. Do not make a physics engine knock over the board.
- Separate authoritative state from presentation. A valid action remains available during travel, shuffle, tap, reveal and pack-opening animations. Retarget or skip old motion, reconcile rejected actions cleanly and never expose a hidden face early. Offer reduced motion and instant presentation. Test a second action before the first animation ends.
- Provide `./playtest` or an equally simple launcher, with neutral numbered test cards available offline. At this checkpoint I should be judging how it feels to handle cards.

**Pause for my P1 playtest.**

### P2 · Put us at one table

Add private registration, sign-in, a persistent lobby and independent seats. Prioritize three players. Also support two and four, including a fourth bot later. Provide a launcher such as `./playtest --three` that opens three separately authenticated client processes against a disposable server. Use individual account sessions, private invitations, a maintained authentication library and protected transport. Test that another user cannot reclaim my seat.

- Give everyone visible public play areas, private hands, face-down objects, libraries, discard piles, revealed zones, counters, dice, tokens, life totals, public pointing and explicit reveals. Players choose what to show. Do not transmit private selections or hover locations. Allow rearrangement without changing a game fact. Make it easy to focus an opponent and return. Keep the room alive after the game. No turn clock by default.
- The server checks ownership and permissions, handles shuffles and random results, orders actions, rejects stale or duplicate requests and sends per-seat views. Hidden card names, images, IDs, order, search data and selectable actions must stay out of unauthorized messages, logs, cache hints and replays. Inspect actual client payloads, including reconnect snapshots. Hiding a rendered card is insufficient.
- Support disconnect, seat reclaim, suspend and resume. Save durable snapshots plus whatever the provider needs to recover outstanding choices. Pin protocol, engine, deck, catalog, rules and reward versions. Reconnect during a decision, restart the server, reorder or repeat messages and verify the same public state and correct private view for each seat. Keep unrelated room data isolated.
- Give me an easy way to test a dropped connection and reconnect without killing unrelated services.

**Pause for my P2 playtest.**

### P3 · Play Commander from start to finish

Connect the tabletop to the proven external engine. I should be able to sit down with two bots immediately or use three human clients. Include a quick saved scenario near a consequential choice and a fresh full-length game. Demonstrate a complete game through the same paths real players use. Keep our tabletop visible and interactive for all decisions.

- Offer an engine-enforced mode, a casual mode with explicit house settings and a free table with manual resolution. Make enforcement status visible before joining. Unsupported interactions must be disclosed before starting. Never silently switch modes, remove cards or fake an outcome.
- Exercise the provider’s actual Commander validation and decisions. Cover deck count and identity, singleton exceptions, multiple eligible commanders, starting life and mulligans, command-zone choices, per-commander tax, combat damage by commander and opponent, and player elimination while others continue. Test separate damage totals for partners, changes of controller, and noncombat damage. Check current rules at the pinned revision. Also allow ordinary constructed play.
- Keep choices in human hands. By default, players pick which lands to tap and how to pay for a spell. Optional payment suggestions must be previewable and editable. Support real priority windows, stack responses, explicit stops, combat assignments, optional triggers, ordered choices and cancellations. Automate required bookkeeping. Never use a forced visual delay to control priority. Allow players to slow down and ask why a choice is illegal without leaking another hand.
- Provide a clear action history, readable decision prompts and an optional beginner explanation. In casual mode offer consent-based takebacks only where state can be restored. Never claim a revealed secret becomes unknown. Bots must use legal observations. Do not send game state to an LLM.
- Show an automated test of a real three-seat finish, plus a recovery test with a response pending. A terminal-state fixture alone is insufficient. Keep the manual table available even when the provider is down.

**Pause for my P3 playtest.**

### P4 · Bring a real box to the table

Connect accounts to a universal collection across eras. Let me create a fresh test account and try the whole onboarding and import flow. Include an account that already owns some of the same cards.

- After registering, choose **exactly three distinct premade decks** from both real, verified preconstructed products and original curated beginner lists. Show playstyle, complexity, era eligibility and contents first. Supply enough meaningful choices to mix both types. Each selected deck and every included copy become permanently owned in one transaction. Preserve an immutable list and a separately editable version. Duplicate submissions and reconnects cannot grant another three.
- Keep a searchable complete catalog separate from ownership. Cover every card and printing in the pinned authorized source data. Build a versioned bulk import, refresh and rollback path. Reconcile each source row, including alternate printings and exceptions. Report exact counts for identity, printing, art availability and engine support separately. Use an indexed local catalog, visible-row rendering and bounded asynchronous image caching. Differentiate faces, alternate treatments, finishes, language, quantities, tokens and the card’s original release. Keep unsupported cards searchable, importable and usable on the free table. Provide a neutral readable reference if art is missing. Never count a search result as proof of automated rules support.
- Track physical imports and digital grants separately in one inventory with acquisition history. Provide physical-only, digital-only, combined and unrestricted sandbox filters. Let one copy appear in multiple saved lists. Validate quantities inside a chosen list. Supply ordinary basic lands for digital building without falsely recording them as physical possessions. Preserve the original printing on newer versions of a deck.
- Include fast search, a binder view, filters, deck editing, plain-text list import/export, deck validation and a sample hand. Show which cards are missing and which rule or setting excludes a deck. A pasted deck list alone must never silently grant inventory.
- **Type a UPC or EAN, preview the product, confirm once, then play it.** Accept keyboard-style scanners. Preserve leading zeros, validate checksums and normalize equivalent codes. Use a locally indexed, sourced mapping from barcode to one or more product IDs. Resolve those IDs to real deck manifests. Verify the mapping independently of retailer SKUs. Never invent a code or substitute a set ID.
- For an assortment ask which variant the person owns. For a fixed bundle show all included decks. For an unknown barcode support search by name, set and year, then remember a correctable local association. One person’s selection must never turn a shared code into a globally unique match. Track region, evidence and uncertainty. Allow separately confirmed second copies and corrections. Retrying one import must be idempotent. No receipt, redemption key or global one-use lock.
- Show fixed deck contents, exact printings and finishes when known, with tokens and accessories separate. Flag uncertain variants. Skip random physical contents such as sample packs with a short explanation. No phone, webcam, OCR or individual physical booster entry.

Exercise the following cases through the actual importer and product index. Expand coverage beyond the fixtures and report how many records are unique, ambiguous or unmapped.

| Input | Required behavior |
| --- | --- |
| `195166134536` | [Wizards lists five Starter Commander choices](https://wpn.wizards.com/en/products/starter-commander-decks). Offer the five choices. Choose one, preview it and save exactly one 100-card deck. Count tokens separately. A second sibling can pick a different deck. |
| `195166232324` | [Wizards lists a fixed 2023 Starter Kit](https://wpn.wizards.com/en/products/magic-the-gathering-starter-kit-2023). Preview both 60-card decks. Confirming the whole kit saves two lists and credits 120 cards, preserving duplicates. |
| Bad check digit, unknown valid code, canceled preview, repeated confirmation | Explain the error or offer search. Canceled actions grant nothing. A repeated request grants the intended contents once. |
| `653569993414` and `0653569993414` | Check the [Modern Event Deck UPC](https://toywiz.com/mtg-march-of-the-multitudes-modern-event-deck/) against the [EAN listing](https://www.ebay.com/itm/297776284033) and a verified deck manifest. Both forms should find the same product. Keep the sideboard separate. Removing that physical import must leave digital copies intact. |

**Pause for my P4 playtest.**

### P5 · Change eras and open the rewards

Keep **card pool**, **format**, **rules revision**, **enforcement** and **ownership** as separate settings. Show their combined meaning in plain language before anyone readies up. Use the same saved settings during resume, rematch and reward settlement.

- Offer Origins (1993–1999), Classic (1999–2009), Modernization (2009–2014), Contemporary (2014–2019), Current (2019 onward), plus All Ages. These are league presets. Define nonoverlapping exact cutoffs in data, using Sixth Edition, Magic 2010, a documented 2014 release and the London mulligan transition as anchors. Test cards on both sides of every cutoff. Show the precise date on demand.
- Default to cumulative releases through the selected period. Offer cards introduced within the period only. Use first eligible release for identity and an optional period-printing restriction for aesthetics. Reward products still come from the era played, even for cumulative games. For All Ages draw from all eligible products.
- Offer contemporary rules with historical cards and authentic dated historical play as separate choices. Include at least one sourced, playable historical profile per past era. Pin applicable rules, errata, format availability and ban list to the selected date. Restrict anachronistic combinations to clearly marked house games. An era filter with today’s rules cannot pass historical acceptance.
- Prove behavioral differences using paired scenarios, such as [the 2009 changes](https://magic.wizards.com/en/news/feature/rules-changes-2009-06-10) and [the 2019 mulligan change](https://magic.wizards.com/en/news/announcements/london-mulligan-2019-06-03). State exactly which decisions the provider enforces and which need the players. A dated, guided manual profile must supply the actual period-specific procedure and supporting reference. Never advertise unverified profiles as authentic or manual steps as automated. Require a real enforced historical difference as well as manual fallback. If evidence or integration is missing, keep the affected acceptance item open.

Keep the all-human rewards fixed. Treat the bot amounts and edge cases below as configurable defaults.

| Completed match | Each participating human | Human winner’s extra |
| --- | --- | --- |
| Eligible all-human league game | Three random digital boosters from the played era, including for eliminated players | One new premade deck with all its cards |
| Eligible match with any bot | One random digital booster from the played era | One more booster |
| Sandbox, free table, aborted game or test fixture | None | None |

- Use an authoritative final result. For eligible casual games that need manual adjudication, require agreement on the result. A draw grants participation rewards only. A disconnect is never a result. Resolve concessions through the provider. Display eligibility before the match. Never award packs to bots.
- Give the winner a previously unowned eligible deck. Use verified products or clearly labeled original curated lists. Check eligibility before the game. If the eligible catalog is exhausted, supply a distinct validated custom list, never a renamed duplicate. Avoid dead ends in early eras. Offer clearly marked temporary loaner decks when no owned list qualifies.
- Select product types and sheet weights from versioned booster definitions where available. Mark house packs clearly. Store each pack and its fixed outcome or private reproducible seed durably. Keep contents hidden until opened. Allow one card at a time, reveal all and instant opening. Let us show a pull to the table by choice. Credit digital copies exactly once, including duplicates. Never add real-world booster contents.
- Test retries, concurrent opens, replayed match results and a crash between writing and acknowledging a grant. After recovery the same pack must yield the same cards and credit them once. Add a disposable quick test that reaches the reward screen in minutes without a production cheat or a fake match result.

**Pause for my P5 playtest.**

### P6 · Install the release candidate

Hand me the actual packages my family would use. Include a portable Windows x64 build, a native Linux x86-64 build tested on CachyOS and SteamOS, Steam Deck launch instructions, and the self-hosted server bundle. Package runtime dependencies where permitted and provide clear setup and diagnostics for optional local assets and required external software. No editor, developer toolchain, storefront, paid account, Proton dependency or public matchmaking. Include a private address field, connection test and actionable version mismatch message.

- From clean installs verify cross-play with Windows and CachyOS, then replace the Linux seat with a Steam Deck. Test a real controller at 1280×800, including registration, text entry, deck import, inspection, every required decision, pack opening and reconnect. Provide consistent focus, back/cancel, readable button prompts, scalable text and adjustable effects. No mandatory drag-only or hover-only interaction. Check 1920×1080 and 2560×1440 desktops. Inspect the rendered output for overlap and obscured targets on a crowded board.
- Target **120+ FPS** at 1080p on a named representative low or midrange desktop, with uncapped/high-refresh options, and **60 FPS** at 1280×800 on Deck, with a 90 Hz option where supported. Choose and document reference hardware and settings before tuning. Never replace them with faster hardware to claim a pass. Measure the release build at the intended visual quality.
- Benchmark a repeatable three-player scene with 60 visible permanents, piles, markers, a moving hand, card inspection, camera focus changes, legal prompts and effects. Run three 60-second samples after warmup. Save raw frame times, GPU, CPU, OS, driver, settings, resolution and build ID. For each run require mean ≥120 FPS and p95 frame time ≤8.34 ms on desktop. For the Deck use mean ≥59 FPS at a 60 cap and p95 ≤16.9 ms. Report p99, worst spikes and cold-cache behavior separately. Test that network delays, asset loads, catalog scrolling and engine calculations never block input or the render loop. Use measured evidence to optimize.
- Include short reproducible diagnostics for platforms you cannot access. Run all possible automated checks first. Accept real device reports for the same build from me or an authorized runner. A cross-compile, headless test or resized window does not prove Windows, hardware performance or Steam Deck support. Label missing checks as pending. Use this playtest to collect any missing device evidence.
- Give each brother a short Windows quick-start. Give me a tested Compose setup, environment template without credentials, persistent volumes, health checks, backup, restore, upgrade and rollback instructions. Demonstrate restoring accounts, inventory, unopened rewards and a suspended game into a separate instance. Keep playtest data away from personal collections. Provide checksums, version numbers, license and asset notices, and commands to reproduce the packages.

**Pause for my P6 playtest.**

## Final audit and stopping rule

After I resume P6, use a fresh reviewer and a clean install to check the opening win scenario against the actual release artifacts. Maintain a single release-check command that reports pass, fail or unverified per requirement. Store the test evidence beside the build, with redacted logs and a manifest linking evidence to the build ID. Recheck fixes. A skipped test, mock, hard-coded demo response or worker’s assertion never counts as a pass.

| Required evidence | Pass condition |
| --- | --- |
| Three-person session | Real independent clients complete a provider-backed Commander game, including disconnect and restart recovery. A second session works with the Deck. |
| Table feel | Direct manipulation, readable full cards, no animation blocking and mouse/controller parity demonstrated at the intended resolutions. |
| Data and history | Reconciled counts against the pinned catalog, manual access for unsupported cards, validated printing and era boundaries, and dated behavior tests. |
| Collection | Three permanent starter grants per account, both kinds of decks, real UPC cases, a playable imported list and no accidental duplicate ownership. |
| Progression | Exact human and reduced AI results, pack opening and deck editing survive retries, logout, restart and restore. |
| Reliability | No known data loss, secret disclosure, match-breaking error, unfinishable required decision or broken required install. Recovery and failure paths exercised. |
| Delivery | Actual launchable packages, platform and performance evidence, clean-server proof, guides, asset audit and reproducible build commands. |

Defaults must work without configuration. Optional suggestions do not block release. Defer the mobile companion and physical booster or single-card capture. Keep trading, voice chat, campaigns and extra formats on the wishlist. No public distribution, monetization or telemetry. Leave room for extensions without building them now.

If anything fails, continue fixing it. If all remaining work depends on missing access, hardware evidence or a decision only I can make, preserve the best playable build and identify the smallest concrete unblocker. Label an otherwise finished build **release candidate, verification pending**. If implementation is incomplete, label the last working milestone and state what is missing. Never lower a gate, invent a result or mark the goal complete in that state.

Only declare **final build ready** when the full checklist passes. Lead the final handoff with the three download or local artifact paths, how to start the server, how we connect and what was verified. Include evidence, any approved scope changes and remaining minor issues. End with what my brothers and I need for our first game together.
