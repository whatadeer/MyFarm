#!/usr/bin/env python3
"""Generate ORIGINAL survival-RPG pixel art in the Sprout Lands style.

Cup Nooble's Sprout Lands packs have no art for the RPG layer (Wildcraft
magic, smithing, alchemy, combat, shrines), so this script draws it from
scratch, the same way tools/prep_assets.py draws the pig, fox and friends:
hand-authored letter grids rendered with colour ramps sampled from the
packs' own sprites (the hex values below were read off the sheets in
itch/SproutLands/), then finished with the packs' conventions:

  * every region gets a 1px outline in the darkest tone of its OWN ramp
    (Sprout Lands never uses a single black/purple line around items);
  * inventory icons get the packs' 1px cream sticker halo (#F3F4E7),
    4-connected, exactly like the ingots, gems and potions;
  * world objects stand on the #504086 purple ground shadow;
  * crop-like plants have no outline on their early stages and sit on a
    #DCB98A soil patch, like the pack's farming plants.

Output goes to art/rpg/ (one PNG per sprite or strip, plus
contact_sheet.png). It does NOT touch gfx/ or prep_assets.py - nothing
here is wired into the game build yet.

The packs are not needed to run this script (no pixels are copied from
them); pass --compare to also write a review image that puts the new
sprites next to real pack sprites - that one reads itch/SproutLands/ and
goes to a scratch path, never into the repo.

Usage:  python tools/gen_rpg_art.py [--compare OUT.png] [--itch DIR]
"""

import argparse
import importlib
import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
OUT = ROOT / "art" / "rpg"


def hx(s):
    s = s.lstrip("#")
    return (int(s[0:2], 16), int(s[2:4], 16), int(s[4:6], 16), 255)


# ---------------------------------------------------------------------------
# Ramps: four tones light -> dark, then the outline colour. All sampled from
# pack sprites (named in the comment).
def ramp(*hexes):
    return tuple(hx(h) for h in hexes)


WOOD = ramp("DCB98A", "C49A6C", "AA7959", "90625D", "754C60")    # work station, crates
STONE = ramp("C1C8B9", "9DA89A", "818B83", "6B7470", "545959")   # rocks, pickaxe head
IRON = ramp("DCE0D2", "C1C8B9", "9DA89A", "818B83", "6B7470")    # iron ingot
COPPER = ramp("F2CF8C", "EEBA77", "D79E61", "BA7C54", "865161")  # copper ingot
GOLD = ramp("F3F3BF", "F0E57F", "DBC161", "B59240", "7D5C4F")    # gold nugget
GEM = ramp("BCB7E1", "9D9AD5", "8A83C9", "7973B5", "5C4E92")     # purple crystal
GREEN = ramp("C0D470", "A4C263", "8DB15D", "78A158", "67835C")   # crop leaves
LEATHER = ramp("C49A6C", "AA7959", "90625D", "754C60", "6B4B5B")
WOOL = ramp("F3F2C0", "F3D8C5", "E8CFA6", "C49A6C", "90625D")    # alpaca/cream
RED = ramp("F3D8C5", "D99A9A", "BD757E", "AF6776", "713970")     # red potion
CAST_IRON = ramp("9DA89A", "818B83", "6B7470", "545959", "474A4B")  # campfire stones
GLASS = ramp("F3F4E7", "DCE0D2", "C1C8B9", "9DA89A", "6B7470")   # jar glass
SOIL = ramp("CDBD9B", "BAA58C", "AC977E", "9D866F", "865161")    # darker soil tiles

# Wildcraft schools.
BLOOM = ramp("D2E077", "A4C263", "8DB15D", "78A158", "67835C")   # meadow greens
FROST = ramp("B1E0BE", "9BD4C3", "7BA6B4", "658CA1", "577297")   # diamond
EMBER = ramp("EAE178", "EEBA77", "D79E61", "BD757E", "8A4A70")   # fire animation
HOLLOW = ramp("EBD6E0", "A77BB3", "90689F", "7B568C", "694A87")  # purple mushroom
SCHOOLS = {"bloom": BLOOM, "frost": FROST, "ember": EMBER, "hollow": HOLLOW}
SCHOOL_GLOW = {"bloom": hx("F0EFB9"), "frost": hx("E8F4EE"),
               "ember": hx("F3F2C0"), "hollow": hx("EBD6E0")}

