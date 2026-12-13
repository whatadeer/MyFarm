"""Spirits batch for gen_rpg_art.py: the wild night ghost, its calming
transition, three spirit villagers (calmed ghosts living in player-built
homes) and a small helper wisp.

16x16 world sprites in strips, right-facing, drawn like the critters in
prep_assets.py: fill-only letter grids outlined automatically. The wild
ghost borrows the Dungeon Pack bat's lavender ramp and #5C4E92 outline, so
it reads as a hostile creature next to the pack's enemies; villagers switch
to the warm cream ramp and the #504086 outline of the friendly critters.
All pixels are fully opaque (the packs use no alpha blending): "see-through"
is suggested with pale tones only.
"""

from gen_rpg_art import GREEN, RED, COPPER, hx, ramp, render, strip

# Bat ramp (Dungeon Pack enemies), paled one step for the ghost.
GHOST = ramp("EBE4F0", "D3CBE8", "BCAFDE", "9D9AD5", "5C4E92")
# Villagers: cream/peach, like the alpaca and pig.
KIND = ramp("F3F4E7", "F3F2C0", "F3D8C5", "E8CFA6", "504086")
EYE = hx("504086")
BLUSH = hx("E8B5AC")
GLOW = hx("EAE178")


def pal_for(body, extra=None):
    p = {}
    for ch, col in zip("1234", body[:4]):
        p[ch] = (col, body[4])
    p["k"] = (body[4], body[4])          # eyes / mouth in the outline tone
    p["b"] = (BLUSH, body[4])
    p["y"] = (GLOW, COPPER[4])
    for ch, col in zip("efgh", GREEN[:4]):
        p[ch] = (col, GREEN[4])
    for ch, col in zip("rstu", RED[:4]):
        p[ch] = (col, RED[4])
    for ch, col in zip("lmno", COPPER[:4]):
        p[ch] = (col, COPPER[4])
    if extra:
        p.update(extra)
    return p

# Bodies are rows 0..12; the wavy tail is rows 13..15, swapped for motion.
GHOST_BODY = [
    "................",
    "................",
    "......1111......",
    "....11111112....",
    "...1111111112...",
    "...111k111k12...",
    "...111k111k122..",
    "...1111kkk1122..",
    "..11111k1k11223.",
    ".2211111111122..",
    "..221111111223..",
    "..2211111112233.",
    "...22211122233..",
]
TAIL_A = [
    "..3222.22233....",
    ".33....333......",
    "................",
]
TAIL_B = [
    "...32222.2233...",
    "..33.....33.....",
    "................",
]

# Calming: eyes close into soft arcs, the mouth smiles, a blush appears.
GHOST_SOFT = [r for r in GHOST_BODY]
GHOST_SOFT[5] = "...111k111k12..."
GHOST_SOFT[6] = "...11k1k1k1k122."
GHOST_SOFT[7] = "...1b11111b1122."
GHOST_SOFT[8] = "..111111kk11223."

KIND_BODY = [
    "................",
    "................",
    "................",
    ".....111111.....",
    "....11111112....",
    "...1111111112...",
    "...1111k11k12...",
    "...1b11111b122..",
    "...11111kk1122..",
    "..2111111111223.",
    "...11111111223..",
    "...21111111223..",
    "....222222233...",
]
KIND_TAIL_A = [
    "....32223.3.....",
    "...33..33.......",
    "................",
]
KIND_TAIL_B = [
    "...3222.223.....",
    "..33....3.......",
    "................",
]


def _over(base, overlay):
    """Overlay rows (same width) onto a copy of base; '.' keeps base."""
    out = [list(r) for r in base]
    for y, row in enumerate(overlay):
        for x, ch in enumerate(row):
            if ch != ".":
                out[y][x] = ch
    return ["".join(r) for r in out]


def _shift(grid, dy):
    blank = "." * 16
    if dy < 0:
        return grid[-dy:] + [blank] * -dy
    return [blank] * dy + grid[:16 - dy]


def float_frames(body, tail_a, tail_b, pal):
    """idle0, idle1 (body floats 1px up), move0, move1 (tail waves)."""
    a = body + tail_a
    b = body + tail_b
    frames = [a, _shift(a, -1), b, _shift(b, -1)]
    return [render(f, pal) for f in frames]

