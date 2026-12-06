"""Icon batch for tools/gen_rpg_art.py: HUD and status icons, the Sap bar
pieces, skill icons, tiered tools, extra weapons, foods, alchemy
ingredients, key items and spell projectiles.

Same conventions as gen_rpg_art.py: letter grids on ramps sampled from the
Sprout Lands packs, ramp-dark outlines, cream sticker halo on inventory
icons. Diagonal tools are plotted with small line/curve helpers rather
than typed out, then outlined the same way.
"""

import math

from PIL import Image

from gen_rpg_art import (BLOOM, COPPER, EMBER, FROST, GEM, GLASS, GOLD, GREEN,
                         HALO, HOLLOW, IRON, LEATHER, RED, SCHOOL_GLOW, SCHOOLS,
                         STONE, SWORD, WOOD, WOOL, add_halo, hx, item, palette,
                         ramp, render, strip)

ROAST = ramp("EEBA77", "D79E61", "BA7C54", "A16159", "865161")  # crop carrot/pumpkin browns
TIERS = (("wood", WOOD), ("stone", STONE), ("copper", COPPER),
         ("gold", GOLD), ("gem", GEM))


def grid_of(cv):
    return ["".join(r) for r in cv]


def canvas(w=16, h=16):
    return [["."] * w for _ in range(h)]


def plot(cv, x, y, ch):
    if 0 <= y < len(cv) and 0 <= x < len(cv[0]):
        cv[y][x] = ch


def diag(cv, x0, y0, n, light, dark):
    """A 2-wide '/' diagonal running down-left from (x0, y0): light on the
    left, dark on the right, like the pack's tool handles."""
    for i in range(n):
        plot(cv, x0 - i, y0 + i, light)
        plot(cv, x0 - i + 1, y0 + i, dark)


def stamp(cv, x, y, rows):
    for dy, r in enumerate(rows):
        for dx, ch in enumerate(r):
            if ch != ".":
                plot(cv, x + dx, y + dy, ch)


# ---------------------------------------------------------------------------
# Tiered tools. Head on ramp 1-4, handle on wood 5-8 (wood tier: the head is
# a darker wood, the handle stays light).
PICK_HEAD = [
    "...1122.....",
    "..1222223...",
    ".12.....233.",
    "12.......23.",
    "1.........3.",
    "..........3.",
]
AXE_HEAD = [
    "..11....",
    ".1w2....",
    "1w222...",
    "1w22233.",
    "1222233.",
    ".12233..",
    "..23....",
]


def pickaxe(rp):
    cv = canvas()
    diag(cv, 10, 4, 9, "6", "7")
    stamp(cv, 2, 2, PICK_HEAD)
    return render(grid_of(cv), palette(rp, WOOD), halo=True)


def axe(rp):
    cv = canvas()
    stamp(cv, 3, 2, AXE_HEAD)
    diag(cv, 11, 2, 11, "6", "7")
    return render(grid_of(cv), palette(rp, WOOD), halo=True)


# ---------------------------------------------------------------------------
# Extra weapons.
STAFF_TOP = [
    ".5..5.",
    ".56.6.",
    "..566.",
]
ORB = [
    ".12.",
    "1w23",
    "1223",
    ".33.",
]


def staff(school):
    rp = SCHOOLS[school]
    cv = canvas()
    diag(cv, 10, 6, 9, "6", "7")
    stamp(cv, 8, 4, STAFF_TOP)
    stamp(cv, 9, 1, ORB)
    pal = palette(rp, WOOD, extra={"w": (SCHOOL_GLOW[school], rp[4])})
    return render(grid_of(cv), pal, halo=True)


BOW = [
    "................",
    "................",
    "......5566......",
    ".....56..x......",
    "....56...x......",
    "....6....x......",
    "...56....x......",
    "...6.....x......",
    "...6.....x......",
    "...67....x......",
    "....6....x......",
    "....67...x......",
    ".....67..x......",
    "......6677......",
    "................",
    "................",
]


