import os
import sys
import struct
from PIL import Image, ImageEnhance

def convert_image(input_path, output_path, widescreen=False, vivid=False):
    target_w = 424 if widescreen else 320
    target_h = 240

    # Load and convert to RGB
    img = Image.open(input_path).convert("RGB")

    # Resize while preserving aspect ratio, centered on black background
    img.thumbnail((target_w, target_h), Image.Resampling.LANCZOS)
    canvas = Image.new("RGB", (target_w, target_h), (0, 0, 0))
    offset_x = (target_w - img.width) // 2
    offset_y = (target_h - img.height) // 2
    canvas.paste(img, (offset_x, offset_y))

    # Quantize to 256 colors (adaptive palette with dithering)
    if vivid:
        canvas = ImageEnhance.Color(canvas).enhance(1.6)
        canvas = ImageEnhance.Contrast(canvas).enhance(1.25)
        dither_mode = Image.Dither.NONE
    else:
        dither_mode = Image.Dither.FLOYDSTEINBERG

    pal_img = canvas.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=dither_mode)

    # Extract 256 RGB triplets and pack into Xosera 12-bit 0x0RGB big-endian words
    raw_pal = pal_img.getpalette()[:768]
    xosera_pal = bytearray()
    for i in range(0, 768, 3):
        r = (raw_pal[i]     >> 4) & 0x0F
        g = (raw_pal[i + 1] >> 4) & 0x0F
        b = (raw_pal[i + 2] >> 4) & 0x0F
        word = (r << 8) | (g << 4) | b
        xosera_pal += struct.pack(">H", word)  # Big-endian 16-bit word for 68000

    # Extract raw 8-bit pixel indices
    pixel_bytes = pal_img.tobytes()

    # Header: Magic "XRAW" (4B), Width (2B), Height (2B), Reserved (8B) -> 16 bytes
    header = struct.pack(">4sHH8x", b"XRAW", target_w, target_h)

    with open(output_path, "wb") as f:
        f.write(header)
        f.write(xosera_pal)
        f.write(pixel_bytes)

    print(f"Saved {output_path} ({target_w}x{target_h}, {len(header) + len(xosera_pal) + len(pixel_bytes)} bytes)")

if __name__ == "__main__":
    wide  = "--wide" in sys.argv
    vivid = "--vivid" in sys.argv
    args  = [a for a in sys.argv[1:] if a not in ("--wide", "--vivid")]

    if len(args) < 1:
        print("Usage: python png2xosera.py <input_image> [output.xra] [--wide]")
        sys.exit(1)

    in_path = args[0]
    out_path = args[1] if len(args) >= 2 else os.path.splitext(in_path)[0] + ".xra"
    convert_image(in_path, out_path, widescreen=wide)