# Accessories (overlays on the villager body grid).
LEAF_HAT = [
    "........fg......",
    ".......effh.....",
    "......eeffgh....",
    "...........h....",
]
SCARF = [
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "...rrssssst.....",
    "..........tu....",
    "..........su....",
    "..........s.u...",
]
def _pad(rows):
    return [(r + "." * 16)[:16] if r else "." * 16 for r in rows]


def villager(acc, pal):
    body = _over(KIND_BODY, _pad(acc))
    return float_frames(body, KIND_TAIL_A, KIND_TAIL_B, pal)


def lantern_villager(pal):
    # The lantern hangs at the right edge, so draw the body one column left.
    body = [r[1:] + "." for r in KIND_BODY]
    lant = _pad([
        "", "", "", "", "", "", "",
        "............nn..",
        "...........n..n.",
        "...........olmo.",
        "...........lyyl.",
        "...........lyym.",
        "...........mmmo.",
    ])
    body = _over(body, lant)
    ta = [r[1:] + "." for r in KIND_TAIL_A]
    tb = [r[1:] + "." for r in KIND_TAIL_B]
    return float_frames(body, ta, tb, pal)

WISP = [
    [
        "................",
        "................",
        "................",
        "................",
        ".......1........",
        "......12........",
        "......122.......",
        ".....1ww2.......",
        "....1www22...w..",
        "....1www22......",
        ".....1223.......",
        "......33........",
        "...w............",
        "................",
        "................",
        "................",
    ],
    [
        "................",
        "................",
        "................",
        "........1.......",
        ".......12.......",
        "......122.......",
        ".....1ww2.......",
        "....1www22......",
        "....1www22......",
        ".....1223....w..",
        "......33........",
        "................",
        "....w...........",
        "................",
        "................",
        "................",
    ],
    [
        "................",
        "................",
        "................",
        "................",
        "......1.........",
        "......21........",
        "......122.......",
        ".....1ww2.......",
        "....1www22......",
        "....1www22..w...",
        ".....1223.......",
        "......33........",
        "................",
        "..w.............",
        "................",
        "................",
    ],
    [
        "................",
        "................",
        "................",
        "................",
        "................",
        ".......1........",
        "......122.......",
        ".....1ww2.......",
        "....1www22......",
        "....1www22......",
        ".....1223..w....",
        "......33........",
        "................",
        "................",
        "...w............",
        "................",
    ],
]


def build():
    s = {}
    gp = pal_for(GHOST)
    s["ghost_wild"] = (strip(float_frames(GHOST_BODY, TAIL_A, TAIL_B, gp)),
                       "Wild night ghost (hostile): idle bob 2 + float 2 frames", 16)
    # Calm transition: 1) eyes close and blush in the ghost palette,
    # 2) halfway to the villager's warm cream.
    half = ramp("F3F4E7", "EBE4D6", "E3CFD2", "C9B6CC", "504086")
    calm = [render(GHOST_SOFT + TAIL_A, gp),
            render(_shift(GHOST_SOFT + TAIL_B, -1), pal_for(half))]
    s["ghost_calm"] = (strip(calm), "Ghost calming into a spirit: 2-frame transition", 16)

    kp = pal_for(KIND)
    s["spirit_villager_a"] = (strip(villager(LEAF_HAT, kp)),
                              "Spirit villager with a leaf sprout: idle 2 + float 2", 16)
    s["spirit_villager_b"] = (strip(villager(SCARF, kp)),
                              "Spirit villager in a red scarf: idle 2 + float 2", 16)
    s["spirit_villager_c"] = (strip(lantern_villager(kp)),
                              "Spirit villager carrying a lantern: idle 2 + float 2", 16)

    wp = pal_for(ramp("EBD6E0", "BCB7E1", "9D9AD5", "7973B5", "5C4E92"),
                 {"w": (hx("F3F3BF"), hx("5C4E92"))})
    s["spirit_wisp"] = (strip([render(g, wp) for g in WISP]),
                        "Helper wisp: 4-frame flicker", 16)
    return s
