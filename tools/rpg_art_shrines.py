"""Biome shrines for the Wildcraft schools - ORIGINAL art in the Sprout
Lands style, a batch module for tools/gen_rpg_art.py (see its docstring).

One 32x32 shrine per school, each with a ruined state (broken, toppled,
unlit, overgrown) and a restored state (whole, glyph lit), plus a 3-frame
"awakening" strip of the restored shrine for the moment it comes back to
life. The silhouettes differ per school:

  Bloom  (meadow)     a mossy standing stone wound with flowering vines
  Frost  (Snowlands)  an ice-crystal obelisk on a snow-capped plinth
  Ember  (campfire)   a brick hearth-pillar carrying a fire brazier
  Hollow (fall/graves) a pointed-arch headstone in fallen leaves, with a
                      ghost-light wisp

Extra ramps are sampled from the Sorry pack: snow from winter sprites.png,
weathered grave stone from halloween/Graves.png, fall leaves and brick
from halloween/fall_trees.png, flower pink from the premium flowers.

Grid letters: 1-4 stone ramp, 5-8 accent ramp (vine flowers / snow /
brick / leaves), a-c + w the school glyph (lit or dimmed), e-h greens,
k ground shadow, plus a few per-shrine extras noted inline.
"""

from PIL import Image

from gen_rpg_art import (GLYPH_MARK, SCHOOL_GLOW, SCHOOLS, SHADOW, STONE,
                         hx, palette, ramp, render, strip)

SNOW = ramp("F3F4E7", "E6F3DB", "C8EACB", "97BB8E", "6E967C")      # winter sprites
GRAVE = ramp("B0B9AA", "909B8F", "818B83", "606765", "545959")     # Graves.png
LEAVES = ramp("F2CF8C", "EEBA77", "D79E61", "BA7C54", "865161")    # fall trees
BRICK = ramp("E3AC6C", "C98D5A", "A16159", "865161", "6B4B5B")     # fall trees bark
PETAL = ramp("F3D8C5", "E8B5AC", "D99A9A", "BD757E", "A35B70")     # premium flowers
ASH = ramp("C1C8B9", "9DA89A", "818B83", "6B7470", "545959")

# A 7x7 glyph ring; the school's own 3x3 rune mark (from gen_rpg_art's
# glyph seeds) goes in the middle.
GLYPH_RING = [
    "..abb..",
    ".a...b.",
    "a.....c",
    "a.....c",
    "b.....c",
    ".b...c.",
    "..ccc..",
]


def _glyph(school):
    g = [list(r) for r in GLYPH_RING]
    for j, row in enumerate(GLYPH_MARK[school]):
        for i, ch in enumerate(row):
            if ch != ".":
                g[2 + j][2 + i] = "w"
    return ["".join(r) for r in g]


def _grid(rows, glyph=None, at=None, top_pad=4):
    """Pad the authored rows to 32x32 (blank rows on top, so the ground
    line sits at the bottom) and stamp the glyph at (x, y) of the authored
    rows."""
    g = [list(r.ljust(32, ".")[:32]) for r in rows]
    if glyph:
        gx, gy = at
        for j, row in enumerate(glyph):
            for i, ch in enumerate(row):
                if ch != ".":
                    g[gy + j][gx + i] = ch
    g = [["."] * 32 for _ in range(top_pad)] + g
    while len(g) < 32:
        g.append(["."] * 32)
    return ["".join(r) for r in g[:32]]


def _pal(school, stone, accent, lit):
    rp = SCHOOLS[school]
    pal = palette(stone, accent, rp)
    if lit:
        pal["w"] = (SCHOOL_GLOW[school], rp[4])
    else:
        # Unlit: the glyph and crystals sink to the ramp's dark end.
        pal["a"] = (rp[2], rp[4])
        pal["b"] = (rp[3], rp[4])
        pal["c"] = (rp[3], rp[4])
        pal["w"] = (rp[2], rp[4])
    return pal


