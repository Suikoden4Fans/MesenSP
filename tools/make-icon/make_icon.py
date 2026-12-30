#!/usr/bin/env python3
"""Draws the application's icon in all its sizes (needs Pillow).

  make_icon.py

The picture is the eye of Mesen's icon (by FrankenGraphics) with the colors that the owner of this project has chosen: purple in the
upper left half, orange in the lower right half. Writes UI/Assets/Icon.ico (Windows: the .exe and the windows), UI/Assets/MesenIcon.png
and MesenIcon.icns (Linux, macOS), and docs/images/icon.png (the page on GitHub).
"""
import io
import pathlib
import struct

from PIL import Image

root = pathlib.Path(__file__).resolve().parents[2]

# D: dark color, l: light color, the others are white
PICTURE = """
DDDDDDDDDDDDDDDD
D..............D
D..............D
D....llllll....D
D..llDDDDDDll..D
D.lDDl....lDDl.D
D.DDl..DD..lDD.D
DlDl..D.DD..lDlD
DlDl..DDDD..lDlD
D.lDl..DD..lDl.D
D..lDD....DDl..D
D...llDDDDll...D
D.....llll.....D
D..............D
D..............D
DDDDDDDDDDDDDDDD
""".split()

WHITE = (252, 252, 252, 255)
COLORS = {
    "D": ((87, 36, 157, 255), (146, 52, 4, 255)),
    "l": ((142, 88, 216, 255), (204, 158, 34, 255)),
}


def draw(size, steps=64):
    """steps: number of steps of the line between the two halves"""
    if size % 16:
        # 20, 24, 40 pixels: the pixels of the picture have no whole number of pixels
        return draw(size * 16, size).resize((size, size), Image.Resampling.BOX)

    steps = min(steps, size)
    image = Image.new("RGBA", (size, size), WHITE)
    pixels = image.load()
    for y in range(size):
        for x in range(size):
            colors = COLORS.get(PICTURE[y * 16 // size][x * 16 // size])
            if colors:
                pixels[x, y] = colors[x * steps // size + y * steps // size >= steps - 1]
    return image


def to_bitmap(image):
    """Format of the pictures in an .ico file: 32 bits per pixel, the last line first, then a mask of 1 bit per pixel"""
    size = image.width
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    lines = image.transpose(Image.Transpose.FLIP_TOP_BOTTOM).tobytes("raw", "BGRA")
    return header + lines + bytes((size + 31) // 32 * 4 * size)


def to_png(image):
    out = io.BytesIO()
    image.save(out, "PNG", optimize=True)
    return out.getvalue()


def make_ico(sizes):
    # The biggest picture is compressed, like Windows expects it
    data = [to_png(draw(size)) if size == 256 else to_bitmap(draw(size)) for size in sizes]
    out = struct.pack("<HHH", 0, 1, len(sizes))
    offset = 6 + 16 * len(sizes)
    for size, picture in zip(sizes, data):
        out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(picture), offset)
        offset += len(picture)
    return out + b"".join(data)


if __name__ == "__main__":
    (root / "UI/Assets/Icon.ico").write_bytes(make_ico([16, 20, 24, 32, 40, 48, 64, 128, 256]))
    (root / "UI/Assets/MesenIcon.png").write_bytes(to_png(draw(256)))
    draw(1024).save(root / "UI/Assets/MesenIcon.icns")
    (root / "docs/images").mkdir(exist_ok=True)
    (root / "docs/images/icon.png").write_bytes(to_png(draw(256)))