HALO = hx("F3F4E7")       # item sticker halo
SHADOW = hx("504086")     # world-object ground shadow / critter outline
CREAM = hx("F3F2C0")
YELLOW = hx("EAE178")
SOILPATCH = hx("DCB98A")  # the little dirt patch under crops
SOILDARK = hx("C49A6C")


def palette(p=STONE, q=WOOD, r=IRON, extra=None):
    """Letter -> (colour, outline colour or None)."""
    pal = {}
    for letters, rp in (("1234", p), ("5678", q), ("abcd", r), ("efgh", GREEN)):
        for ch, col in zip(letters, rp[:4]):
            pal[ch] = (col, rp[4])
    pal["o"] = (p[4], p[4])
    pal["O"] = (q[4], q[4])
    pal["n"] = (r[4], r[4])
    pal["j"] = (GREEN[4], GREEN[4])
    pal["w"] = (CREAM, p[4])
    pal["x"] = (HALO, p[4])
    pal["y"] = (YELLOW, p[4])
    pal["k"] = (SHADOW, None)
    pal["s"] = (SOILPATCH, None)
    pal["t"] = (SOILDARK, None)
    if extra:
        pal.update(extra)
    return pal


def render(grid, pal, outline=True, halo=False, shadow_below=False):
    h = len(grid)
    w = max(len(r) for r in grid)
    img = Image.new("RGBA", (w, h))
    px = img.load()
    outl = {}
    for y, row in enumerate(grid):
        for x, ch in enumerate(row):
            if ch in ". ":
                continue
            col, oc = pal[ch]
            px[x, y] = col
            outl[(x, y)] = oc
    if outline:
        add = {}
        for y in range(h):
            for x in range(w):
                if px[x, y][3]:
                    continue
                # Prefer the neighbour above (outline hugs the top/sides in
                # the material's own dark), then sides, then below.
                for dx, dy in ((0, 1), (-1, 0), (1, 0), (0, -1)):
                    q = (x + dx, y + dy)
                    if q in outl and outl[q] is not None:
                        oc = outl[q]
                        if shadow_below and dy == -1 and y >= h // 2:
                            oc = SHADOW
                        add[(x, y)] = oc
                        break
        for (x, y), c in add.items():
            px[x, y] = c
    if halo:
        add_halo(img)
    return img


def add_halo(img, col=HALO):
    px = img.load()
    w, h = img.size
    add = []
    for y in range(h):
        for x in range(w):
            if px[x, y][3]:
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                xx, yy = x + dx, y + dy
                if 0 <= xx < w and 0 <= yy < h and px[xx, yy][3] and px[xx, yy] != col:
                    add.append((x, y))
                    break
    for p in add:
        px[p] = col
    return img


def strip(frames):
    w = sum(f.width for f in frames)
    h = max(f.height for f in frames)
    out = Image.new("RGBA", (w, h))
    x = 0
    for f in frames:
        out.alpha_composite(f, (x, h - f.height))
        x += f.width
    return out


# ---------------------------------------------------------------------------
# Wildcraft: glyph seeds and glyph plants.
#
# Each school's glyph is a 3x3 rune mark: Bloom a sprig, Frost a star,
# Ember a flame, Hollow a crescent.
GLYPH_MARK = {
    "bloom":  [".w.", "www", ".w."],
    "frost":  ["w.w", ".w.", "w.w"],
    "ember":  [".w.", "ww.", "www"],
    "hollow": ["ww.", "w..", "ww."],
}

SEED = [
    "................",
    "................",
    "........fg......",
    ".......fgh......",
    "......2233......",
    ".....122333.....",
    "....12222333....",
    "....12222333....",
    "...1222223334...",
    "...1222223334...",
    "...2222233334...",
    "....22233334....",
    "....33333344....",
    ".....334444.....",
    "................",
    "................",
]


def glyph_seed(school):
    g = [list(r) for r in SEED]
    for j, row in enumerate(GLYPH_MARK[school]):
        for i, ch in enumerate(row):
            if ch != ".":
                g[7 + j][6 + i] = ch
    pal = palette(SCHOOLS[school], extra={"w": (SCHOOL_GLOW[school], SCHOOLS[school][4])})
    return render(["".join(r) for r in g], pal, halo=True)


