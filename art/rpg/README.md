# art/rpg - original survival-RPG sprites

Original pixel art in the style of Cup Nooble's Sprout Lands packs, drawn
in code by `tools/gen_rpg_art.py` (re-run it to regenerate everything
here; it does not need the packs). Palettes are sampled from the packs'
own sprites; no pack pixels are copied. Nothing here is wired into the
game build yet: these are source art for the RPG phases.

`contact_sheet.png` shows every sprite at 4x with its file name.

Conventions: inventory icons carry the packs' cream sticker halo; world
objects stand on the `#504086` ground shadow; strips are frames laid out
left to right, 16px wide unless noted.

| File | Size | Use |
|---|---|---|
| `seed_{bloom,frost,ember,hollow}.png` | 16x16 | Glyph seed inventory icon for each Wildcraft school; the 3x3 rune mark shows the school (sprig, star, flame, crescent). |
| `plant_{bloom,frost,ember,hollow}.png` | 64x16 (4 frames) | Glyph plant growth stages 1-4 on enchanted soil. Stage 4 is the school's own bloom: meadow rosette, ice shards, flame bulb, ghost-lantern pod. |
| `enchanted_soil.png` | 32x16 (2 frames) | Enchanted soil tile with a glyph ring; tiles seamlessly; the 2 frames shimmer. |
| `fx_{school}_cast.png` | 48x16 (3 frames) | Spell cast: motes spiral in while the core gathers. |
| `fx_{school}_impact.png` | 48x16 (3 frames) | Spell impact: flash, expanding ring, scattered fragments. |
| `icon_sap.png` | 16x16 | Sap (mana) bar icon: an amber sap drop with a leaf. |
| `station_forge.png` | 16x16 | Smithing station: stone forge with a fire mouth and chimney. |
| `station_stove.png` | 16x16 | Cooking station: cast-iron stove with a copper pot and stovepipe. |
| `station_alchemy.png` | 32x16 | Alchemy station: wooden table with two flasks and a copper alembic. |
| `weapon_sword_{wood,stone,copper,gold,gem}.png` | 16x16 | Weapon icons for the five tiers. |
| `armor_{helmet,chest,shield,boots}.png` | 16x16 | Armour icons: iron helmet, iron chestplate, iron-rimmed wooden shield, leather boots. |
| `warm_{hat,scarf,mittens,coat}.png` | 16x16 | Warm-clothing icons for the cold/survival layer. |
| `potion_{health,sap,frost,spirit}.png` | 16x16 | Potions: health (heart bottle), Sap restore (vial), frostward tonic (flask), spirit draught (square bottle). |
| `shrine_ruined.png` / `shrine_restored.png` | 32x32 | Spiritcraft shrine before and after restoration: broken arch with toppled, unlit glyph stone, then whole arch with the glyph stone glowing. |
| `contact_sheet.png` | - | Review sheet; not a game asset. |
