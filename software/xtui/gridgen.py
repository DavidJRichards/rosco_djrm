from PIL import Image, ImageDraw

width, height = 320, 240
cols, rows = 10, 10
cell_w, cell_h = width // cols, height // rows

img = Image.new("RGB", (width, height), "white")
draw = ImageDraw.Draw(img)

for r in range(rows):
    for c in range(cols):
        x0, y0 = c * cell_w, r * cell_h
        x1, y1 = x0 + cell_w - 1, y0 + cell_h - 1
        draw.rectangle([x0, y0, x1, y1], outline="black")
        draw.text((x0 + 4, y0 + 7), f"{c},{r}", fill="black")

img.save("grid_320x240.bmp")
