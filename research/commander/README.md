# Commander provider checks

Run with OpenJDK 27, unzip and the [pinned XMage release](https://github.com/magefree/mage/releases/tag/xmage_1.4.63V2).

    PATH=/tmp/mtg-engine-p1/usr/lib/jvm/java-27-openjdk/bin:$PATH bash research/commander/test.sh /tmp/mtg-engine-p1/mage.zip

Checked 2026-12-15 against the [Wizards rules page](https://magic.wizards.com/en/rules) and its [November 6, 2026 comprehensive rules](https://media.wizards.com/2026/downloads/MagicCompRules%2020261106.txt), SHA-256 524f5195a1e5f54bb13c735edf399ac717a4458e2713f398d1a3e6877186b829. Relevant sections are 103.5c (free multiplayer mulligan), 702.124 (partners), 903.4–903.7 (identity, construction, setup), 903.8 (tax), 903.9 (zone options) and 903.10a / 704.6c (21 combat damage per commander). The [Commander overview](https://magic.wizards.com/en/formats/commander) and [official banned list](https://magic.wizards.com/en/banned-restricted-list) were inspected the same day. Black Lotus is a banned-list sentinel. Full ban-list parity remains unverified.

The isolated fixture uses XMage's real validator, game initialization, player decisions, zone moves, damage, controller change and state-based actions. XMage stores commanders in its internal sideboard field. They count toward the 100, with no playable sideboard. The tax check injects spell-cast events directly into the provider watcher and measures the additional mana from the commander cost function. It does not cast spells or test mana payment. Damage uses the player damage API outside a combat phase. These are provider regression tests, not a complete match, interactive adapter test, graveyard/exile choice test or recovery proof. Run only with assertions enabled.
