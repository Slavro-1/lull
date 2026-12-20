"""One square, mipmapped engraving mask. The metal itself lives in GLSL."""
import math
from pathlib import Path
import sys

import cairo

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
size = max(1536, int(sys.argv[3]) * 2)
surface = cairo.ImageSurface(cairo.FORMAT_RGB24, size, size)
c = cairo.Context(surface)
c.translate(size / 2, size / 2)
c.scale(size / 1024, size / 1024)
c.select_font_face('DejaVu Sans', cairo.FONT_SLANT_NORMAL, cairo.FONT_WEIGHT_NORMAL)
c.set_source_rgb(1, 1, 1)


def legend(text, radius, degrees, height, spacing, reverse=False):
    c.set_font_size(height)
    direction = -1 if reverse else 1
    advance = [c.text_extents(letter)[4] + spacing for letter in text]
    a = math.radians(degrees) - direction * sum(advance) / (2 * radius)
    for letter, width in zip(text, advance):
        da = width / radius * direction
        c.save()
        c.rotate(a + da / 2)
        c.translate(0, -radius)
        if reverse:
            c.rotate(math.pi)
        c.move_to((spacing-width)/2, height*.36)
        c.show_text(letter)
        c.restore()
        a += da


legend('L U M E N', 407, 0, 17, 2.3)
legend('1 : 1.2   /   55 mm', 407, 42, 15, 1.2)
legend('ASPHERICAL', 407, -42, 14, 2)
legend('APO    •    Ø 82', 407, 180, 15, 1.6, True)
legend('Nº  051178', 407, 139, 13, 1.5, True)
legend('MULTI COATED', 407, 221, 13, 1.5, True)
for angle in (90, 270):
    c.save()
    c.rotate(math.radians(angle))
    c.arc(0, -407, 2.3, 0, math.tau)
    c.fill()
    c.restore()

# The focus collar and name ring have separate transforms in the shader.
for i in range(240):
    c.save()
    c.rotate(i * math.tau / 240)
    c.rectangle(-.65, -453, 1.3, 10 if i % 10 == 0 else 6 if i % 5 == 0 else 3.4)
    c.fill()
    c.restore()
for i, mark in enumerate(('0.4', '0.45', '0.5', '0.6', '0.8', '1', '1.5', '2', '3', '5', '10', '∞')):
    legend(mark, 435, (i-6)*15, 12, .9)
surface.write_to_png(str(out / 'albedo.png'))
