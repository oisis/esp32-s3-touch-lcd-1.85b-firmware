"""Regenerate the picture in the Music player: a vinyl record (requires Pillow)."""
from pathlib import Path
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
SCALE = 8
SIZE = 88


def disc(draw, radius, color):
    low, high = (SIZE/2 - radius) * SCALE, (SIZE/2 + radius) * SCALE - 1
    draw.ellipse((low, low, high, high), fill=color)


image = Image.new('RGBA', (SIZE * SCALE, SIZE * SCALE))
draw = ImageDraw.Draw(image)
disc(draw, 43.5, '#1b2230')
for radius in range(40, 19, -4):
    disc(draw, radius, '#313c50')
    disc(draw, radius - 0.8, '#1b2230')
# Two opposite reflections, only on the grooves.
shine = Image.new('RGBA', image.size)
low, high = (SIZE/2 - 41) * SCALE, (SIZE/2 + 41) * SCALE
for start in (205, 25):
    ImageDraw.Draw(shine).pieslice((low, low, high, high), start, start + 40, fill=(255, 255, 255, 34))
image = Image.alpha_composite(image, shine)
draw = ImageDraw.Draw(image)
disc(draw, 17, '#2f7df6')
disc(draw, 13.5, '#5b9bff')
disc(draw, 3, '#f4f7fc')

image = image.resize((SIZE, SIZE), Image.Resampling.LANCZOS)
pixels = image.tobytes('raw', 'BGRA')
rows = [','.join(f'0x{value:02x}' for value in pixels[i:i + 32])
        for i in range(0, len(pixels), 32)]
source = '''// Original artwork; regenerate with generate_cover.py.
#include "lvgl.h"
static const uint8_t pixels[] = {
'''
source += ''.join('    ' + row + ',\n' for row in rows)
source += f'''}};
const lv_image_dsc_t img_music_cover = {{
    .header = {{.magic=LV_IMAGE_HEADER_MAGIC, .cf=LV_COLOR_FORMAT_ARGB8888,
               .w={SIZE}, .h={SIZE}, .stride={SIZE * 4}}},
    .data_size=sizeof(pixels), .data=pixels,
}};
'''
(HERE / 'img_music_cover.c').write_text(source, encoding='utf-8', newline='\n')
