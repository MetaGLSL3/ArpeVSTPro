import pathlib
import random

from PIL import Image, ImageChops, ImageFilter

OUTPUT = pathlib.Path(__file__).resolve().parent.parent / "Assets" / "Png"
SIZE = 512
STRETCH = 64
PANELS = {
    "metal_panel.png": (150, 154, 160, 34, 11),
    "metal_dark.png": (46, 49, 54, 18, 23),
    "metal_header.png": (178, 182, 188, 40, 37),
}


def brushed(red, green, blue, contrast, seed):
    generator = random.Random(seed)
    narrow = SIZE // STRETCH
    noise = Image.new("L", (narrow, SIZE))
    noise.putdata([generator.randrange(256) for _ in range(narrow * SIZE)])
    tiled = Image.new("L", (narrow * 3, SIZE))
    for column in range(3):
        tiled.paste(noise, (column * narrow, 0))
    wide = tiled.resize((SIZE * 3, SIZE), Image.Resampling.BICUBIC)
    streaks = wide.crop((SIZE, 0, SIZE * 2, SIZE)).filter(ImageFilter.GaussianBlur(0.4))
    grain = Image.new("L", (SIZE, SIZE))
    grain.putdata([generator.randrange(96, 160) for _ in range(SIZE * SIZE)])
    mixed = ImageChops.add(streaks, grain, 1.0, -128)
    channels = [
        mixed.point(lambda value, base=base: max(0, min(255, base + (value - 128) * contrast // 128)))
        for base in (red, green, blue)
    ]
    return Image.merge("RGB", channels)


def main():
    OUTPUT.mkdir(parents=True, exist_ok=True)
    for name, settings in PANELS.items():
        brushed(*settings).save(OUTPUT / name, optimize=True)


if __name__ == "__main__":
    main()