def bow():
    pal = palette(STONE, WOOD, extra={"x": (hx("F3F2C0"), hx("9DA89A"))})
    img = render(BOW, pal, halo=True)
    # arrow nocked across the string
    return img


def spear():
    cv = canvas()
    diag(cv, 10, 5, 10, "6", "7")
    stamp(cv, 10, 1, [
        "..1.",
        ".122",
        "1223",
        ".23.",
    ])
    stamp(cv, 9, 5, ["a"])
    return render(grid_of(cv), palette(STONE, WOOD, LEATHER), halo=True)


# ---------------------------------------------------------------------------
# HUD and status icons.
HUNGER = [
    "................",
    "................",
    "....1122........",
    "...122223.......",
    "..12222233......",
    "..12w22233......",
    "..12222333......",
    "...2233334......",
    "....33344.......",
    "........56......",
    ".........56.55..",
    "..........5666..",
    "...........56...",
    "...........66...",
    "................",
    "................",
]
FLAME = [
    "................",
    ".......1........",
    "......12........",
    "......122..1....",
    "....1.1222.12...",
    "....11222212....",
    "...1122ww2223...",
    "...122wwww223...",
    "...12wwyyw223...",
    "...122wyyw233...",
    "....2223323333..",
    "....23333334....",
    ".....334444.....",
    "................",
    "................",
    "................",
]
SNOWFLAKE = [
    "................",
    "................",
    ".......1........",
    "....1.121.1.....",
    ".....1.1.1......",
    "......121.......",
    "..1112w2w2111...",
    "......121.......",
    ".....1.1.1......",
    "....1.121.1.....",
    ".......1........",
    "................",
    "................",
    "................",
    "................",
    "................",
]
HEART = [
    "................",
    "................",
    "................",
    "...112...123....",
    "..1w222.12233...",
    "..1w2222222333..",
    "..12222222233...",
    "...2222222333...",
    "....22223333....",
    ".....223333.....",
    "......2333......",
    ".......33.......",
    "................",
    "................",
    "................",
    "................",
]


def burning():
    """Status: on fire - a redder flame with sparks."""
    hot = ramp("F3F2C0", "EEBA77", "D99A9A", "BD757E", "8A4A70")
    pal = palette(hot, extra={"y": (hx("EAE178"), hot[4])})
    g = [list(r) for r in FLAME]
    for x, y in ((2, 2), (13, 1), (12, 6)):
        g[y][x] = "y"
    return render(["".join(r) for r in g], pal, halo=True)


def wellfed():
    img = render(HEART, palette(ROAST), halo=False)
    # a little sparkle above-right
    px = img.load()
    for x, y in ((12, 1), (12, 3), (11, 2), (13, 2)):
        px[x, y] = hx("F3F2C0")
    px[12, 2] = hx("EAE178")
    return add_halo(img)


def sap_bar():
    """8x8 pieces: left cap, empty middle, full middle, right cap. Frame in
    wood like the UI pack's panels, sap the amber of icon_sap."""
    O, L, M, D = WOOD[4], WOOD[0], WOOD[1], WOOD[3]
    hollow, s1, s2, s3 = hx("6B4B5B"), COPPER[0], COPPER[1], COPPER[2]

    def piece(fill):
        img = Image.new("RGBA", (8, 8))
        px = img.load()
        for x in range(8):
            px[x, 0] = O
            px[x, 1] = L
            for y in (2, 3, 4, 5):
                px[x, y] = fill[y - 2] if fill else hollow
            px[x, 6] = D
            px[x, 7] = O
        return img

    empty = piece(None)
    full = piece((s1, s2, s2, s3))
    left = Image.new("RGBA", (8, 8))
    px = left.load()
    for y in range(8):
        for x in range(8):
            edge = (x == 0 and 2 <= y <= 5) or (x == 1 and y in (1, 6)) or (y in (0, 7) and x >= 2)
            if edge:
                px[x, y] = O
            elif x >= 1 and 1 <= y <= 6 and not (x == 1 and y in (1, 6)):
                px[x, y] = L if (y == 1 or x == 1) else (D if y == 6 else M)
    px[4, 3], px[4, 4], px[5, 3], px[5, 4] = s1, s2, s2, s3  # sap droplet stud
    right = left.transpose(Image.FLIP_LEFT_RIGHT)
    rpx = right.load()
    for y in range(8):  # light from the top-left: right cap's inner edge is dark
        for x in range(8):
            if rpx[x, y] == L and y != 1:
                rpx[x, y] = D
    return strip([left, empty, full, right])


