# Proposal: Fall & Halloween content (Sorry pack drop, Nov 2026)

New in `itch/SproutLands/Sprout Sorry pack/Early Access/halloween/`. None of it
is wired in yet. This is how each piece could fit what the game already does.

| Asset | Fit | Effort |
|---|---|---|
| `fall_grass.png`, `fall_trees.png`, `dirt_path.png`, `tile_path.png` | A **seasonal autumn palette**: on real-world dates from Oct 1 to Nov 30 (the game already runs on the wall clock), meadow ground and oak trees swap to the fall art. Grass/path blobs go through the existing autotile slicing in `prep_assets.py` (`emit_autotile`). Purely visual, no save change. | M |
| `carved_halloween_pumpkins.png`, `candels.png` | **Buildables** in the Hammer cycle (Building ~10): a jack-o'-lantern that casts warm light like a Lamp/Campfire, plus candles as furniture on floors. Uses the existing light pass and furniture-variant cycling (A restyles). Pumpkin crop → carve with the Axe. | S |
| `candy_and_pumkinpie.png` | **Foods**: Pumpkin Pie (cooked at the Campfire from Pumpkin + Wheat + Egg) heals in the mine; candy drops from the new mobs. | S |
| `Graves.png` | **Decoration** in a rare "old graveyard" field feature (like hedge mazes: decided per tile from the world seed), with buildable graves for players who want them. | S |
| `spider_biom_tiles.png`, `Spider_nest.png`, `mobs/*spider*` | A **Spider Woods** mine theme or overworld sub-biome: webbed ground, nests as gatherable nodes (silk for a new item), and five spider colors as hopping foes reusing `core/mine_combat`'s slime AI. | L |
| `mobs/chost_spritesheet.png` | **Ghosts** that drift over graveyards at night only (`core::darkness`), harmless and tameable with candy, a nod to the cat's fish-taming. | M |
| `mobs/little_*_mouse.png` | **Ambient critters** in barns and homes (like the existing critter system); the cat chases them. | S |

Suggested order: pumpkins + candles + pie (quick, uses existing systems), then
the seasonal palette, then ghosts/graveyard, with spiders last.

Licensing: Cup Nooble confirmed on itch.io that the Sorry pack can be used in
commercial games. As with the other packs, only the sliced `gfx/` frames get
committed, never the pack itself.
