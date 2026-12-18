# P3 follow-up · Let the table keep moving

Apply this to the current build and preserve the project’s existing work. I want to be able to say “go to combat,” “before you attack,” or “in response” with one gesture. The people at the table decide when to think. Five seconds is too long to wait for nothing and too short to think through an important play.

## Fix the existing interaction

Trace one turn through the input handler, engine adapter, server, client messages and presentation. Find the actual source of the countdown. Remove all fixed response delays, countdowns, automatic passes based on elapsed time and animation-completion conditions on legal actions. Do not replace them with a shorter or hidden timer. Keep infrastructure timeouts separate from gameplay. A lost connection never means “pass.”

Keep the existing rules engine authoritative. It still handles every legal priority opportunity, even those the UI skips. Use the selected rules revision. Change how people express decisions. Never create a reaction race.

## Default table controls

| Player intent | Interaction | Effect |
| --- | --- | --- |
| “Go to combat” or “Your turn” | Select the destination on the phase strip | Offer a shortcut. Stop at the earliest required decision, new event outside the agreement or requested stop. |
| “After blockers” or “On your end step” | Tap that point on the strip in advance | Set a private, one-use stop for the specified turn. Tap again to remove it. Honor it even with no visible play. |
| “That’s fine” | Tap **Pass** or press Space / controller A while the pass action is focused | Pass once for this decision. Never carry a held key into another decision. |
| “I’m good through these triggers” | Choose **Pass these** from the pass control | Pass on the current known sequence. Stop for new objects, changed targets, new options, requested stops or mandatory decisions. Keep later responses available. |
| “In response” | Pick up an eligible card or activate a permanent directly | Start normal targeting and payment. Cancel returns to the same decision. No preliminary yes/no dialog. |
| “Hold up” | Tap a persistent hand control or a dedicated key / bumper | Cancel future automatic passes for this player and request the next legal priority. If already deciding, stay there. Acknowledge the point the server can still honor. |
| “I respond to my own spell” | Select **Keep priority** before committing a cast | Suppress the usual post-cast pass for that cast. Keep full control available for complex turns. |

Names and bindings are defaults. Keep them remappable and separate pass from confirm while targeting, typing or paying. Show the active shortcut privately with an accessible cancel action.

## When the server can advance

1. Honor mandatory choices, full control and requested stops first. Never pick optional effects, targets, payments, attackers or blockers to keep play moving.
2. In assisted play, immediately pass for a player with no relevant legal action when the engine can establish that safely. Respect preselected stops even then. Untapped lands alone should not manufacture a prompt. Check more than the hand. Consider abilities, other zones, alternate costs and unusual timing permissions. If uncertain, preserve the choice.
3. Otherwise require a current, applicable player authorization. Let people indicate a pass early on a visible pending spell, privately and independently. Consume those intentions in engine order, never by network speed. Tie each to the exact decision context. An intervening play invalidates stale passes. Never count silence, a card animation or looking away as permission.
4. An unexpected spell or ability must break a general shortcut before the affected response opportunity. Check nontargeted effects too. If a player wants finer control, offer a private shortcut for a known repeated ability from a particular source. Never assume that an available instant means the player wants a prompt on every empty step.
5. When a human decision remains, leave the spell on the table. Show its controller, targets and the next effect. Give the deciding player a quiet cue and a single contextual pass action. Everyone can inspect the board, arrange their hand and plan. Keep uncommitted plans private. No dimmed board, automatic zoom, mandatory dialogue or future state reveal.
6. Resolve only what the engine authorizes, one object at a time. Reevaluate after each resolution. Never grant priority during resolution. A late “hold up” cannot retroactively counter a resolved spell. Handle consensual casual takebacks separately and never rely on rewinding revealed information.

Never publish why another player paused, what they could cast or which stops they set. Timing can still provide clues. Offer manual priority independent of hand contents for players who want fewer such clues.

## Prove it with three seats

- **Quiet turn.** With matching passes and no pending decisions, one End Turn gesture reaches the next real choice. Show zero timer waits and zero intermediate confirmation clicks. Include a normal land play and ordinary mana payment. Check a separate land-trigger case.
- **The instant that is always available.** Hold an instant playable at many points. Set a stop after blockers and yield through uneventful steps. Reach the requested window before damage without prompting at each step. An intervening spell or required choice breaks the shortcut earlier.
- **Unexpected response.** Seat A casts a spell. B passes. C responds. A and B both have fresh opportunities in order. B’s previous pass cannot be reused. Repeat with an effect that has no targets and with a response to a response.
- **No speed test.** Leave a real choice open for 30 seconds. The same decision remains playable. Test a stop before casting, simultaneous pass intentions, repeat keydown, delayed messages, reconnect during targeting and a stale request after resolution.
- **Check the feel.** Run a crowded turn with repeated triggers. Count manual passes, required gameplay choices and wall-clock delays introduced by the app separately. Compare with the old build. Report what the player experienced alongside test counts.

Give me a runnable playtest with a quiet path, a surprise response and a stop after blocks. Follow the project’s existing milestone pause instructions. Preserve my earlier progress and do not restart the build plan.

Reference the [current comprehensive rules](https://magic.wizards.com/en/rules) on timing, priority and taking shortcuts. The assisted controls are design choices for this private table. Keep them separate from the rules themselves.
