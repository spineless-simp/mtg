# XMage feasibility probe

Run with a JDK (tested with OpenJDK 27.0.1.1), unzip, sha256sum, timeout and local loopback access.

    bash research/engine/test.sh /path/to/mage-full_1.4.63-dev_2026-11-17_18-06.zip

[Upstream release](https://github.com/magefree/mage/releases/tag/xmage_1.4.63V2). The script pins the tested ZIP by SHA-256 and extracts only server libraries and plugins to a temporary directory. No provider binaries or art are bundled. The JDK warned about reflective final field mutation in Watcher. Recheck before upgrading.

Observed on CachyOS with the pinned release, exit 0. Three disjoint seven-card GameView hands matched each seat's actual cards, opponent hand maps were empty, and the first mulligan callback survived loopback EOF. A second socket received the same prompt with the game still paused and identical private IDs checked in memory. Three keeps and normal AI play produced the engine result “Player Seat2 is the winner” using short Forest-only libraries of 15, 18 and 21 cards.

Scope is an embedded FreeForAll game using public Java classes inspected via javap. This does not validate a legal Commander deck, authenticated remote clients, all view fields, or durable recovery. Only the prompt and count crossed the socket. The callback retains a live stack. GameImpl.loadGameStates alone offers no evidence that a suspended choice survives process death. Exercise that separately before selecting a provider. Full license review and Forge comparison remain open. Upstream HEADs observed separately via git ls-remote were magefree/mage f4112a90215c6c28597e2e049b5587d7b13e7fd0 and Card-Forge/forge c539c1640b9547e052e8ef2c5b51882c5818900c. These HEADs were not used to build the test.
