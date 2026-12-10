"""Biome bosses for gen_rpg_art.py: one ORIGINAL 32x32 boss per biome.

  meadow  - Thornback Boar: a mossy boar with a bramble back and tusks.
  snow    - Rimehorn Elk: a pale elk carrying antlers of ice crystal.
  ember   - Cinder Toad: a squat toad with glowing ember craters.
  hollow  - Lantern Wraith: a hooded fall spirit with a ghost-lantern.

Right-facing, like the pack's cow. Each boss has idle (2), move (2),
attack (3: windup, strike, recover) and hurt (1) strips of 32x32 frames.
Bodies stand on the pack animals' soft ground shadow (#504086 at low
alpha, read off the cow sheet); outlines are each ramp's own dark tone,
with the #504086 line under the feet, as on the cow.
"""

from PIL import Image

from gen_rpg_art import (COPPER, EMBER, FROST, GREEN, HOLLOW, LEATHER, RED,
                         SHADOW, hx, palette, ramp, render, strip)

FUR_SNOW = ramp("DCE0D2", "C1C8B9", "9DA89A", "818B83", "6B7470")
BOAR = ramp("C49A6C", "AA7959", "90625D", "754C60", "6B4B5B")
TOAD = ramp("EEBA77", "D79E61", "BA7C54", "A16159", "865161")
WRAITH = ramp("BCB7E1", "9D9AD5", "8A83C9", "7973B5", "5C4E92")
CLOAK = ramp("90689F", "7B568C", "694A87", "5C4E92", "504086")

SOFT_SHADOW = (0x50, 0x40, 0x86, 30)   # pack animals' ground shadow

# Letter grids, 32x32. Common letters (see gen_rpg_art.palette):
#   1-4 body ramp, 5-8 second ramp, a-d third ramp, e-h greens,
#   w cream, y yellow, k #504086 (eyes), plus per-boss extras.

BOAR_GRID = [
    "................................",
    "................................",
    "................................",
    "................................",
    ".........4....4..4..............",
    "........4f..4fg.4f..............",
    ".......efg4fgghfggf.............",
    ".......efgffgghfggf.............",
    "......effggpgggghggf............",
    ".....effgpypghgggghgf...........",
    "....efgggpggggfgggggf..11.......",
    "...efggggggggggggghgf.1222......",
    "...1fgghggggghggggghf12222......",
    "..112ggggghgggggggg11222222.....",
    "..1222hggggggggggh112222k22.....",
    "..12222fhhgghhhhhf122222222pp...",
    ".12222222222222222222222w2pkqp..",
    ".12222222222222222222222wwpqqp..",
    ".122222222222222222222222wwqq...",
    ".12222222222222222222222233w....",
    ".2222222222222222222222223333...",
    "..222333333333333333333333334...",
    "..23333333333333333333333344....",
    "..2333.233.......233.2334.......",
    "..233..233.......233..233.......",
    "..233..233.......233..233.......",
    "..344..344.......344..344.......",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
]
BOAR_EXTRA = {"p": (hx("E8B5AC"), hx("A35B70")), "q": (hx("D99A9A"), hx("A35B70"))}

ELK_GRID = [
    "................................",
    "....................a...a.......",
    "...................ab..ab.a.....",
    "................a..abc.abcab....",
    "...............ab..abcabbc......",
    "...............abc.abcbc........",
    ".................abcbcc.........",
    "..................bcc...........",
    "................21.1222.........",
    ".................11222223.......",
    "................1122k222223.....",
    "................122222222223....",
    "................12222223333kk...",
    "...............1222223..........",
    "..............1w22223...........",
    "..111111111111ww2223............",
    ".12222222222222ww2223...........",
    ".1222222222222222222223.........",
    ".12222222222222222222233........",
    ".12222222222222222222233........",
    ".1222222222222222222223.........",
    "..2223333333333333333334........",
    "..2333.333........3333.334......",
    "..233..233.........233..33......",
    "..233..233.........233..33......",
    "..233..233.........233..33......",
    "..244..244.........244..44......",
    "..kk...kk..........kk...kk......",
    "................................",
    "................................",
    "................................",
    "................................",
]

TOAD_GRID = [
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "..................11....11......",
    ".................1ww1..1ww1.....",
    ".................1wk1..1wk1.....",
    "..........1111111122111122......",
    "........11222yw222222222222.....",
    "......1122222yy2222222222222....",
    ".....1222yw222222yw222222222....",
    "....12222yy222222yy22222222223..",
    "....1222222222yw222222222kkkkk3.",
    "...1222yw22222yy222222333333333.",
    "...1222yy2222222222222wwwwwwww3.",
    "...122222222222222222wwwwwwwww3.",
    "..12222222222222222222wwwwwww33.",
    "..1222222222222222222222wwww333.",
    "..12333222222222222222233333334.",
    ".1233333333333333332223333333...",
    "12333.....33333.....233...2334..",
    "2333......2333.......233..2333..",
    "344.......3344.......3344.3344..",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
]

