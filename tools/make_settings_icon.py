"""the icon in the settings: a white globe on blue with the gloss of ios 6. python3 tools/make_settings_icon.py"""
from PIL import Image, ImageDraw, ImageFilter, ImageChops
S = 58 * 16


def picture():
    top, bottom = (112, 176, 238), (20, 82, 168)
    base = Image.new('RGB', (1, S))
    for y in range(S):
        base.putpixel((0, y), tuple(round(a + (b - a) * y / S) for a, b in zip(top, bottom)))
    base = base.resize((S, S))
    line = Image.new('L', (S, S))
    d = ImageDraw.Draw(line)
    c, r, w = S / 2, S * .335, round(S * .042)
    d.ellipse((c - r, c - r, c + r, c + r), outline=255, width=w)
    d.ellipse((c - r * .46, c - r, c + r * .46, c + r), outline=255, width=w)
    d.line((c, c - r, c, c + r), fill=255, width=w)
    d.line((c - r, c, c + r, c), fill=255, width=w)
    for y in (-.5, .5):
        x = r * (1 - y * y) ** .5
        d.line((c - x, c + y * r, c + x, c + y * r), fill=255, width=w)
    shadow = ImageChops.offset(line, 0, round(S * .02)).filter(ImageFilter.GaussianBlur(S * .012)).point(lambda v: v * .45)
    base.paste((8, 40, 92), mask=shadow)
    base.paste((255, 255, 255), mask=line)
    # the arc of light over the upper half
    arc = Image.new('L', (S, S))
    ImageDraw.Draw(arc).ellipse((-S * .45, -S * 1.02, S * 1.45, S * .5), fill=255)
    fade = Image.new('L', (1, S))
    for y in range(S):
        fade.putpixel((0, y), max(0, round(105 - 75 * y / (S * .5))))
    base.paste((255, 255, 255), mask=ImageChops.multiply(arc, fade.resize((S, S))))
    edge = Image.new('L', (S, S))
    ImageDraw.Draw(edge).rounded_rectangle((0, 0, S - 1, S - 1), S * .175, fill=255)
    base.putalpha(edge)
    return base


if __name__ == '__main__':
    p = picture()
    for name, size in (('loader/WebKit6.png', 29), ('loader/WebKit6@2x.png', 58)):
        p.resize((size, size), Image.LANCZOS).save(name, optimize=True)