# Stages 1-3 are shared shapes (school colour only on the bud); stage 4 is
# each school's own bloom. Soil patch letters s/t carry no outline.
STAGE1 = [
    "................", "................", "................", "................",
    "................", "................", "................", "................",
    "................", "................",
    "................",
    "........f.......",
    ".......fg2......",
    "......ssg3ss....",
    ".....sssssss....",
    "......sssss.....",
]
STAGE2 = [
    "................", "................", "................", "................",
    "................", "................", "................",
    "................",
    "........12......",
    "........23......",
    ".....ef.g.fe....",
    "......fggg......",
    "........g.......",
    "......ssgsss....",
    ".....sssssss....",
    "......sssss.....",
]
STAGE3 = [
    "................", "................", "................", "................",
    "................",
    ".......122......",
    "......12w23.....",
    "......12223.....",
    ".......233......",
    "..eef...g..fee..",
    "...effg.g.gff...",
    ".....fggggg.....",
    "........gh......",
    "......ssghss....",
    ".....sssssss....",
    "......sssss.....",
]
STAGE4 = {
    # Bloom: a five-lobed meadow rosette with a glowing heart.
    "bloom": [
        "................",
        ".......11.......",
        "....11.12.11....",
        "...1122222211...",
        "....12wwww23....",
        "..1122wyyw2233..",
        "..1222wyyw2333..",
        "....22wwww33....",
        "...2233333344...",
        "....33..g..44...",
        "..eef...g...fe..",
        "...effg.g.gff...",
        ".....fggggg.....",
        "......ssghss....",
        ".....sssssss....",
        "......sssss.....",
    ],
    # Frost: a cluster of ice shards.
    "frost": [
        "........1.......",
        ".......12.......",
        "...1...12.......",
        "...12..123..1...",
        "...123.123.12...",
        "....23w1w3.23...",
        "....233w2312....",
        ".....233233.....",
        "......2333......",
        ".......g........",
        "..eef..g...fe...",
        "...effgg.gff....",
        ".....fggggg.....",
        "......sggsss....",
        ".....sssssss....",
        "......sssss.....",
    ],
    # Ember: a flame-shaped bulb, like a coal held in petals.
    "ember": [
        "........1.......",
        ".......11.......",
        ".......121......",
        "......1221.1....",
        "....1.12y21.....",
        "....11yyyy21....",
        "....12ywwy22....",
        "....12ywwy32....",
        ".....23yy33.....",
        "......3443......",
        "..eef...g...fe..",
        "...effg.g.gff...",
        ".....fggggg.....",
        "......ssghss....",
        ".....sssssss....",
        "......sssss.....",
    ],
    # Hollow: a drooping lantern pod with a ghost-light inside.
    "hollow": [
        "................",
        ".......hhgg.....",
        "......h....g....",
        ".....h......g...",
        "....122.....g...",
        "...12w23....h...",
        "...1www3....h...",
        "...2ww33...gh...",
        "...23334..gh....",
        "....344..gh.....",
        "......f.gh..fe..",
        "...effg.g.gff...",
        ".....fggggg.....",
        "......ssghss....",
        ".....sssssss....",
        "......sssss.....",
    ],
}


def glyph_plant(school):
    rp = SCHOOLS[school]
    pal = palette(rp, extra={"w": (SCHOOL_GLOW[school], rp[4]), "y": (rp[0], rp[4])})
    if school == "bloom":
        # Bloom's petals are green like the leaves, so its heart glows a
        # warm cream instead of a lighter green.
        pal["y"] = (hx("F0EFB9"), rp[4])
    frames = [render(STAGE1, pal), render(STAGE2, pal),
              render(STAGE3, pal), render(STAGE4[school], pal)]
    return frames


# ---------------------------------------------------------------------------
# Enchanted soil: a tileable patch of tilled dark soil threaded with faint
# rune-light, 2 frames of shimmer.
ENCH_SOIL = [
    "1111111111111111",
    "1122111111111221",
    "1222111111112221",
    "1111111aaa111111",
    "11111aa...aa1111",
    "1111a.......a111",
    "1111a...b...a121",
    "112a...bbb...a22",
    "122a....b....a11",
    "111a.........a11",
    "1111a.......a111",
    "1111a.......a111",
    "11111aa...aa1111",
    "1221111aaa111111",
    "1222111111112211",
    "1111111111111111",
]


