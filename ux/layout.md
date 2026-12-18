# UX2 battlefield composition

The wide layout reserves the foreground for the viewer. All opponents sit upright along the far edge, with equal space and one directly selectable region per player. The logical canvas is 1280 × 800. The board ends at y = 580 to protect the hand. The projected camera and window scaling are handled by the renderer.

| Players | Each far seat | Local seat | Width of each far zone slot |
| --- | --- | --- | --- |
| 2 | 1248 × 272 | 1248 × 294 | 82 |
| 3 | 618 × 296 | 1248 × 270 | 66 |
| 4 | 408 × 314 | 1248 × 252 | 53 |
| Focus | One selected seat occupies 1248 × 574 | | 110 |

Every seat reserves a 36-unit header and a 2 × 2 zone rail. Focus preserves the mapping between seat indices and players. The other rectangles become empty until focus clears.

## Four-player comparison

Run from the project root.

```sh
g++ -O2 -Wall -Wextra -std=c++20 ux/layout_test.cpp -o /tmp/layout && /tmp/layout
```

These are measured **logical portrait widths** from the packing algorithm before camera projection. The literal four-sided alternative gives each side a 306 × 574 strip facing its owner, and the top and bottom players 612 × 283 each. The upright variant keeps those strips but turns the side players' cards toward the viewer. The same ordered inputs and packing algorithm are used for each composition.

| Board per player | Wide, local / opponents | Four-sided, local / sides | Upright sides, local / sides | Focus |
| --- | --- | --- | --- | --- |
| 8 permanents | 101.5 / 59.5 | 80.2 / 81.5 | 80.2 / 67.1 | 177.9 |
| 16 permanents | 69.8 / 44.0 | 52.6 / 54.7 | 52.6 / 45.9 | 117.7 |
| 120 objects including 100 tokens | 69.8 / 36.1 | 45.5 / 42.6 | 45.5 / 42.4 | 101.4 |
| 36 distinct permanents | 45.6 / 28.4 | 36.8 / 33.6 | 36.8 / 34.5 | 82.9 |

Wide gives the viewer 53% larger local card widths in the token scenario, enough space to act on the two foreground rows. The other players' widths decrease by 15–21% versus the literal arrangement. Focus increases an opponent's width from 36.1 to 101.4. A 28-unit card still needs inspection for text. This choice prioritizes local manipulation and upright presentation. The test measures geometry only. Verify legibility, targeting and ease of switching focus in the playtest.

## Crowded boards

The 120-object test uses 17 independent permanents, three attachments including a nested attachment, and 100 tokens in four groups distinguished by tap state and counters. Groups preserve every member's presentation ID. A key is safe only when all relevant public characteristics and actions match. Leave it empty for anything uncertain. IDs must be unique, positive and local to the board. Resolve faces through the authorized projection separately.

Up to four attachments fan behind each host with a selectable left strip. Larger piles, missing hosts and cycles receive independent slots. Expanded mode separates attachments and group members. Layout reserves space for both orientations and checks all four projected corners at rest, with independent tests for focus, zone containment, attachment exposure and full ID coverage through 257 distinct objects per seat. Badges and labels are renderer responsibilities. Recompute on a changed projection, focus or expansion state.
