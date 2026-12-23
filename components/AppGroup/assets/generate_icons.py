"""Regenerate the launcher icons of the app groups and of Remote (requires Pillow)."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

HERE = Path(__file__).resolve().parent
SCALE = 8
SIZE = 112


def bounds(values):
    return tuple(round(v * SCALE) for v in values)


def polyline(draw, points, color, width):
    for start, end in zip(points, points[1:]):
        draw.line(bounds((*start, *end)), fill=color, width=round(width * SCALE))
    for x, y in points:
        draw.ellipse(bounds((x - width/2, y - width/2, x + width/2, y + width/2)), fill=color)


def background(top, bottom):
    icon = Image.new('RGBA', (SIZE * SCALE, SIZE * SCALE))
    mask = Image.new('L', icon.size)
    ImageDraw.Draw(mask).rounded_rectangle(bounds((1, 1, 111, 111)), radius=26*SCALE, fill=255)
    surface = Image.new('RGBA', icon.size)
    draw = ImageDraw.Draw(surface)
    for y in range(surface.height):
        t = y / (surface.height - 1)
        draw.line((0, y, surface.width, y),
                  fill=tuple(round(a + (b-a)*t) for a, b in zip(top, bottom)) + (255,))
    icon.paste(surface, (0, 0), mask)
    return icon


def with_shadow(icon, draw_shape):
    shadow = Image.new('RGBA', icon.size)
    draw_shape(ImageDraw.Draw(shadow), 4, (0, 0, 0, 70))
    icon = Image.alpha_composite(icon, shadow.filter(ImageFilter.GaussianBlur(2.5*SCALE)))
    draw = ImageDraw.Draw(icon)
    draw_shape(draw, 0, '#f7fbfb')
    return icon, draw


def diagnostics():
    """The round board with a pulse line on its screen."""
    icon, draw = with_shadow(background((38, 178, 170), (13, 122, 138)),
                             lambda d, y, fill: d.ellipse(bounds((15, 15+y, 97, 97+y)), fill=fill))
    draw.ellipse(bounds((20, 20, 92, 92)), fill='#12343d')
    polyline(draw, ((27, 57), (41, 57), (47, 44), (55, 74), (64, 35), (71, 57), (85, 57)), '#5df2c8', 4.6)
    return icon


def games():
    """A gamepad."""
    def pad(d, y, fill):
        d.rounded_rectangle(bounds((20, 34+y, 92, 72+y)), radius=19*SCALE, fill=fill)
        d.ellipse(bounds((14, 44+y, 46, 88+y)), fill=fill)
        d.ellipse(bounds((66, 44+y, 98, 88+y)), fill=fill)
    icon, draw = with_shadow(background((139, 104, 245), (86, 60, 196)), pad)
    draw.rounded_rectangle(bounds((25, 50, 47, 57)), radius=2*SCALE, fill='#4a34a8')
    draw.rounded_rectangle(bounds((32.5, 42.5, 39.5, 64.5)), radius=2*SCALE, fill='#4a34a8')
    draw.ellipse(bounds((66, 53, 76, 63)), fill='#ff6b6b')
    draw.ellipse(bounds((77, 43, 87, 53)), fill='#2fc48d')
    return icon


def multimedia():
    """A picture frame with a play sign and a film edge."""
    icon, draw = with_shadow(background((255, 146, 92), (226, 74, 110)),
                             lambda d, y, fill: d.rounded_rectangle(bounds((17, 25+y, 95, 87+y)), radius=10*SCALE, fill=fill))
    draw.rounded_rectangle(bounds((30, 31, 82, 81)), radius=4*SCALE, fill='#51233f')
    for y in range(33, 80, 10):
        for x in (21, 86):
            draw.rounded_rectangle(bounds((x, y, x+5, y+6)), radius=1.5*SCALE, fill='#d9487a')
    draw.polygon([(x*SCALE, y*SCALE) for x, y in ((47, 43), (47, 69), (69, 56))], fill='#ffd166')
    return icon


def remote():
    """A hand-held remote control that sends waves."""
    icon, draw = with_shadow(background((74, 144, 245), (38, 84, 200)),
                             lambda d, y, fill: d.rounded_rectangle(bounds((38, 34+y, 74, 98+y)), radius=12*SCALE, fill=fill))
    for radius in (12, 21):
        draw.arc(bounds((56-radius, 30-radius, 56+radius, 30+radius)), 215, 325, fill='#ffffff', width=round(4.4*SCALE))
    draw.ellipse(bounds((44, 41, 68, 65)), fill='#2654c8')
    draw.polygon([(x*SCALE, y*SCALE) for x, y in ((52.5, 47), (52.5, 59), (62.5, 53))], fill='#ffffff')
    for x in (44, 59):
        for y in (71, 82):
            draw.ellipse(bounds((x, y, x+9, y+9)), fill='#9db7e8')
    return icon


for draw_icon, folder in ((diagnostics, HERE), (games, HERE), (multimedia, HERE),
                          (remote, HERE.parents[1] / 'Remote/assets')):
    name = f'img_app_{draw_icon.__name__}'
    icon = draw_icon().resize((SIZE, SIZE), Image.Resampling.LANCZOS)
    pixels = icon.tobytes('raw', 'BGRA')
    rows = [','.join(f'0x{value:02x}' for value in pixels[i:i + 32])
            for i in range(0, len(pixels), 32)]
    source = '''// Original launcher artwork; regenerate with AppGroup/assets/generate_icons.py.
#include "lvgl.h"
static const uint8_t pixels[] = {
'''
    source += ''.join('    ' + row + ',\n' for row in rows)
    source += f'''}};
const lv_image_dsc_t {name} = {{
    .header = {{.magic=LV_IMAGE_HEADER_MAGIC, .cf=LV_COLOR_FORMAT_ARGB8888,
               .w=112, .h=112, .stride=448}},
    .data_size=sizeof(pixels), .data=pixels,
}};
'''
    (folder / f'{name}.c').write_text(source, encoding='utf-8', newline='\n')