def enchanted_soil():
    """Tilled soil with a faint glyph ring (tileable), 2-frame shimmer: the
    ring and its centre swap between the Bloom-gold and Hollow-violet
    glints."""
    gold, violet = hx("F0EFB9"), hx("BCB7E1")
    frames = []
    for f in range(2):
        img = Image.new("RGBA", (16, 16))
        px = img.load()
        for y in range(16):
            for x in range(16):
                ch = ENCH_SOIL[y][x]
                px[x, y] = {"1": SOIL[0], "2": SOIL[1], ".": SOIL[0]}.get(ch, SOIL[0])
                if ch == "a":
                    # ring: alternate glints, rotating between frames
                    px[x, y] = (violet if (x + y + f) % 3 else gold)
                    if (x * 7 + y * 3 + f) % 5 == 0:
                        px[x, y] = SOIL[2]
                elif ch == "b":
                    px[x, y] = gold if f == 0 else violet
        frames.append(img)
    return strip(frames)


# ---------------------------------------------------------------------------
# Cast / impact effects, procedural. 3 frames each per school, 16x16, no
# halo. Frames are built as letter canvases (school ramp tones 1-3, glow w)
# and then outlined in the school's outline tone, like the pack's fire
# animation (which outlines its flame in #8A4A70).
PARTICLE = {
    "bloom":  [".1", "23"],                  # leaf-mote
    "frost":  [".1.", "121", ".2."],         # ice shard
    "ember":  [".1.", "12.", ".2."],         # flame tongue
    "hollow": ["12", "23"],                  # wisp
}


def _canvas():
    return [["."] * 16 for _ in range(16)]


def _disc(cv, cx, cy, r, ring=None):
    for y in range(16):
        for x in range(16):
            d = math.hypot(x + 0.5 - cx, y + 0.5 - cy)
            if ring is not None:
                if ring - 1.3 <= d < ring:
                    cv[y][x] = "2" if d < ring - 0.6 else "3"
                continue
            if d < r:
                cv[y][x] = ("w" if d < r * 0.4 else "1" if d < r * 0.7
                            else "2" if d < r * 0.9 else "3")


def _put(cv, x, y, shape):
    for dy, row in enumerate(shape):
        for dx, ch in enumerate(row):
            if ch != "." and 1 <= x + dx < 15 and 1 <= y + dy < 15:
                cv[y + dy][x + dx] = ch


def _ring_of(cv, n, r, phase, shape, cx=8, cy=8, squash=1.0):
    for k in range(n):
        a = phase + k * 2 * math.pi / n
        x = int(round(cx + r * math.cos(a) - len(shape[0]) / 2))
        y = int(round(cy + r * squash * math.sin(a) - len(shape) / 2))
        _put(cv, x, y, shape)


def effects(school):
    rp = SCHOOLS[school]
    pal = palette(rp, extra={"w": (SCHOOL_GLOW[school], rp[4])})
    part = PARTICLE[school]
    spark = ["w"]
    cast, impact = [], []
    # Cast: three motes spiral in and up while the core gathers.
    for f, (r, core) in enumerate(((6.0, 1.6), (3.8, 2.6), (0.0, 3.6))):
        cv = _canvas()
        if r:
            _ring_of(cv, 3, r, -math.pi / 2 + f * 0.8, part, cy=9, squash=0.8)
        else:
            _ring_of(cv, 4, 6.2, math.pi / 4, spark, cy=8)
        _disc(cv, 8, 9 - f, core)
        cast.append(render(["".join(r) for r in cv], pal))
    # Impact: flash, expanding ring, scattered fragments.
    for f in range(3):
        cv = _canvas()
        if f == 0:
            _disc(cv, 8, 8, 5.0)
            _ring_of(cv, 4, 6.4, 0, spark)
        elif f == 1:
            _disc(cv, 8, 8, 0, ring=6.4)
            _disc(cv, 8, 8, 2.0)
            _ring_of(cv, 4, 6.0, math.pi / 4, part)
        else:
            _ring_of(cv, 6, 5.6, 0.3, part)
            _ring_of(cv, 3, 2.5, 1.2, spark)
        impact.append(render(["".join(r) for r in cv], pal))
    return strip(cast), strip(impact)


# ---------------------------------------------------------------------------
# Item icons (halo). Letters: 1-4 primary ramp, 5-8 secondary, a-d tertiary.
SAP_ICON = [
    "................",
    "................",
    ".......2........",
    "......122.......",
    "......1223......",
    ".....12223......",
    ".....1w223.fg...",
    "....1w22233fgh..",
    "....1w222333h...",
    "....12222333....",
    "....22223334....",
    ".....233334.....",
    "......3344......",
    "................",
    "................",
    "................",
]