WRAITH_GRID = [
    "................................",
    "................................",
    "..........5.....................",
    ".........556....................",
    "........56667...................",
    ".......5666677..................",
    "......566666677.................",
    "......5666kkkk77................",
    ".....5666kkkkkk7................",
    ".....566kwkkwkk7................",
    ".....566kkkkkkk7................",
    ".....5666kkkkk67................",
    "....56666666666677..............",
    "....566666666666667777....bc....",
    "....5666666666666666667777.c....",
    "....56666666666666666666.abbc...",
    "....5666666666666666667..awyc...",
    "....5666666666666666677..ayyc...",
    "....566666666666666667...abwc...",
    "....56666666666666667.....bc....",
    "....5666666666666667............",
    "....5666666666666667............",
    "....566676667666767.............",
    "....56.76..67..676..............",
    ".....6.7...6...7................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
    "................................",
]
# Second tatter pose for the drift animation.
WRAITH_TATTER2 = [
    "....566766676667667.............",
    "....5.676..76.667...............",
    "......7...7..6..................",
]


def _lit(grid, pairs=(("2", "1"), ("6", "5"))):
    """Top light: a mid-tone cell with open sky above it becomes the light
    tone, the way pack animals catch light along their backs."""
    out = [list(r) for r in grid]
    for y in range(1, len(grid)):
        for x, ch in enumerate(grid[y]):
            for mid, light in pairs:
                if ch == mid and grid[y - 1][x] == ".":
                    out[y][x] = light
    return ["".join(r) for r in out]


def _pal(p, q, r, extra=None):
    return palette(p, q, r, extra=extra)


def _shadow(img, floating=False):
    """Composite onto the pack animals' soft ground shadow."""
    bb = img.getbbox()
    out = Image.new("RGBA", img.size)
    if bb:
        x0, _, x1, y1 = bb
        if floating:
            x0, x1, y1 = x0 + 4, x1 - 6, 28
        cy = min(y1, 30)
        w = x1 - x0
        px = out.load()
        for y in range(cy - 2, cy + 1):
            inset = (cy - y == 2 and 2) or (cy - y == 0 and 1) or 0
            for x in range(x0 + inset, x0 + w - inset):
                if 0 <= x < 32 and 0 <= y < 32:
                    px[x, y] = SOFT_SHADOW
    out.alpha_composite(img)
    return out


def _shift(img, dx, dy):
    out = Image.new("RGBA", img.size)
    out.alpha_composite(img, (max(dx, 0), max(dy, 0)),
                        (max(-dx, 0), max(-dy, 0)))
    return out


def _split(img, leg_row):
    body = img.crop((0, 0, 32, leg_row))
    legs = img.crop((0, leg_row, 32, 32))
    return body, legs


def _compose(body, legs, leg_row, bdx=0, bdy=0, legs_img=None):
    out = Image.new("RGBA", (32, 32))
    out.alpha_composite(legs_img if legs_img is not None else legs, (0, leg_row))
    out.alpha_composite(body, (max(bdx, 0), max(bdy, 0)), (max(-bdx, 0), max(-bdy, 0)))
    return out


def _leg_swap(legs, split_x, step):
    """Back legs and front legs move opposite ways (walk)."""
    h = legs.height
    back = legs.crop((0, 0, split_x, h))
    front = legs.crop((split_x, 0, 32, h))
    out = Image.new("RGBA", (32, h))
    out.alpha_composite(back, (max(step, 0), 0), (max(-step, 0), 0))
    out.alpha_composite(front, (split_x + max(-step, 0), 0), (max(step, 0), 0))
    return out


def _flash(img, k=0.45):
    """Hurt frame: whiten the fill; outlines stay dark so the shape holds."""
    out = img.copy()
    px = out.load()
    for y in range(32):
        for x in range(32):
            r, g, b, a = px[x, y]
            if a == 255 and r + g + b > 330:
                px[x, y] = (int(r + (255 - r) * k), int(g + (255 - g) * k),
                            int(b + (255 - b) * k), a)
    return out


def _overlay(img, grid, pal, x, y):
    fx = render(grid, pal)
    out = img.copy()
    out.alpha_composite(fx, (x, y))
    return out


# Attack effects (small grids stamped on the strike frame).
CHARGE_DUST = ["..tt..", ".tsst.", "tsssst", ".tttt."]   # kicked-up soil
ICE_SPIKES = ["..1...", "..1..1", ".12.12", ".12.12", "123123"]  # rising from the ground
FIRE_SPIT = ["..11....", ".1yy11..", "1ywwyy1.", ".1yy11..", "..11...."]
LANTERN_FLARE = ["..w..", ".wyw.", "wy.yw", ".wyw.", "..w.."]


