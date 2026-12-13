"""Gathers everything the raylib (web/desktop) build loads at runtime.

  OUT_DIR/atlas.h, atlas_rects.inc, assets/atlas.png   (tools/build_atlas.py)
  OUT_DIR/assets/sfx/*.pcm     the clips tools/prep_assets.py trimmed into romfs/sfx (or sfx/)
  OUT_DIR/assets/font.ttf      the UI font: assets/fonts/Jersey10.ttf (SIL OFL,
                               committed, so every build - CI included - has it)
  OUT_DIR/assets/icons/        PWA / home-screen icons upscaled from meta/icon.png

Usage: python tools/web_assets.py OUT_DIR
"""
import os
import shutil
import subprocess
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# The committed font comes first so local builds and the published one
# look the same. (The Sprout Lands UI pack's font can't be committed - its
# license forbids redistributing the pack - so it's only a fallback.)
FONT_CANDIDATES = [
    "assets/fonts/Jersey10.ttf",
    "itch/SproutLands/Sprout Lands - UI Pack - Basic pack/fonts/pixelFont-7-8x14-sproutLands.ttf",
    "itch/SproutLands/Sprout Lands - UI Pack - Premium pack/fonts/Font files TTF/pixelFont-7-8x14-sproutLands.ttf",
]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = os.path.abspath(sys.argv[1])
    assets = os.path.join(out, "assets")
    subprocess.check_call([sys.executable, os.path.join(ROOT, "tools", "build_atlas.py"), out])

    # romfs/sfx is prep_assets.py's output (gitignored); sfx/ is the committed
    # copy of the same clips, so fresh checkouts and CI still get sound.
    sfx_src = os.path.join(ROOT, "romfs", "sfx")
    if not os.path.isdir(sfx_src):
        sfx_src = os.path.join(ROOT, "sfx")
    sfx_dst = os.path.join(assets, "sfx")
    os.makedirs(sfx_dst, exist_ok=True)
    if os.path.isdir(sfx_src):
        n = 0
        for name in os.listdir(sfx_src):
            if name.endswith(".pcm"):
                shutil.copy2(os.path.join(sfx_src, name), sfx_dst)
                n += 1
        print(f"sfx: {n} clips")
    else:
        print("sfx: romfs/sfx missing - run tools/prep_assets.py first; the game will be silent")

    font_dst = os.path.join(assets, "font.ttf")
    for rel in FONT_CANDIDATES:
        src = os.path.join(ROOT, rel)
        if os.path.isfile(src):
            shutil.copy2(src, font_dst)
            print(f"font: {rel}")
            break
    else:
        print("font: none found - using raylib's default font")

    icons = os.path.join(assets, "icons")
    os.makedirs(icons, exist_ok=True)
    icon = Image.open(os.path.join(ROOT, "meta", "icon.png")).convert("RGBA")
    for size in (180, 192, 512):
        # Opaque background: iOS paints transparent home-screen icons black.
        bg = Image.new("RGBA", (size, size), (0x30, 0x40, 0x20, 0xFF))
        scaled = icon.resize((size, size), Image.NEAREST)
        bg.alpha_composite(scaled)
        bg.convert("RGB").save(os.path.join(icons, f"icon-{size}.png"))
    # Maskable (Android adaptive) icon: the launcher crops to a circle or
    # squircle, so the art sits inside the middle 70% safe zone.
    bg = Image.new("RGBA", (512, 512), (0x30, 0x40, 0x20, 0xFF))
    inner = 358
    bg.alpha_composite(icon.resize((inner, inner), Image.NEAREST), ((512 - inner) // 2, (512 - inner) // 2))
    bg.convert("RGB").save(os.path.join(icons, "icon-512-maskable.png"))
    print("icons: 180/192/512 + maskable")


if __name__ == "__main__":
    main()
