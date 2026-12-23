"""Regenerate the ball and the coin of the Gravity game (requires Pillow)."""
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw

HERE = Path(__file__).resolve().parent
SCALE = 16


def circle(size, radius, dx=0, dy=0):
    mask = Image.new('L', (size * SCALE, size * SCALE))
    center = size * SCALE / 2
    x, y, r = center + dx * SCALE, center + dy * SCALE, radius * SCALE
    ImageDraw.Draw(mask).ellipse((x - r, y - r, x + r, y + r), fill=255)
    return mask


def ball(size=48):
    """A beach ball: six coloured panels, a white cap and a dark rim."""
    image = Image.new('RGBA', (size * SCALE, size * SCALE))
    image.paste('#26313f', mask=circle(size, 23.5))
    panels = Image.new('RGBA', image.size)
    draw = ImageDraw.Draw(panels)
    for index, color in enumerate(('#ef4b4b', '#fdfdfd', '#ffc53d', '#fdfdfd', '#3f8cff', '#fdfdfd')):
        draw.pieslice((0, 0, *image.size), index * 60 - 30, index * 60 + 30, fill=color)
    image.paste(panels, mask=circle(size, 21.5))
    # Shade the side away from the light.
    shade = ImageChops.subtract(circle(size, 21.5), circle(size, 22, -5, -5)).point(lambda v: v // 4)
    image.paste('#26313f', mask=shade)
    image.paste('#fdfdfd', mask=circle(size, 5))
    return image


def coin(size=16):
    image = Image.new('RGBA', (size * SCALE, size * SCALE))
    image.paste('#a86400', mask=circle(size, 7.8))
    image.paste('#ffd54a', mask=circle(size, 6.6))
    image.paste('#f0a81c', mask=circle(size, 4.6))
    image.paste('#ffe58a', mask=circle(size, 1.6, -1, -1))
    return image


for name, size, image in (('gravity_ball', 48, ball()), ('gravity_coin', 16, coin())):
    pixels = image.resize((size, size), Image.Resampling.LANCZOS).tobytes('raw', 'BGRA')
    rows = [','.join(f'0x{value:02x}' for value in pixels[i:i + 32])
            for i in range(0, len(pixels), 32)]
    source = '''// Original artwork; regenerate with generate_images.py.
#include "lvgl.h"
static const uint8_t pixels[] = {
'''
    source += ''.join('    ' + row + ',\n' for row in rows)
    source += f'''}};
const lv_image_dsc_t {name} = {{
    .header = {{.magic=LV_IMAGE_HEADER_MAGIC, .cf=LV_COLOR_FORMAT_ARGB8888,
               .w={size}, .h={size}, .stride={size * 4}}},
    .data_size=sizeof(pixels), .data=pixels,
}};
'''
    (HERE / f'{name}.c').write_text(source, encoding='utf-8', newline='\n')
