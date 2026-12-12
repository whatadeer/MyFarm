"""Slices the survival-RPG art in art/rpg/ into gfx/rpg_*.png frames and
lists them at the end of gfx/atlas.t3s, so the atlas (tools/build_atlas.py)
gives every frame an atlas_rpg_*_idx.

Strips become one file per frame (rpg_<name>_<i>.png); single sprites keep
their name (rpg_<name>.png). A few tier variants that have no art of their
own yet are recoloured from the iron/gem originals (copper, gold and
crystal armour, the four school blades, metal bars).

Run it after tools/prep_assets.py (which rewrites atlas.t3s), or on its
own: it is idempotent and needs only Pillow.

    python tools/rpg_sprites.py
"""
import colorsys
import os

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "art", "rpg")
GFX = os.path.join(ROOT, "gfx")
MANIFEST = os.path.join(GFX, "atlas.t3s")

SKIP = {"contact_sheet.png"}


def frames(img):
    w, h = img.size
    # hud_sap_bar is four 8x8 pieces; station_alchemy is one 32x16 table.
    if h == 8:
        return [img.crop((x, 0, x + 8, 8)) for x in range(0, w, 8)]
    if w == h:
        return [img]
    return [img.crop((x, 0, x + h, h)) for x in range(0, w, h)]


def hue_shift(img, hue, sat_mul=1.0, val_mul=1.0, only_grey=False):
    """Recolours metal: every low-saturation pixel (iron/steel) takes `hue`."""
    out = img.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            if a == 0:
                continue
            h, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
            if only_grey and s > 0.25:
                continue
            s2 = min(1.0, max(s, 0.45) * sat_mul)
            v2 = min(1.0, v * val_mul)
            r2, g2, b2 = colorsys.hsv_to_rgb(hue, s2, v2)
            px[x, y] = (int(r2 * 255), int(g2 * 255), int(b2 * 255), a)
    return out


def ingot(base_rgb, shine_rgb, edge_rgb):
    img = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    px = img.load()
    # A trapezoid bar on a cream halo, like the pack icons.
    for y in range(7, 12):
        inset = (11 - y) // 2
        for x in range(3 + inset, 13 - inset):
            px[x, y] = base_rgb + (255,)
    for x in range(5, 11):
        px[x, 7] = shine_rgb + (255,)
    for x in range(3, 13):
        px[x, 11] = edge_rgb + (255,)
    halo = (0xF4, 0xE8, 0xC8, 255)
    src = img.copy().load()
    for y in range(16):
        for x in range(16):
            if src[x, y][3] == 0 and any(
                0 <= x + dx < 16 and 0 <= y + dy < 16 and src[x + dx, y + dy][3]
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))
            ):
                px[x, y] = halo
    return img


def main():
    os.makedirs(GFX, exist_ok=True)
    names = []

    def emit(name, img):
        img.save(os.path.join(GFX, f"{name}.png"))
        names.append(name)

    for fname in sorted(os.listdir(ART)):
        if not fname.endswith(".png") or fname in SKIP:
            continue
        base = "rpg_" + fname[:-4]
        img = Image.open(os.path.join(ART, fname)).convert("RGBA")
        if fname == "station_alchemy.png":
            emit(base, img)  # one 32x16 table
            continue
        fs = frames(img)
        if len(fs) == 1:
            emit(base, fs[0])
        else:
            for i, f in enumerate(fs):
                emit(f"{base}_{i}", f)

    # Tier recolours with no art of their own yet.
    armour = {n: Image.open(os.path.join(ART, f"armor_{n}.png")).convert("RGBA")
              for n in ("helmet", "chest", "boots")}
    for tier, (hue, sat, val) in {"copper": (0.07, 1.2, 1.0), "gold": (0.13, 1.3, 1.15),
                                  "crystal": (0.52, 0.9, 1.2)}.items():
        for n, img in armour.items():
            emit(f"rpg_armor_{n}_{tier}", hue_shift(img, hue, sat, val, only_grey=True))
    gem = Image.open(os.path.join(ART, "weapon_sword_gem.png")).convert("RGBA")
    for school, hue in {"bloom": 0.36, "frost": 0.55, "ember": 0.0, "hollow": 0.78}.items():
        emit(f"rpg_blade_{school}", hue_shift(gem, hue, 1.0, 1.0, only_grey=False))
    emit("rpg_bar_copper", ingot((0xC8, 0x70, 0x38), (0xF0, 0xB0, 0x78), (0x80, 0x40, 0x20)))
    emit("rpg_bar_gold", ingot((0xE8, 0xC0, 0x30), (0xFF, 0xF0, 0x90), (0x98, 0x70, 0x10)))
    emit("rpg_ore_gold", hue_shift(Image.open(os.path.join(ART, "ingr_ember_ash.png")).convert("RGBA"),
                                   0.13, 1.2, 1.1))

    # Append to the manifest (replacing any earlier rpg_ block).
    with open(MANIFEST, encoding="utf-8") as f:
        lines = [ln.rstrip("\n") for ln in f if not ln.startswith("rpg_")]
    while lines and not lines[-1]:
        lines.pop()
    lines += [f"{n}.png" for n in names]
    with open(MANIFEST, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print(f"rpg sprites: {len(names)} frames")


if __name__ == "__main__":
    main()
