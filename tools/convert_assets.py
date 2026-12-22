#!/usr/bin/env python3
"""Converts Lunacraft's art, font and sound to NUON formats.

usage: convert_assets.py <lunacraft checkout> <gen dir>
Writes one binary per kind plus assets.h / assets.s, which pulls them in with .binclude."""

import sys, os, subprocess
import numpy as np
from PIL import Image, ImageFont, ImageDraw

SRC = os.path.join(sys.argv[1], 'assets')
OUT = sys.argv[2]
img = lambda p: Image.open(os.path.join(SRC, 'images', p))
files, consts, tables = [], [], []


def grb(a, transparent=False):
    """RGBA uint8 array -> big-endian G6 R5 B5 words; colour 0 is kept for see-through texels"""
    a = a.astype(int)
    q = lambda v, n: np.minimum((v * ((1 << n) - 1) + 127) // 255, (1 << n) - 1)
    w = (q(a[..., 1], 6) << 10) | (q(a[..., 0], 5) << 5) | q(a[..., 2], 5)
    if transparent:
        w = np.where(a[..., 3] < 128, 0, np.where(w == 0, 1 << 10 | 1 << 5 | 1, w))
    return w.astype('>u2')


def emit(name, data):
    data = bytes(data)
    data += b'\0' * (-len(data) % 16)
    open(os.path.join(OUT, name + '.bin'), 'wb').write(data)
    files.append((name, len(data)))
    return len(data)


def halve(a):
    return ((a[0::2, 0::2].astype(int) + a[1::2, 0::2] + a[0::2, 1::2] + a[1::2, 1::2] + 2) // 4).astype(
        np.uint8
    )


# block tiles: 16x16 with two smaller mip levels, 672 bytes each
atlas = np.array(img('texture_atlas.png').convert('RGBA'))
tiles = [int(x) for x in open(os.path.join(OUT, 'tiles.txt'))]
b = bytearray()
alpha = []
for t in tiles:
    y, x = t // 14 * 16, t % 14 * 16
    a = atlas[y : y + 16, x : x + 16]
    alpha.append(int(a[..., 3].mean()))
    for _ in range(3):
        b += grb(a).tobytes()
        a = halve(a)
emit('blocktex', b)
tables.append('const unsigned char tile_alpha[%d] = {%s};' % (len(tiles), ', '.join(map(str, alpha))))
consts.append('extern const unsigned char tile_alpha[%d]; /* mean opacity of each tile */' % len(tiles))

# entity textures, padded to powers of two (order: the T_ enum)
names = [
    'astronaut',
    'blue_mob',
    'brown_mob',
    'giraffe',
    'green_mob',
    'slug',
    'turret',
    'player_arm',
    'player_drill',
    'player_pistol',
]
b = bytearray()
info = []
for n in names:
    a = np.array(img('entities/%s.png' % n).convert('RGBA'))
    h, w = a.shape[:2]
    W, H = 1 << (w - 1).bit_length(), 1 << (h - 1).bit_length()
    p = np.pad(a, ((0, H - h), (0, W - w), (0, 0)), 'edge')
    info.append((len(b), W, H))
    b += grb(p).tobytes()
emit('enttex', b)
consts.append(
    'typedef struct { unsigned short off, w, h; } texinfo;\nextern const texinfo ent_info[%d];' % len(info)
)
tables.append('const texinfo ent_info[%d] = {%s};' % (len(info), ', '.join('{%d, %d, %d}' % i for i in info)))

# item icons 16x16
b = bytearray()
for n in open(os.path.join(OUT, 'icons.txt')).read().split():
    i = img('items/%s.png' % n).convert('RGBA')
    if i.size != (16, 16):
        i = i.resize((16, 16), Image.BOX)
    a = np.array(i).astype(int)
    k = a[..., 3:]  # glass and crystals are faint: lay them over grey
    a[..., :3] = (a[..., :3] * k + np.array([88, 92, 104]) * (255 - k)) // 255
    a[..., 3] = np.where(k[..., 0] < 24, 0, 255)
    b += grb(a, True).tobytes()
emit('icontex', b)

# mining cracks 32x32: five stages
b = bytearray()
for k in range(5):
    a = np.array(img('selection_%d.png' % k).convert('RGBA'))
    a[..., 3] = np.where(a[..., 3], 255, 0)  # drawn half clear, see gfx_cracks
    b += grb(a, True).tobytes()
emit('cracktex', b)

# sky: sun glow (for additive blending), planet, star directions from the six cube faces
front = np.array(img('skybox/skybox_front.png').convert('RGBA')).astype(float)
c = (
    Image.fromarray((front[..., :3] * front[..., 3:] / 255).astype(np.uint8))
    .crop((144, 144, 336, 336))
    .resize((32, 32), Image.BOX)
)
sun = np.dstack([np.array(c), np.full((32, 32), 255)])
back = img('skybox/skybox_back.png').convert('RGBA').crop((192, 192, 288, 288)).resize((32, 32), Image.BOX)
emit('skytex', grb(sun).tobytes() + grb(np.array(back), True).tobytes())
stars = []
for f, d in (
    ('right', lambda s, t: (1, -t, -s)),
    ('left', lambda s, t: (-1, -t, s)),
    ('top', lambda s, t: (s, 1, t)),
    ('bottom', lambda s, t: (s, -1, -t)),
    ('front', lambda s, t: (s, -t, 1)),
    ('back', lambda s, t: (-s, -t, -1)),
):
    a = np.array(img('skybox/skybox_%s.png' % f).convert('RGBA'))[::-1]  # stb flips the faces on load
    m = (a[..., 3] > 250) & (a[..., :3].min(-1) > 250)
    m[150:330, 150:330] = False
    seen = np.zeros_like(m)
    for y, x in zip(*np.nonzero(m)):
        if seen[y, x]:
            continue
        seen[max(0, y - 3) : y + 4, max(0, x - 3) : x + 4] = True
        v = np.array(d((x + 1) / 240 - 1, (y + 1) / 240 - 1), float)
        v /= np.linalg.norm(v)
        stars.append(np.round(v * 16384).astype(int))
consts.append('#define STAR_COUNT %d\nextern const short star_dirs[STAR_COUNT][3]; /* 2.14 */' % len(stars))
tables.append(
    'const short star_dirs[STAR_COUNT][3] = {%s};' % ', '.join('{%d, %d, %d}' % tuple(v) for v in stars)
)

# font: the game's own typeface at 16 px, 128x32 4-bit pages, 1 = ink
f = ImageFont.truetype(os.path.join(SRC, 'fonts/ack.ttf'), 16)
pages, met = [], []
page = np.zeros((32, 128), np.uint8)
px = py = 0
for ch in range(32, 127):
    i = Image.new('1', (24, 24))
    ImageDraw.Draw(i).text((4, 2), chr(ch), fill=1, font=f)
    a = np.array(i)
    xs = np.nonzero(a.any(0))[0]
    adv = max(1, round(f.getlength(chr(ch))))
    if len(xs) == 0:
        met.append((0, 0, 0, 0, adv))
        continue
    x0, x1 = xs[0], xs[-1] + 1
    g = a[6:14, x0:x1]
    assert not a[:6].any() and not a[16:].any(), (chr(ch), np.nonzero(a.any(1))[0])
    if px + x1 - x0 + 1 > 128:
        px = 0
        py += 8
    if py > 24:
        pages.append(page)
        page = np.zeros((32, 128), np.uint8)
        px = py = 0
    page[py : py + 8, px : px + x1 - x0] = g
    met.append((len(pages), px, py, x1 - x0, x1 - x0 + 1))
    px += x1 - x0 + 1
pages.append(page)
emit('fonttex', b''.join((p[:, 0::2] << 4 | p[:, 1::2]).astype(np.uint8).tobytes() for p in pages))
consts.append(
    '#define FONT_PAGES %d\ntypedef struct { unsigned char page, x, y, w, adv; } glyph_t;\nextern const glyph_t font_glyphs[95];'
    % len(pages)
)
tables.append('const glyph_t font_glyphs[95] = {%s};' % ', '.join('{%d, %d, %d, %d, %d}' % m for m in met))

# title pictures with the logo laid over them, 320x240 in 256 colours
logo = img('lunacraft.png').convert('RGBA')
logo = logo.resize((272, 41), Image.LANCZOS)
b = bytearray()
for k in range(1, 6):
    i = img('main_menu_%d.png' % k).convert('RGB')
    w, h = i.size
    cw = h * 4 // 3
    i = i.crop(((w - cw) // 2, 0, (w + cw) // 2, h)).resize((320, 240), Image.LANCZOS)
    i.paste(logo, (24, 16), logo)
    q = i.quantize(256, Image.MEDIANCUT, dither=Image.FLOYDSTEINBERG)
    pal = np.array(q.getpalette() + [0] * 768)[:768].reshape(256, 3)
    b += grb(np.column_stack([pal, np.full(256, 255)])).tobytes() + np.array(q).tobytes()
emit('titles', b)
consts.append('#define TITLE_COUNT 5\n#define TITLE_BYTES (512 + 320 * 240)')

# the spacesuit figure of the inventory screen
i = img('ui/inventory_base.png').convert('RGBA')
a = np.array(i)
s = i.crop((1140, 100, 1420, 640))
bb = s.getbbox()
s = s.crop(bb).resize((40, 72), Image.BOX)
emit('suitpic', grb(np.array(s), True).tobytes())

# sound effects: 24 kHz mono 16-bit big-endian; music: 12 kHz mono IMA ADPCM


def pcm(path, rate, extra=''):
    r = subprocess.run(
        ['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(rate)]
        + extra.split()
        + ['-f', 's16le', '-'],
        capture_output=True,
        check=True,
    )
    return np.frombuffer(r.stdout, '<i2').astype(int)


sfx = [
    'alienjump',
    'blockbreak',
    'blockplace',
    'craft',
    'ding',
    'drill',
    'drill3',
    'hurt',
    'jetpack',
    'jump',
    'land',
    'lasergun',
    'medkit',
    'pickup',
    'lowbeep',
    'reward',
    'teleport',
]
b = bytearray()
tab = []
for n in sfx:
    s = pcm(os.path.join(SRC, 'sounds', n + '.wav'), 24000)
    tab.append((len(b), len(s)))
    b += s.astype('>i2').tobytes()
    b += b'\0' * (-len(b) % 16)
emit('sfx', b)
consts += (
    ['enum {']
    + ['\tS_%s,' % n.upper() for n in sfx]
    + ['\tS_COUNT', '};', 'extern const int sfx_table[S_COUNT][2]; /* byte offset, samples */']
)
tables.append('const int sfx_table[S_COUNT][2] = {%s};' % ', '.join('{%d, %d}' % t for t in tab))
steps = [
    7,
    8,
    9,
    10,
    11,
    12,
    13,
    14,
    16,
    17,
    19,
    21,
    23,
    25,
    28,
    31,
    34,
    37,
    41,
    45,
    50,
    55,
    60,
    66,
    73,
    80,
    88,
    97,
    107,
    118,
    130,
    143,
    157,
    173,
    190,
    209,
    230,
    253,
    279,
    307,
    337,
    371,
    408,
    449,
    494,
    544,
    598,
    658,
    724,
    796,
    876,
    963,
    1060,
    1166,
    1282,
    1411,
    1552,
    1707,
    1878,
    2066,
    2272,
    2499,
    2749,
    3024,
    3327,
    3660,
    4026,
    4428,
    4871,
    5358,
    5894,
    6484,
    7132,
    7845,
    8630,
    9493,
    10442,
    11487,
    12635,
    13899,
    15289,
    16818,
    18500,
    20350,
    22385,
    24623,
    27086,
    29794,
    32767,
]


def adpcm(s):
    p = i = 0
    out = bytearray()
    lo = 0
    adj = [-1, -1, -1, -1, 2, 4, 6, 8]
    for k, v in enumerate(s.tolist()):
        st = steps[i]
        d = v - p
        c = 8 if d < 0 else 0
        d = abs(d)
        q = st >> 3
        if d >= st:
            c |= 4
            d -= st
            q += st
        if d >= st >> 1:
            c |= 2
            d -= st >> 1
            q += st >> 1
        if d >= st >> 2:
            c |= 1
            q += st >> 2
        p = max(-32768, min(32767, p - q if c & 8 else p + q))
        i = max(0, min(88, i + adj[c & 7]))
        if k & 1:
            out.append(lo << 4 | c)
        else:
            lo = c
    return bytes(out)


b = bytearray()
tab = []
for k in range(1, 6):
    s = pcm(os.path.join(SRC, 'sounds', 'theme%d.mp3' % k), 12000)
    s = s[: len(s) & ~1]
    tab.append((len(b), len(s)))
    b += adpcm(s)
emit('music', b)
consts.append(
    'extern const int music_table[5][2]; /* byte offset, samples */\nextern const short adpcm_steps[89];'
)
tables += [
    'const int music_table[5][2] = {%s};' % ', '.join('{%d, %d}' % t for t in tab),
    'const short adpcm_steps[89] = {%s};' % ', '.join(map(str, steps)),
]

h = (
    ['/* generated by tools/convert_assets.py: do not edit */', '#ifndef ASSETS_H', '#define ASSETS_H']
    + consts
    + ['extern unsigned char asset_%s[]; /* %d bytes */' % f for f in files]
    + ['#endif']
)
open(os.path.join(OUT, 'assets.h'), 'w').write('\n'.join(h) + '\n')
open(os.path.join(OUT, 'asset_tables.c'), 'w').write(
    '\n'.join(['/* generated by tools/convert_assets.py: do not edit */', '#include "assets.h"'] + tables)
    + '\n'
)
s = ['; generated by tools/convert_assets.py: do not edit', '\t.segment assets']
for n, _ in files:
    s += ['\t.align 16', '\t.export _asset_' + n, '_asset_%s:' % n, '\t.binclude "%s.bin"' % n]
open(os.path.join(OUT, 'assets.s'), 'w').write('\n'.join(s) + '\n')
print('stars', len(stars), 'font pages', len(pages))
[print('%9d %s' % (z, n)) for n, z in files]
print(sum(z for _, z in files), 'bytes in all')