# ---------------------------------------------------------------------------
# Skill icons.
PAN = [
    "................",
    "................",
    "................",
    "....11222.......",
    "...1222223......",
    "..122xxx223.....",
    "..12xxyyx23.....",
    "..12xxyyx233....",
    "..122xxx2236....",
    "...2223333.66...",
    "....33334...66..",
    ".............67.",
    "..............7.",
    "................",
    "................",
    "................",
]
ANVIL = [
    "................",
    "................",
    "................",
    "................",
    "..1111111122....",
    "..12222222223333",
    "...122222223333.",
    ".....122233.....",
    ".....12233......",
    ".....12233......",
    "....1222333.....",
    "...122223333....",
    "...333333334....",
    "................",
    "................",
    "................",
]
FLASK_BUBBLE = [
    "........1.......",
    "......1.........",
    ".......55.1.....",
    ".......56.......",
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
GLYPH_RING = [
    "................",
    "................",
    "......1122......",
    "....11....23....",
    "...1........3...",
    "...1...ww...3...",
    "..1...wyyw...3..",
    "..1...wyyw...3..",
    "...2...ww...3...",
    "...2........3...",
    "....23....33....",
    "......2333......",
    "................",
    "................",
    "................",
    "................",
]


def crossed_swords():
    a = render(SWORD, palette(IRON, WOOD, IRON))
    b = a.transpose(Image.FLIP_LEFT_RIGHT)
    out = Image.new("RGBA", (16, 16))
    out.alpha_composite(b)
    out.alpha_composite(a)
    return add_halo(out)


def alchemy_skill():
    pal = palette(GEM, WOOD, GLASS)
    pal["x"] = (GLASS[1], GLASS[4])
    pal["w"] = (hx("F3F4E7"), GEM[4])
    return render(FLASK_BUBBLE, pal, halo=True)


def spirit_skill():
    pal = palette(HOLLOW, extra={"w": (SCHOOL_GLOW["hollow"], HOLLOW[4]),
                                 "y": (hx("F3F4E7"), HOLLOW[4])})
    return render(GLYPH_RING, pal, halo=True)


# ---------------------------------------------------------------------------
# Foods and alchemy ingredients.
STEW = [
    "................",
    "................",
    "......w..w......",
    ".......w..w.....",
    "......w..w......",
    "................",
    "...1122222223...",
    "..1eeffaaffee3..",
    "..12efaaaafe23..",
    "..12222222223...",
    "...122222233....",
    "....2233333.....",
    ".....334444.....",
    "................",
    "................",
    "................",
]
SKEWER = [
    "................",
    "............5...",
    "...........5....",
    "........123.....",
    ".......1w23.....",
    ".......1233.....",
    ".....12356......",
    "....1w2356......",
    "....12335.......",
    "..12335.........",
    "..1w23..........",
    "..12336.........",
    "...336..........",
    "..56............",
    "................",
    "................",
]
PIE = [
    "................",
    "................",
    "................",
    "................",
    "....11112222....",
    "...1w1a2a12a3...",
    "..1w122a22a223..",
    "..1122a2aa2233..",
    "..122222222233..",
    "..5555555556666.",
    "...566666667777.",
    "....777777777...",
    "................",
    "................",
    "................",
    "................",
]
PETAL = [
    "................",
    "................",
    "........1.......",
    ".......122......",
    "......1w223.....",
    ".....1w2223.....",
    ".....122233.....",
    "......1233......",
    "....11.2.33.....",
    "...1w22.233.....",
    "...122332333....",
    "....23.efg3.....",
    "......efg.......",
    ".....eg.........",
    "................",
    "................",
]
ASH = [
    "................",
    "................",
    "................",
    "........y.......",
    "......y...y.....",
    ".......y........",
    "................",
    ".......12.......",
    "......1222......",
    ".....1w2223.....",
    "....122y2233....",
    "...1222222333...",
    "...2223333334...",
    "....33444444....",
    "................",
    "................",
]
DUST_POUCH = [
    "................",
    "................",
    "......5.6.......",
    ".......56.......",
    "......5566......",
    ".....566667.....",
    "....56666677....",
    "....56666777....",
    "...5666667777...",
    "...6666677778...",
    "....66777788....",
    ".....777888.....",
    "........1.w.1...",
    "..........1..w..",
    "................",
    "................",
]
MOSS = [
    "................",
    "................",
    "................",
    "................",
    ".......1y.......",
    ".....1122.......",
    "....12w2223.....",
    "...1222y2233....",
    "..122222y2333...",
    "..12y22223333...",
    "...222233y33....",
    "....223333......",
    "................",
    "................",
    "................",
    "................",
]


# ---------------------------------------------------------------------------
# Key items.
MIRROR = [
    "................",
    "................",
    "......1112......",
    ".....1aaab2.....",
    "....1aabbbc3....",
    "....1awbbcc3....",
    "....1abbbcc3....",
    "....1abbccd3....",
    ".....2bccdd3....",
    "......23333.....",
    ".......23.......",
    ".......23.......",
    "......1233......",
    ".......34.......",
    "................",
    "................",
]
TREE_HEART = [
    "................",
    "........e.......",
    ".......efg......",
    "......h.f.h.....",
    "....1122.2222...",
    "...1ww2222.223..",
    "...1w22222222333",
    "...12222y2222333",
    "....122yyy22333.",
    ".....2222y2233..",
    "......22223333..",
    ".......22333....",
    "........333.....",
    ".........4......",
    "................",
    "................",
]
BAG = [
    "................",
    "................",
    "......5..6......",
    ".......56.......",
    "......7aa7......",
    ".....5666667....",
    "....566666677...",
    "....5666666777..",
    "...56666666777..",
    "...56666667777..",
    "...66666677778..",
    "....666777788...",
    ".....7778888....",
    "................",
    "................",
    "................",
]


# ---------------------------------------------------------------------------
# Projectiles: 2 frames, travelling right, no halo.
def projectile(school):
    rp = SCHOOLS[school]
    pal = palette(rp, extra={"w": (SCHOOL_GLOW[school], rp[4])})
    heads = {
        "bloom":  [".233.", "2w123", "21123", ".233."],
        "frost":  ["..2..", ".212.", "2w112", ".212.", "..2.."],
        "ember":  ["..12.", ".1w12", "21w11", ".2112", "..22."],
        "hollow": [".333.", "32w23", "3www3", "32w23", ".333."],
    }[school]
    frames = []
    for f in range(2):
        cv = canvas()
        hx0, hy0 = 9, 8 - len(heads) // 2
        stamp(cv, hx0, hy0, heads)
        # a tapering streak behind the head, its tail flickering
        for x in range(4 + f, 9):
            plot(cv, x, 8, "2" if x >= 6 else "3")
        plot(cv, 7, 7 + f, "2")
        plot(cv, 1 + f, 6 + 4 * f, "3")
        frames.append(render(grid_of(cv), pal))
    return strip(frames)


def build():
    s = {}
    s["hud_hunger"] = (item(HUNGER, ROAST, WOOL), "Hunger bar icon (roast drumstick)", 16)
    s["hud_warmth"] = (item(FLAME, EMBER), "Warmth bar icon (flame)", 16)
    s["hud_sap_bar"] = (sap_bar(), "Sap bar pieces, 8x8: left cap, empty, full, right cap", 8)
    s["status_cold"] = (item(SNOWFLAKE, FROST), "Status: freezing", 16)
    s["status_burning"] = (burning(), "Status: burning", 16)
    s["status_wellfed"] = (wellfed(), "Status: well fed", 16)

    s["skill_cooking"] = (item(PAN, IRON, WOOD, IRON,
                               extra={"x": (hx("F3F4E7"), IRON[4]), "y": (hx("EAE178"), IRON[4])}),
                          "Cooking skill icon (pan with an egg)", 16)
    s["skill_smithing"] = (item(ANVIL, STONE), "Smithing skill icon (anvil)", 16)
    s["skill_alchemy"] = (alchemy_skill(), "Alchemy skill icon (bubbling flask)", 16)
    s["skill_combat"] = (crossed_swords(), "Combat skill icon (crossed swords)", 16)
    s["skill_spiritcraft"] = (spirit_skill(), "Spiritcraft skill icon (glyph ring)", 16)

    for tier, rp in TIERS:
        head = LEATHER if tier == "wood" else rp
        s[f"tool_pickaxe_{tier}"] = (pickaxe(head), f"{tier.title()} pickaxe", 16)
        s[f"tool_axe_{tier}"] = (axe(head), f"{tier.title()} axe", 16)

    for school in SCHOOLS:
        s[f"weapon_staff_{school}"] = (staff(school), f"{school.title()} casting staff", 16)
    s["weapon_bow"] = (bow(), "Wooden bow", 16)
    s["weapon_spear"] = (spear(), "Stone-tipped spear", 16)

    s["food_stew"] = (item(STEW, WOOD, extra={"a": (ROAST[1], WOOD[4]), "w": (hx("F3F4E7"), None)}),
                      "Vegetable stew (Cooking)", 16)
    s["food_skewer"] = (item(SKEWER, ROAST, WOOD, extra={"w": (hx("F3D8C5"), ROAST[4])}),
                        "Roast mushroom skewer (Cooking)", 16)
    s["food_pie"] = (item(PIE, ROAST, WOOD, RED), "Berry pie (Cooking)", 16)
    s["ingr_frost_petal"] = (item(PETAL, FROST, extra={"w": (hx("E8F4EE"), FROST[4])}),
                             "Frost petal (alchemy ingredient)", 16)
    s["ingr_ember_ash"] = (item(ASH, ramp("C1C8B9", "9DA89A", "818B83", "6B7470", "545959"),
                                extra={"y": (EMBER[1], EMBER[4])}),
                           "Ember ash (alchemy ingredient)", 16)
    s["ingr_hollow_dust"] = (item(DUST_POUCH, HOLLOW, LEATHER,
                                  extra={"w": (SCHOOL_GLOW["hollow"], None), "1": (HOLLOW[1], None)}),
                             "Hollow dust pouch (alchemy ingredient)", 16)
    s["ingr_bloom_moss"] = (item(MOSS, BLOOM, extra={"y": (hx("F0EFB9"), BLOOM[4])}),
                            "Glow moss (alchemy ingredient)", 16)

    s["item_clone_mirror"] = (item(MIRROR, GOLD, WOOD, HOLLOW), "Clone Mirror (top of the Hollow school)", 16)
    s["item_tree_heart"] = (item(TREE_HEART, ramp("F0E57F", "DBC161", "B59240", "997648", "7D5C4F"),
                                 extra={"w": (hx("F3F3BF"), hx("7D5C4F")), "y": (hx("D2E077"), hx("7D5C4F"))}),
                            "The Ancient Tree's heart (endgame)", 16)
    s["item_drop_bag"] = (item(BAG, STONE, LEATHER, extra={"a": (WOOL[0], LEATHER[4])}),
                          "Dropped-items bag (knockout rule)", 16)

    for school in SCHOOLS:
        s[f"proj_{school}"] = (projectile(school), f"{school.title()} spell projectile, 2 frames, flies right", 16)
    return s
