"""Makes the PC program's icon (app_native/pc/MH4U.ico) from heavenfall/icon/logo.png, the Heavenfall program's logo, on the
same rounded dark plate as the Android launcher's legacy icon (make_icons.py).

    python heavenfall/tools/make_pc_icon.py

Needs Pillow. The icon holds 16, 24, 32, 48, 64, 128 and 256 pixel pictures (the biggest one PNG-compressed).
"""
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
LOGO = HERE.parent / "icon" / "logo.png"
OUT = HERE.parent.parent / "app_native" / "pc" / "MH4U.ico"
BACKGROUND = (13, 11, 14)  # the program's own dark background
SIZES = (16, 24, 32, 48, 64, 128, 256)
FIT = 0.90  # the logo's longest side, as a share of the plate


def plate(logo: Image.Image, side: int) -> Image.Image:
    base = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    ImageDraw.Draw(base).rounded_rectangle((0, 0, side - 1, side - 1), radius=side // 5, fill=BACKGROUND + (255,))
    scale = side * FIT / max(logo.size)
    fitted = logo.resize((max(1, round(logo.width * scale)), max(1, round(logo.height * scale))), Image.LANCZOS)
    base.alpha_composite(fitted, ((side - fitted.width) // 2, (side - fitted.height) // 2))
    return base


def main() -> None:
    logo = Image.open(LOGO).convert("RGBA")
    pictures = [plate(logo, side) for side in SIZES]
    pictures[-1].save(OUT, format="ICO", sizes=[(s, s) for s in SIZES], append_images=pictures[:-1])


if __name__ == "__main__":
    main()
