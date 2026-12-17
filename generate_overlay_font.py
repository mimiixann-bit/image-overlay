from PIL import Image, ImageFont, ImageDraw
from pathlib import Path

ROOT = Path(r"D:\image-overlay")
RES = ROOT / "resources"
FONT = RES / "fonts" / "DejaVuSans.ttf"

SIZE = 16
ATLAS = 1024
PAD = 2

font = ImageFont.truetype(str(FONT), SIZE)
ascent, descent = font.getmetrics()
line_height = ascent + descent

# ASCII, Latin extended, Cyrillic, punctuation and symbols.
codes = set(range(32, 127))
codes.update(range(160, 592))
codes.update(range(1024, 1328))
codes.update(range(8192, 8304))
codes.update(range(8352, 8400))
codes.add(8470)  # Numero sign

glyphs = []

for code in sorted(codes):
    char = chr(code)

    if not font.getmask(char).getbbox():
        continue

    bbox = font.getbbox(char, anchor="ls")
    left, top, right, bottom = bbox

    width = right - left
    height = bottom - top
    advance = round(font.getlength(char) * 64) // 64

    glyphs.append({
        "id": code,
        "width": width,
        "height": height,
        "left": left,
        "top": top,
        "advance": advance,
    })

# Shelf packing.
x = PAD
y = PAD
row_height = 0

for glyph in glyphs:
    w = glyph["width"]
    h = glyph["height"]

    if w == 0 or h == 0:
        glyph["x"] = 0
        glyph["y"] = 0
        continue

    if x + w + PAD > ATLAS:
        x = PAD
        y += row_height + PAD
        row_height = 0

    if y + h + PAD > ATLAS:
        raise RuntimeError("Atlas terlalu kecil. Naikkan ATLAS menjadi 2048.")

    glyph["x"] = x
    glyph["y"] = y

    x += w + PAD
    row_height = max(row_height, h)

image = Image.new("RGBA", (ATLAS, ATLAS), (255, 255, 255, 0))
draw = ImageDraw.Draw(image)

for glyph in glyphs:
    if glyph["width"] == 0 or glyph["height"] == 0:
        continue

    draw.text(
        (
            glyph["x"] - glyph["left"],
            glyph["y"] - glyph["top"]
        ),
        chr(glyph["id"]),
        font=font,
        fill=(255, 255, 255, 255),
        anchor="ls"
    )

png_path = RES / "overlay-font.png"
fnt_path = RES / "overlay-font.fnt"

image.save(png_path, optimize=True)

lines = [
    'info face="DejaVuSans" size=16 bold=0 italic=0 charset="" unicode=1 stretchH=100 smooth=1 aa=1 padding=0,0,0,0 spacing=1,1',
    f'common lineHeight={line_height} base={ascent} scaleW={ATLAS} scaleH={ATLAS} pages=1 packed=0',
    'page id=0 file="overlay-font.png"',
    f'chars count={len(glyphs)}'
]

for g in glyphs:
    lines.append(
        f'char id={g["id"]} '
        f'x={g["x"]} y={g["y"]} '
        f'width={g["width"]} height={g["height"]} '
        f'xoffset={g["left"]} '
        f'yoffset={g["top"] + ascent} '
        f'xadvance={g["advance"]} '
        f'page=0 chnl=15'
    )

fnt_path.write_text("\n".join(lines) + "\n", encoding="utf-8")

required = ["Español", "Português", "Русский"]
available = {g["id"] for g in glyphs}

print("FONT GENERATED")
print("PNG:", png_path)
print("FNT:", fnt_path)
print("Glyph count:", len(glyphs))
print("Atlas:", ATLAS, "x", ATLAS)

for word in required:
    missing = [c for c in word if ord(c) not in available]
    print(word, "OK" if not missing else f"MISSING: {missing}")

if any(ord(c) not in available for word in required for c in word):
    raise RuntimeError("Ada glyph yang belum tersedia.")