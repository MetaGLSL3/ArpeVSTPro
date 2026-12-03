import pathlib

from PIL import Image, ImageDraw, ImageFont

from generate_textures import PANELS, brushed

OUTPUT = pathlib.Path(__file__).resolve().parent.parent / "Installer" / "Art"
INK = (28, 30, 34)
AMBER = (255, 179, 71)
VOICES = [(255, 179, 71), (184, 242, 107), (91, 200, 255), (197, 139, 255)]
BUTTONS = {"back": "Back", "next": "Next", "install": "Install", "finish": "Finish", "cancel": "Cancel"}


def surface(name, width, height):
    tile = brushed(*PANELS[name])
    image = Image.new("RGB", (width, height))
    for left in range(0, width, tile.width):
        for top in range(0, height, tile.height):
            image.paste(tile, (left, top))
    return image


def bevel(image):
    draw = ImageDraw.Draw(image)
    right, bottom = image.width - 1, image.height - 1
    draw.line([(0, bottom), (0, 0), (right, 0)], fill=(242, 244, 247), width=3)
    draw.line([(0, bottom), (right, bottom), (right, 0)], fill=(58, 62, 69), width=3)


def curve(start, end, steps=64):
    points = []
    for index in range(steps + 1):
        t = index / steps
        eased = t * t * (3 - 2 * t)
        points.append((start[0] + (end[0] - start[0]) * t, start[1] + (end[1] - start[1]) * eased))
    return points


def logo(image, left, top, size):
    draw = ImageDraw.Draw(image)
    radius = size * 0.045
    stroke = max(2, int(size * 0.035))
    for index, colour in enumerate(VOICES):
        start = (left + size * 0.1, top + size * (0.2 + 0.2 * index))
        end = (left + size * 0.9, top + size * (0.2 + 0.2 * ((index * 3 + 1) % 4)))
        draw.line(curve(start, end), fill=colour, width=stroke, joint="curve")
        draw.ellipse([start[0] - radius, start[1] - radius, start[0] + radius, start[1] + radius], fill=colour)
        draw.ellipse([end[0] - radius, end[1] - radius, end[0] + radius, end[1] + radius], outline=colour, width=stroke)


def font(size):
    for name in ("segoeuib.ttf", "DejaVuSans-Bold.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    return ImageFont.load_default(size)


def side():
    image = surface("metal_dark.png", 430, 824)
    logo(image, 45, 180, 340)
    draw = ImageDraw.Draw(image)
    draw.text((215, 580), "ArpeVST Pro", font=font(48), fill=AMBER, anchor="mm")
    draw.text((215, 640), "MetaGLSL", font=font(28), fill=(217, 221, 226), anchor="mm")
    bevel(image)
    return image


def small():
    image = surface("metal_dark.png", 232, 232)
    logo(image, 0, 0, 232)
    bevel(image)
    return image


def button(label):
    image = surface("metal_header.png", 240, 69)
    bevel(image)
    ImageDraw.Draw(image).text((120, 34), label, font=font(28), fill=INK, anchor="mm")
    return image


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    surface("metal_panel.png", 1272, 922).save(OUTPUT / "back.png")
    side().save(OUTPUT / "side.png")
    small().save(OUTPUT / "small.png")
    for name, label in BUTTONS.items():
        button(label).save(OUTPUT / f"button_{name}.bmp")


if __name__ == "__main__":
    main()