SWORD = [
    "................",
    "................",
    ".............1..",
    "............123.",
    "...........123..",
    "..........123...",
    ".........123....",
    "....a...123.....",
    "....bb.123......",
    ".....bc23.......",
    "......576c......",
    ".....576.cd.....",
    "....576.........",
    "...ab6..........",
    "...bc...........",
    "................",
]

HELMET = [
    "................",
    "................",
    "................",
    "......1112......",
    "....11222223....",
    "...1122222233...",
    "...1222222233...",
    "...1222222333...",
    "...2333333334...",
    "...5555555556...",
    "...2333..2334...",
    "...233....334...",
    "...33......44...",
    "................",
    "................",
    "................",
]
CHESTPLATE = [
    "................",
    "................",
    "....11....23....",
    "...1122..2233...",
    "..112222222333..",
    "..122222222333..",
    "..1.1222223.3...",
    "....1222223.....",
    "....1222233.....",
    "....5555556.....",
    "....2222333.....",
    "....2223334.....",
    ".....33344......",
    "................",
    "................",
    "................",
]
SHIELD = [
    "................",
    "................",
    "...a55555556b...",
    "...a56666667b...",
    "...a56666677b...",
    "...a56aabb77b...",
    "...a56abbc77b...",
    "...a66abcc77c...",
    "....a66bc77c....",
    "....a6677778c...",
    ".....a67778c....",
    "......a778c.....",
    ".......bcc......",
    "................",
    "................",
    "................",
]
BOOTS = [
    "................",
    "................",
    "................",
    "...5556..5556...",
    "...5667..5667...",
    "...5667..5667...",
    "...5667..5667...",
    "...56677.56677..",
    "..556677556677..",
    "..666777666777..",
    "..aaabbbaaabbb..",
    "................",
    "................",
    "................",
    "................",
    "................",
]

WOOL_HAT = [
    "................",
    "................",
    ".......11.......",
    "......1112......",
    "................",
    ".....122223.....",
    "....12222233....",
    "....12222233....",
    "...1222222333...",
    "...5656565656...",
    "...6767676767...",
    "................",
    "................",
    "................",
    "................",
    "................",
]
SCARF = [
    "................",
    "................",
    "...11222223.....",
    "..12......23....",
    "..12......23....",
    "...12....1223...",
    "....1222562233..",
    ".......5623.23..",
    ".......1223.12..",
    ".......5623.56..",
    ".......1223.12..",
    ".......2333.23..",
    ".......4.4..4...",
    "................",
    "................",
    "................",
]
MITTENS = [
    "................",
    "................",
    "................",
    "....12.....12...",
    "...1223...1223..",
    "...12231..12231.",
    "...122223.122223",
    "...12223..12223.",
    "...12223..12223.",
    "...22333..22333.",
    "...56565..56565.",
    "................",
    "................",
    "................",
    "................",
    "................",
]
COAT = [
    "................",
    "................",
    "...aab..aab.....",
    "..a1122bc223....",
    "..a1222b2233c...",
    ".a11222b22233c..",
    ".a1.222b223.3c..",
    ".ab.122b223.cc..",
    "....122b223.....",
    "....122b233.....",
    "....222b333.....",
    "...aabbbbbcc....",
    "................",
    "................",
    "................",
    "................",
]

# Potions: four bottle shapes distinct from the pack's round jar.
POTION_HEART = [
    "................",
    ".......56.......",
    ".......56.......",
    "......aaab......",
    ".......xb.......",
    "...xx..x2..xx...",
    "..x12x.12.x12x..",
    "..x1w223222233..",
    "..x1w22222223b..",
    "...x12222223b...",
    "....x222233b....",
    ".....x2233b.....",
    "......x33b......",
    ".......bb.......",
    "................",
    "................",
]
POTION_VIAL = [
    "................",
    "......5566......",
    "......5667......",
    ".....aaaabb.....",
    "......xaab......",
    "......x..b......",
    "......x12b......",
    "......xw2b......",
    "......xw2b......",
    "......x123......",
    "......x223......",
    "......x223......",
    ".......33.......",
    "................",
    "................",
    "................",
]
POTION_FLASK = [
    "................",
    "................",
    ".......56.......",
    ".......67.......",
    "......aaab......",
    "......x..b......",
    "......x..b......",
    ".....x....b.....",
    "....x11222bb....",
    "...x1w222233b...",
    "..x1w22222333b..",
    "..x122222233bb..",
    "...bbbbbbbbbb...",
    "................",
    "................",
    "................",
]
POTION_SQUARE = [
    "................",
    "................",
    "................",
    "......5566......",
    ".....aaaabb.....",
    "......xaab......",
    "....xxx..bbb....",
    "....x......b....",
    "....x122223b....",
    "....xw22233b....",
    "....xw22233b....",
    "....x122333b....",
    "....bbbbbbbb....",
    "................",
    "................",
    "................",
]