# ---------------------------------------------------------------------------
# Bloom: mossy menhir with flowering vines.
BLOOM_RESTORED = [
    "................................",
    "...............hg...............",
    "...........hhg.hgg2h............",
    "..........hgg22g2222hh..........",
    "..........11222222222h..........",
    "...........12222222233..........",
    "..........1122222222233.........",
    "..........1222222222233.........",
    "..........1222222222233.........",
    "..........1222222222333.........",
    ".........f1222222222333.........",
    "........f.g222222222333.........",
    "........ff12222222223336........",
    ".........g12222222223356........",
    "........6g122222222233g.........",
    ".......565h222222222333g........",
    "........6.g222222222333.gf......",
    ".........fh222222222333h........",
    ".........g1222222222333g........",
    "........6g1222222222333gf.......",
    ".......565h22222222233344.......",
    "........6gg22222222233344.......",
    ".......1111111111111111111......",
    "......122222222222222222233.....",
    "......233333333333333333344.....",
    ".....efe..f..6.........gfe......",
    "....effgf.efe565......efggf.....",
    ".....kkkkkkkkkkkkkkkkkkkkkk.....",
]
BLOOM_RUINED = [
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "...........1.....1..............",
    "..........h12...122.............",
    "..........g122.12223............",
    ".........fg122222233............",
    "........ffg122222333............",
    ".........gh122222333............",
    "........hgg1222222333...........",
    ".........gh22222222333..........",
    "..........g2222222233h..........",
    ".........11111111111111.........",
    ".11222221222222222222g223.......",
    "1g22222h2333333333333gg34.......",
    "1gg22222hh..........ghh..12.....",
    "2hhg333h4hf..........efg.234....",
    ".kkkkkkkkkkkkkkkkkkkkkkkkkk.kk..",
]

# ---------------------------------------------------------------------------
# Frost: ice obelisk on a snow-capped plinth, icicles under the cap.
FROST_RESTORED = [
    "...............a................",
    "..............aab...............",
    "..............abb...............",
    ".............aabbc..............",
    ".............abwbc..............",
    ".............abwbc..............",
    "............aabwbcc.............",
    "............abwwbbc.............",
    "............abwbbbc.............",
    "...........aabwbbbcc............",
    "...........abbwbbbbc............",
    ".........a.abbbbbbbc..a.........",
    "........aab.abbbbbcc.abb........",
    "........abc.abbbbcc..abc........",
    "........abc..bbbccc..abc........",
    "........5555555555555555........",
    ".......556666666666666667.......",
    "........1a2b22222222b2a3........",
    "........12a2222222222a33........",
    "........1222222222222233........",
    "........1222222222222233........",
    "........1222222222222233........",
    "........1222222222222233........",
    "........1222222222222233........",
    ".......555222222222222566.......",
    "......55666633333333366667......",
    ".....5566666666666666666677.....",
    "......kkkkkkkkkkkkkkkkkkkk......",
]
FROST_RUINED = [
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "..............a.b...............",
    ".............aab.bc.............",
    ".............abbbcc.............",
    "............abbcccc.............",
    "........5555555555555555........",
    ".......556666666666666667.......",
    "........1222222222222223........",
    "........12222224222222233.......",
    "........12222224422222233.......",
    "........1222222.4222222233......",
    "........1222222224222233........",
    "........12222222242222233.......",
    "........1222222222422233........",
    ".a.....5552222222224225666...ab.",
    "abc..55666633333333366667...abc.",
    ".bc.5566666666666666666677..cc..",
    "..kk.kkkkkkkkkkkkkkkkkkkk....kk.",
]

# ---------------------------------------------------------------------------
# Ember: brick hearth-pillar with a fire brazier (fire = school ramp).
EMBER_RESTORED = [
    "................................",
    "...............a................",
    "..............aa..a.............",
    "............a.aba.aa............",
    "............aabbaaba............",
    "...........aabbwbbbaa...........",
    "...........abbwwwbbba...........",
    "..........aabwwwwwbbca..........",
    "..........abbwwwwbbcca..........",
    "........111111111111111.........",
    "........122222222222233.........",
    ".........1233333333334..........",
    "..........12222222234...........",
    ".........5555555555556..........",
    ".........5666766676667..........",
    ".........5777777777777..........",
    ".........5676667666766..........",
    ".........5777777777777..........",
    ".........5666766676667..........",
    ".........5777777777777..........",
    ".........5676667666766..........",
    ".........5777777777777..........",
    ".........5666766676667..........",
    "........11111111111111..........",
    ".......1222222222222233.........",
    ".......2333333333333344.........",
    "......efe............gfe........",
    ".......kkkkkkkkkkkkkkkkk........",
]
EMBER_RUINED = [
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "...........12...................",
    ".........5122233..56............",
    ".........56622337.566...........",
    ".........5777777777777..........",
    ".........5676667666.............",
    ".........5777777777777..........",
    ".........5666766676667..........",
    ".........5777777777777..........",
    ".........5676667666766..........",
    "..1111...5777777777777..........",
    ".122223.11111111111111..........",
    "1222233122222222222223356.......",
    "1233334.333333333333344667..566.",
    ".12234...efe..........gfe..5667.",
    "..kkkk.kkkkkkkkkkkkkkkkk....kkk.",
]

