"""Draws the DHgram (Dark Hurricane) app icon and writes every icon file
the Windows and Linux builds use.

    python build-local/make-icons.py [--preview out.png]

Needs Pillow and numpy. Change the colours or shape below and run it again.
"""
import math
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ART = Path(__file__).resolve().parent.parent / 'Telegram' / 'Resources' / 'art'

# Palette: a dark storm sky, a glowing cyan to violet storm.
SKY_CENTER = (30, 36, 74)
SKY_EDGE = (6, 8, 18)
RIM = (74, 92, 190)
STORM = [(0.0, (94, 235, 255)), (0.5, (108, 123, 255)), (1.0, (172, 92, 255))]
GLOW = (90, 120, 255)


def lerp_stops(stops, t):
    t = np.clip(t, 0.0, 1.0)
    out = np.zeros(t.shape + (3,), dtype=np.float32)
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        k = np.clip((t - t0) / (t1 - t0), 0.0, 1.0)[..., None]
        inside = ((t >= t0) & (t <= t1))[..., None]
        out = np.where(inside, np.array(c0) + (np.array(c1) - np.array(c0)) * k, out)
    return out


def arm(theta0, sweep, r0, r1, w0, size, n=600, taper=0.85):
    """A spiral arm leaving a ring tangentially and tapering to a point."""
    c = size / 2
    t = np.linspace(0.0, 1.0, n)
    r = r0 + (r1 - r0) * t ** 1.6
    a = theta0 + sweep * t
    x, y = c + r * np.cos(a), c + r * np.sin(a)
    dx, dy = np.gradient(x), np.gradient(y)
    length = np.hypot(dx, dy)
    nx, ny = -dy / length, dx / length
    w = w0 * (1.0 - t) ** taper / 2
    left = list(zip(x + nx * w, y + ny * w))
    right = list(zip(x - nx * w, y - ny * w))
    return left + right[::-1]


def storm_mask(size, small):
    R = size / 2
    if small:  # Bold and simple, readable at 16 px.
        eye, ring, sweep, reach, taper = 0.11 * R, 0.25 * R, math.radians(140), 0.90 * R, 0.55
    else:
        eye, ring, sweep, reach, taper = 0.10 * R, 0.17 * R, math.radians(205), 0.84 * R, 0.85
    mid = eye + ring / 2
    mask = Image.new('L', (size, size), 0)
    draw = ImageDraw.Draw(mask)
    draw.ellipse([R - eye - ring, R - eye - ring, R + eye + ring, R + eye + ring], fill=255)
    for k in range(2):
        theta0 = math.radians(-120) + k * math.pi
        draw.polygon(arm(theta0, sweep, mid, reach, ring, size, taper=taper), fill=255)
    draw.ellipse([R - eye, R - eye, R + eye, R + eye], fill=0)
    return mask


def cloud_bands(size):
    """Faint spiral cloud bands in the sky, only for the large sizes."""
    R = size / 2
    mask = Image.new('L', (size, size), 0)
    draw = ImageDraw.Draw(mask)
    for k in range(6):
        theta0 = math.radians(-60) + k * math.pi / 3
        draw.polygon(arm(theta0, math.radians(120), 0.42 * R, 0.98 * R, 0.07 * R, size), fill=255)
    return mask.filter(ImageFilter.GaussianBlur(size * 0.01))


def render(size, small):
    R = size / 2
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32) + 0.5
    dist = np.hypot(xx - R, yy - R) / R

    # Sky: radial gradient, slightly lit from the top left.
    light = np.clip(1.0 - np.hypot(xx - R * 0.75, yy - R * 0.7) / (1.3 * R), 0, 1)
    sky = np.array(SKY_EDGE) + (np.array(SKY_CENTER) - np.array(SKY_EDGE)) * (light ** 1.2)[..., None]
    rgb = sky.astype(np.float32)

    if not small:
        bands = np.asarray(cloud_bands(size), dtype=np.float32)[..., None] / 255
        rgb = rgb + (np.array((150, 170, 255)) - rgb) * bands * 0.10

    # Glow under the storm.
    mask = storm_mask(size, small)
    glow = np.asarray(mask.filter(ImageFilter.GaussianBlur(size * (0.02 if small else 0.045))),
                      dtype=np.float32)[..., None] / 255
    rgb = rgb + (np.array(GLOW) - rgb) * glow * (0.35 if small else 0.6)

    # The storm itself, a diagonal cyan to violet gradient.
    diag = ((xx + yy) / (2 * size) - 0.15) / 0.7
    storm = lerp_stops(STORM, diag)
    if small:  # Lighter, so the storm stands out from the sky at 16 px.
        storm = storm + (255 - storm) * 0.22
    m = np.asarray(mask, dtype=np.float32)[..., None] / 255
    rgb = rgb * (1 - m) + storm * m

    # Rim, so the dark disc keeps its edge on a dark taskbar.
    rim_width = 0.035 if small else 0.018
    rim = np.clip((dist - (1 - rim_width)) / rim_width, 0, 1)[..., None]
    rgb = rgb + (np.array(RIM) - rgb) * rim * (0.75 if small else 0.55)

    alpha = np.clip((1.0 - dist) * R, 0, 1) * 255  # Anti-aliased disc edge.
    out = np.dstack([np.clip(rgb, 0, 255), alpha]).astype(np.uint8)
    return Image.fromarray(out, 'RGBA')


def build():
    large = render(2048, small=False)
    little = render(512, small=True)

    def at(px):
        source = little if px <= 40 else large
        return source.resize((px, px), Image.LANCZOS)

    ico_sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
    frames = [at(s) for s in ico_sizes]
    for name in ('icon.ico', 'icon256.ico'):
        frames[-1].save(ART / name, sizes=[(s, s) for s in ico_sizes],
                        append_images=frames[:-1])

    # PNGs keep the pixel size of the files they replace.
    for name in ('icon16', 'icon32', 'icon48', 'icon64', 'icon128', 'icon256', 'icon512'):
        px = int(name[4:])
        for suffix in ('', '@2x'):
            at(px).save(ART / f'{name}{suffix}.png', optimize=True)
    at(256).save(ART / 'logo_256.png', optimize=True)
    at(512).save(ART / 'logo_256_no_margin.png', optimize=True)
    at(512).save(ART / 'icon_round512@2x.png', optimize=True)
    return at


def preview(at, path):
    sizes = [16, 24, 32, 48, 64, 128, 256]
    width = sum(sizes) + 20 * (len(sizes) + 1)
    sheet = Image.new('RGBA', (width, 2 * 256 + 60), (32, 32, 32, 255))
    light = Image.new('RGBA', (width, 256 + 20), (243, 243, 243, 255))
    sheet.paste(light, (0, 256 + 40))
    x = 20
    for s in sizes:
        im = at(s)
        sheet.alpha_composite(im, (x, 20 + 256 - s))
        sheet.alpha_composite(im, (x, 256 + 50 + 256 - s))
        x += s + 20
    sheet.save(path)


if __name__ == '__main__':
    at = build()
    if '--preview' in sys.argv:
        preview(at, sys.argv[sys.argv.index('--preview') + 1])
    print('icons written to', ART)