def item(grid, p, q=WOOD, r=IRON, **kw):
    return render(grid, palette(p, q, r, **kw), halo=True)




def potion(grid, liquid):
    pal = palette(liquid, WOOD, GLASS)
    pal["x"] = (GLASS[1], GLASS[4])
    pal["w"] = (hx("F3F4E7"), liquid[4])
    return render(grid, pal, halo=True)


# ---------------------------------------------------------------------------
# World objects (ground shadow, no halo).
FORGE = [
    "................",
    "........oo......",
    "........23......",
    "........23......",
    "....11112233....",
    "...1222222233...",
    "..122222222233..",
    "..1222.....233..",
    "..122.yyyy.233..",
    "..12.y7wwy6.33..",
    "..12.y6776y.33..",
    "..12.567765.33..",
    "..123333333334..",
    "..234343434344..",
    "...kkkkkkkkkk...",
    "................",
]
STOVE = [
    "................",
    "..........ab....",
    "..........bc....",
    "...5556...bc....",
    "..566667..bc....",
    "..566677..bc....",
    ".11111111111113.",
    ".12222222222233.",
    ".12a.yyyyyy.d33.",
    ".12a.yGFFGy.d33.",
    ".12a.GFFFFG.d33.",
    ".12addddddddd33.",
    ".12222222222233.",
    ".23333333333334.",
    "..4..........4..",
    "..kkkkkkkkkkkk..",
]
ALCHEMY = [
    "................................",
    "......xx...................bb...",
    "......bc...................bc...",
    ".....bxxc.......55........bccd..",
    "....bAABBc.....5666......bCCDDd.",
    "....bAwABc....566677.....bCwCDd.",
    "....bAAABc...56677778....bCCCDd.",
    ".....bBBc....67777788....bCCDDd.",
    "..1111111111111111111111111111..",
    ".122222222222222222222222222223.",
    ".123333333333333333333333333334.",
    "..2344444444444444444444444234..",
    "..234....................234....",
    "..234....................234....",
    "..234..kkkkkkkkkkkkkkkkk.234....",
    "...kk.....................kk....",
]

def world(grid, p, q=WOOD, r=IRON, extra=None):
    return render(grid, palette(p, q, r, extra), shadow_below=True)


# Shrine, 32x32: a little stone arch housing a glyph stone.
SHRINE_RESTORED = [
    "................................",
    "................................",
    "...............11...............",
    "............11122223............",
    "..........1112222222233.........",
    ".........1122222222222333.......",
    "........11222333333332223.......",
    "........1223........33223.......",
    ".......1223..........3233.......",
    ".......123............333.......",
    ".......123............334.......",
    ".......123....aaab....334.......",
    ".......123...a1w12b...334.......",
    ".......123...aw1w2b...334.......",
    ".......123...a1w12b...334.......",
    ".......123...a1212c...334.......",
    ".......123...ab22cc...334.......",
    ".......123...abbbcc...334.......",
    ".......223..abbbbccc..334.......",
    "......12333333333333333344......",
    ".....1222222222222222222334.....",
    ".....2333333333333333333444.....",
    "......44444444444444444444......",
    ".....efe.................gfe....",
    "....effgf..............efggf....",
    ".....kkkkkkkkkkkkkkkkkkkkkkk....",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
]
SHRINE_RUINED = [
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "........1.......................",
    ".......122......................",
    ".......1223.....................",
    ".......123......................",
    ".......123......................",
    ".......gg3......................",
    ".......ggh......................",
    ".......123....ab................",
    ".......123...a1bc...............",
    ".......123...ab.cc......1.......",
    ".......123...a.bcc.....1223.....",
    ".......123...abbcc.....1234.....",
    ".......223..abbbccc....g334.....",
    "......12333333333333333gg344....",
    ".....1222222222.2222222222334...",
    ".....2333333333.3333333333444...",
    "......44444444444444444444......",
    ".....efe.....12.........1223....",
    "....effgf...1234.......k2334....",
    ".....kkkkkkkkkkkkkkkkkkkkkk.....",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
]