# ---------------------------------------------------------------------------
# Hollow: pointed-arch headstone in fallen leaves; a ghost-light wisp
# floats above it once restored.
HOLLOW_RESTORED = [
    "...............1.......ab.......",
    "..............123.....awwb......",
    "...............2.......bc.......",
    "...............2................",
    "..............123...............",
    "..............1223..............",
    ".............122223.............",
    "............12222223............",
    "...........1222222223...........",
    "..........122222222233..........",
    "..........124444444233..........",
    "..........142222222433..........",
    "..........142222222433..........",
    "..........142222222433..........",
    "..........142222222433..........",
    "..........142222222433..........",
    "..........142222222433..........",
    "..........142222222433..........",
    "..........144444444433..........",
    "..........122222222233..........",
    "..........122222222233..........",
    ".........11222222222334.........",
    "........1222222222222334........",
    "........2333333333333344........",
    "......5656..5.56.65..6565.......",
    ".....565665656.75656.56656......",
    "......kkkkkkkkkkkkkkkkkkkk......",
]
HOLLOW_RUINED = [
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "..............1.2...............",
    ".............12.223.............",
    ".............1222223............",
    "............12444442............",
    "............14222224............",
    "...........142222224............",
    "...........142222224............",
    "...........14222224.............",
    "..........142222224.............",
    "..........142222224.............",
    "..........14444444433...........",
    "..........122222222233..........",
    "..........122222222233..........",
    ".........11222222222334.........",
    "........12222222222223345.1223..",
    "......5656.33333335656565.2334..",
    ".....56566565656756565665665665.",
    "....5656656567565665665656656...",
    ".....kkkkkkkkkkkkkkkkkkkkkkkkk..",
]

SHRINES = {
    # school: (stone, accent, restored, ruined, glyph-at restored, ruined)
    "bloom": (STONE, PETAL, BLOOM_RESTORED, BLOOM_RUINED, (12, 9), (12, 15)),
    "frost": (STONE, SNOW, FROST_RESTORED, FROST_RUINED, (13, 18), (13, 18)),
    "ember": (STONE, BRICK, EMBER_RESTORED, EMBER_RUINED, (12, 15), (12, 16)),
    "hollow": (GRAVE, LEAVES, HOLLOW_RESTORED, HOLLOW_RUINED, (12, 11), (13, 11)),
}
DESC = {
    "bloom": "Bloom (meadow) shrine: mossy standing stone with flowering vines",
    "frost": "Frost (Snowlands) shrine: ice obelisk on a snow-capped plinth",
    "ember": "Ember (campfire) shrine: brick hearth-pillar with a fire brazier",
    "hollow": "Hollow (fall/graves) shrine: arched headstone in fallen leaves",
}


def _awaken(img, school, glyph_at, f):
    """Awakening frame f (0-2): motes of the school's glow rise around the
    glyph; on the last frame the glyph flares to its lightest tones."""
    out = img.copy()
    px = out.load()
    rp, glow = SCHOOLS[school], SCHOOL_GLOW[school]
    gx, gy = glyph_at[0] + 3, glyph_at[1] + 3 + 4  # glyph centre, padded
    motes = {
        0: [],
        1: [(-6, -2), (6, -1), (-4, -6), (5, -6), (0, -9)],
        2: [(-8, -4), (8, -3), (-6, -9), (7, -9), (-1, -12), (2, -5), (-3, -3)],
    }[f]
    for dx, dy in motes:
        x, y = gx + dx, gy + dy
        if 0 <= x < 32 and 0 <= y < 32 and px[x, y][3] == 0:
            px[x, y] = glow
            for ox, oy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                xx, yy = x + ox, y + oy
                if 0 <= xx < 32 and 0 <= yy < 32 and px[xx, yy][3] == 0:
                    px[xx, yy] = rp[1] if f == 2 else rp[2]
    if f == 2:
        lift = {rp[1]: rp[0], rp[2]: rp[1], rp[3]: rp[2]}
        for y in range(max(0, gy - 4), min(32, gy + 4)):
            for x in range(max(0, gx - 4), min(32, gx + 4)):
                if px[x, y] in lift:
                    px[x, y] = lift[px[x, y]]
    return out


def build():
    s = {}
    for school, (stone, accent, rest, ruin, at_rest, at_ruin) in SHRINES.items():
        glyph = _glyph(school)
        lit = render(_grid(rest, glyph, at_rest), _pal(school, stone, accent, True),
                     shadow_below=True)
        dark = render(_grid(ruin, glyph, at_ruin), _pal(school, stone, accent, False),
                      shadow_below=True)
        s[f"shrine_{school}_ruined"] = (dark, f"{DESC[school]} - ruined (32x32)", 32)
        s[f"shrine_{school}_restored"] = (lit, f"{DESC[school]} - restored (32x32)", 32)
        s[f"shrine_{school}_glow"] = (strip([_awaken(lit, school, at_rest, f) for f in range(3)]),
                                      f"{school.title()} shrine awakening, 3 frames (32x32 each)", 32)
    return s