def quadruped(name, grid, pal, leg_row, split_x, fx, fx_pal, fx_xy):
    base = render(_lit(grid), pal, shadow_below=True)
    body, legs = _split(base, leg_row)
    idle = [base, _compose(body, legs, leg_row, 0, 1)]
    move = [_compose(body, legs, leg_row, legs_img=_leg_swap(legs, split_x, 1)),
            _compose(body, legs, leg_row, 0, 1, legs_img=_leg_swap(legs, split_x, -1))]
    windup = _compose(body, legs, leg_row, -1, 1)
    strike = _overlay(_shift(base, 1, 0), fx, fx_pal, *fx_xy)
    recover = _shift(base, 1, 0)
    hurt = _flash(_shift(base, -1, 0))
    return _anims(name, idle, move, [windup, strike, recover], [hurt])


def _anims(name, idle, move, attack, hurt, floating=False):
    sh = lambda frames: strip([_shadow(f, floating) for f in frames])
    return {
        f"boss_{name}_idle": sh(idle),
        f"boss_{name}_move": sh(move),
        f"boss_{name}_attack": sh(attack),
        f"boss_{name}_hurt": sh(hurt),
    }


def toad():
    pal = _pal(TOAD, EMBER, EMBER, extra={"w": (hx("F3E5C2"), TOAD[4]),
                                          "y": (EMBER[0], TOAD[4])})
    base = render(_lit(TOAD_GRID), pal, shadow_below=True)
    leg_row = 23
    body, legs = _split(base, leg_row)
    idle = [base, _compose(body, legs, leg_row, 0, 1)]
    # Hop: crouch, then airborne (whole toad up 3).
    move = [_compose(body, legs, leg_row, 0, 1), _shift(base, 1, -3)]
    fire_pal = _pal(EMBER, EMBER, EMBER, extra={"w": (hx("F3F2C0"), EMBER[4])})
    windup = _compose(body, legs, leg_row, -1, 1)
    strike = _overlay(_shift(base, 1, 0), FIRE_SPIT, fire_pal, 24, 8)
    recover = _shift(base, 1, 0)
    hurt = _flash(_shift(base, -1, 0))
    return _anims("ember", idle, move, [windup, strike, recover], [hurt])


def wraith():
    pal = _pal(WRAITH, CLOAK, COPPER, extra={
        "w": (hx("EBD6E0"), COPPER[4]), "y": (hx("BCB7E1"), COPPER[4]),
        "k": (SHADOW, None)})
    base = render(_lit(WRAITH_GRID), pal)
    alt_grid = WRAITH_GRID[:22] + WRAITH_TATTER2 + WRAITH_GRID[25:]
    alt = render(_lit(alt_grid), pal)
    idle = [base, _shift(base, 0, 1)]
    move = [_shift(alt, 1, 0), _shift(base, 1, 1)]
    flare_pal = _pal(HOLLOW, HOLLOW, HOLLOW, extra={
        "w": (hx("EBD6E0"), HOLLOW[4]), "y": (hx("F3F2C0"), HOLLOW[4])})
    windup = _shift(base, -1, -1)
    strike = _overlay(_shift(base, 1, 0), LANTERN_FLARE, flare_pal, 25, 14)
    recover = _shift(alt, 1, 0)
    hurt = _flash(_shift(base, -1, 0))
    return _anims("hollow", idle, move, [windup, strike, recover], [hurt], floating=True)


DESCRIPTIONS = {
    "meadow": "Thornback Boar (Meadow/Bloom boss)",
    "snow": "Rimehorn Elk (Snowlands/Frost boss)",
    "ember": "Cinder Toad (Campfire/Ember boss)",
    "hollow": "Lantern Wraith (Fall/Hollow boss)",
}
ANIM_DESC = {"idle": "idle, 2 frames", "move": "move, 2 frames",
             "attack": "attack, 3 frames (windup, strike, recover)",
             "hurt": "hurt flash, 1 frame"}


def build():
    sheets = {}
    sheets.update(quadruped(
        "meadow", BOAR_GRID, _pal(BOAR, GREEN, GREEN, BOAR_EXTRA),
        leg_row=23, split_x=14, fx=CHARGE_DUST,
        fx_pal=_pal(GREEN, GREEN, GREEN), fx_xy=(0, 22)))
    sheets.update(quadruped(
        "snow", ELK_GRID, _pal(FUR_SNOW, FUR_SNOW, FROST,
                               {"w": (hx("F3F4E7"), FUR_SNOW[4])}),
        leg_row=22, split_x=15, fx=ICE_SPIKES,
        fx_pal=_pal(FROST, FROST, FROST), fx_xy=(25, 21)))
    sheets.update(toad())
    sheets.update(wraith())
    out = {}
    for name, img in sheets.items():
        _, biome, anim = name.split("_")
        out[name] = (img, f"{DESCRIPTIONS[biome]}: {ANIM_DESC[anim]}", 32)
    return out