# ---------------------------------------------------------------------------
def build():
    """name -> (image, description, frame width)."""
    s = {}
    for school in SCHOOLS:
        s[f"seed_{school}"] = (glyph_seed(school), f"{school.title()} glyph seed (inventory icon)", 16)
        s[f"plant_{school}"] = (strip(glyph_plant(school)),
                                f"{school.title()} glyph plant, 4 growth stages (16x16 each)", 16)
    s["enchanted_soil"] = (enchanted_soil(), "Enchanted soil tile, 2-frame shimmer (tileable)", 16)
    for school in SCHOOLS:
        c, i = effects(school)
        s[f"fx_{school}_cast"] = (c, f"{school.title()} cast effect, 3 frames", 16)
        s[f"fx_{school}_impact"] = (i, f"{school.title()} impact effect, 3 frames", 16)
    s["icon_sap"] = (item(SAP_ICON, COPPER), "Sap (mana) bar icon", 16)

    s["station_forge"] = (world(FORGE, STONE, EMBER, IRON), "Forge (Smithing station), 16x16", 16)
    fire = {"F": (EMBER[0], EMBER[4]), "G": (EMBER[1], EMBER[4])}
    s["station_stove"] = (world(STOVE, CAST_IRON, COPPER, CAST_IRON, extra=fire),
                          "Cooking stove with pot (Cooking station), 16x16", 16)
    liquids = {"A": (HOLLOW[1], GLASS[4]), "B": (HOLLOW[2], GLASS[4]),
               "C": (BLOOM[1], GLASS[4]), "D": (BLOOM[2], GLASS[4]),
               "x": (hx("F3F4E7"), GLASS[4])}
    s["station_alchemy"] = (world(ALCHEMY, WOOD, COPPER, GLASS, extra=liquids),
                            "Alchemy table with flasks and alembic (Alchemy station), 32x16", 32)

    for tier, rp in (("wood", WOOD), ("stone", STONE), ("copper", COPPER),
                     ("gold", GOLD), ("gem", GEM)):
        guard = LEATHER if tier == "wood" else rp
        s[f"weapon_sword_{tier}"] = (item(SWORD, rp, WOOD, guard), f"{tier.title()} sword (weapon tier icon)", 16)

    s["armor_helmet"] = (item(HELMET, IRON, LEATHER), "Iron helmet", 16)
    s["armor_chest"] = (item(CHESTPLATE, IRON, LEATHER), "Iron chestplate", 16)
    s["armor_shield"] = (item(SHIELD, WOOD, WOOD, IRON), "Wooden shield, iron rim", 16)
    s["armor_boots"] = (item(BOOTS, IRON, LEATHER, LEATHER), "Leather boots", 16)
    s["warm_hat"] = (item(WOOL_HAT, RED, WOOL), "Wool hat (warm clothing)", 16)
    s["warm_scarf"] = (item(SCARF, RED, WOOL), "Scarf (warm clothing)", 16)
    s["warm_mittens"] = (item(MITTENS, WOOL, RED), "Mittens (warm clothing)", 16)
    s["warm_coat"] = (item(COAT, LEATHER, WOOL, WOOL), "Fur-lined coat (warm clothing)", 16)

    s["potion_health"] = (potion(POTION_HEART, RED), "Health potion (heart bottle)", 16)
    s["potion_sap"] = (potion(POTION_VIAL, COPPER), "Sap potion - restores Sap (vial)", 16)
    s["potion_frost"] = (potion(POTION_FLASK, FROST), "Frostward tonic (flask)", 16)
    s["potion_spirit"] = (potion(POTION_SQUARE, HOLLOW), "Spirit draught (square bottle)", 16)

    s["shrine_ruined"] = (render(SHRINE_RUINED, palette(STONE, WOOD, GEM), shadow_below=True),
                          "Shrine, ruined state (32x32)", 32)
    s["shrine_restored"] = (render(SHRINE_RESTORED, palette(STONE, WOOD, GEM), shadow_below=True),
                            "Shrine, restored state (32x32)", 32)
    for mod in EXTRA_MODULES:
        if not (HERE / f"{mod}.py").exists():
            continue
        extra = importlib.import_module(mod).build()
        clash = set(extra) & set(s)
        assert not clash, f"{mod} reuses sprite names: {sorted(clash)}"
        s.update(extra)
    return s


