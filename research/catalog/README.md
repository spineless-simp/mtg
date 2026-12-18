# Product feasibility, 2026-12-15

Reproduce from the repository root with a temporary directory and internet access.

```sh
dir=$(mktemp -d)
for set in SCD WOE MD1; do
    curl -fsSL "https://mtgjson.com/api/v5/$set.json" -o "$dir/$set.json" || exit 1
done
python3 research/catalog/verify.py "$dir"
```

See evidence.txt for SHA-256, version, canonical GTIN-14, product UUIDs and quantities (main, commander, sideboard). The upstream links track a rolling version. [DeckList](https://mtgjson.com/api/v5/DeckList.json) contained 3,169 entries on revision 5.3.0+20261215, including non-playable packs. Filter explicitly by product contents and deck type. The test verifies both directions of product linkage and sums copies. None of these products supplied barcode fields under identifiers. The mapping below was checked separately.

- [Wizards](https://wpn.wizards.com/en/products/starter-commander-decks) gives 195166134536 for five alternatives. Ask which one every time. Each includes ten double-sided tokens excluded from its 100 cards. The downloaded decks have empty token arrays. Carry accessory counts independently and flag unresolved token identities.
- [Wizards](https://wpn.wizards.com/en/products/magic-the-gathering-starter-kit-2023) gives 195166232324 for one kit. Both 60-card lists share one sealed UUID.
- [ToyWiz](https://toywiz.com/mtg-march-of-the-multitudes-modern-event-deck/) explicitly lists UPC 653569993414. [eBay](https://www.ebay.com/itm/297776284033) lists EAN 0653569993414 for the same Modern Event Deck. This is retailer evidence with less certainty than a manufacturer listing. Preserve original scan strings separately from the normalized lookup key.

These English listings do not establish global region coverage. This is a source probe only. Import transactions, unknown-code handling, cross-set printing resolution, catalog reconciliation, booster collation and Scryfall use remain open. [MTGJSON's license](https://mtgjson.com/license/) includes MIT notice obligations for software. Audit third-party data rights separately before packaging. No card assets or source exports are bundled here.