# Further batches live in sibling modules, each with build() returning the
# same name -> (image, description, frame width) mapping. They import the
# helpers above (render, palette, ramps, strip, add_halo) from this file.
EXTRA_MODULES = ["rpg_art_icons", "rpg_art_spirits", "rpg_art_shrines", "rpg_art_bosses"]


def font(size=8):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:
        return ImageFont.load_default()


def contact_sheet(sprites, scale=4, title="MyFarm - original RPG sprites (art/rpg), shown at 4x"):
    """Every sprite at 4x on a pack-grass background, labelled; cells flow
    left to right and wrap, so wide strips and big sprites fit."""
    bg = (0xA4, 0xC2, 0x63, 255)
    ink = (0x50, 0x40, 0x86, 255)
    f = font(11)
    pad, max_w, lab_h, top = 10, 1120, 16, 30
    probe = ImageDraw.Draw(Image.new("RGBA", (1, 1)))
    placed, x, y, row_h = [], pad, top, 0
    for name, (img, _, _) in sprites.items():
        big = img.resize((img.width * scale, img.height * scale), Image.NEAREST)
        cw = max(big.width, int(probe.textlength(name, font=f))) + 20
        if x + cw > max_w and x > pad:
            x, y, row_h = pad, y + row_h, 0
        placed.append((name, big, x, y))
        x += cw
        row_h = max(row_h, big.height + lab_h + pad)
    W = max(max_w, max(px + b.width for _, b, px, _ in placed) + pad)
    sheet = Image.new("RGBA", (W, y + row_h + pad), bg)
    d = ImageDraw.Draw(sheet)
    d.text((pad, 8), title, fill=ink, font=font(13))
    for name, big, px, py in placed:
        sheet.alpha_composite(big, (px, py))
        d.text((px, py + big.height + 2), name, fill=ink, font=f)
    return sheet


def compare_sheet(sprites, itch, out):
    """Review image: new sprites beside real pack sprites (scratch only)."""
    basic = itch / "Sprout Lands - Sprites - premium pack"
    sorry = itch / "Sprout Sorry pack" / "Early Access"
    refs = [
        Image.open(sorry / "Dungeon Pack/tiles/dungeon_items.png").convert("RGBA"),
        Image.open(basic / "Objects/Items/tools and meterials.png").convert("RGBA"),
        Image.open(basic / "Objects/work station.png").convert("RGBA"),
        Image.open(basic / "Objects/Farming Plants.png").convert("RGBA").crop((0, 0, 80, 64)),
        Image.open(sorry / "Sprout winter/fire animation.png").convert("RGBA").crop((0, 0, 64, 16)),
    ]
    mine = [img for img, _, _ in sprites.values()]
    W = 420
    rows = []
    cur, cw = [], 0
    for im in refs + [None] + mine:
        if im is None:
            rows.append(cur)
            cur, cw = [], 0
            continue
        if cw + im.width + 4 > W:
            rows.append(cur)
            cur, cw = [], 0
        cur.append(im)
        cw += im.width + 4
    rows.append(cur)
    H = sum(max((i.height for i in r), default=0) + 4 for r in rows) + 8
    img = Image.new("RGBA", (W, H), (0xA4, 0xC2, 0x63, 255))
    y = 4
    for r in rows:
        x = 4
        for im in r:
            img.alpha_composite(im, (x, y))
            x += im.width + 4
        y += max((i.height for i in r), default=0) + 4
    img.resize((W * 3, H * 3), Image.NEAREST).save(out)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--compare", help="also write a pack-vs-new review PNG here (not in the repo)")
    ap.add_argument("--itch", default=str(ROOT / "itch" / "SproutLands"),
                    help="Sprout Lands folder for --compare")
    a = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    sprites = build()
    for name, (img, _, _) in sprites.items():
        img.save(OUT / f"{name}.png")
    contact_sheet(sprites).save(OUT / "contact_sheet.png")
    if a.compare:
        compare_sheet(sprites, Path(a.itch), a.compare)
    print(f"wrote {len(sprites)} sprites + contact_sheet.png to {OUT}")


if __name__ == "__main__":
    main()
