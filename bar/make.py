#!/usr/bin/env python3
"""Makes Coldwake.bar, the control bar that Coldwake always shows. Needs Python 3 with Pillow and numpy; takes some minutes.

usage: make.py <Control Bar Pro data .big> <Control Bar Pro art .big> <coloured bar .big> <Zero Hour folder> <output>

The pictures come from Control Bar Pro 1.2 (1080p) by FAS and xezon, MIT, github.com/TheSuperHackers/GeneralsControlBar,
and from a version of them in one colour for each general. Everything in them that shows EA's art is taken out here:
- the emblems of the three sides and the game's title: the engine shows the player's own copy of these instead
- the rank meter, the pennant of a promotion and the radar's lit corner: drawn anew below
- the small emblems in the list of players: the game's own are used
- the grain of the metal, whose origin is unknown: a computed one is used
The windows and the scheme are written as changes to the player's own files, so none of the game's text is in here.
"""
import io, re, struct, sys, math
import numpy as np
from PIL import Image, ImageDraw

GEN = {'USA': (74,163,255), 'AIR': (120,215,255), 'LASER': (255,86,96), 'SWG': (184,142,255), 'CHINA': (255,92,60), 'NUKE': (196,240,60),
       'TANK': (255,160,50), 'INF': (255,214,80), 'GLA': (66,214,186), 'TOXIN': (124,250,84), 'DEMO': (255,128,36), 'STEALTH': (168,186,206)}
TEX = 'art\\textures\\'
HAND = 'data\\ini\\mappedimages\\handcreated\\'

def big(path):
    d = open(path, 'rb').read(); i = 16; out = {}
    for _ in range(struct.unpack('>I', d[8:12])[0]):
        o, n = struct.unpack('>II', d[i:i+8]); e = d.index(b'\0', i + 8)
        out[d[i+8:e].decode('latin1').replace('/', '\\').lower()] = d[o:o+n]; i = e + 1
    return out

def write_big(path, files):
    head = 16 + sum(9 + len(n) for n in files); body = b''; names = b''
    for n, d in files.items():
        names += struct.pack('>II', head + len(body), len(d)) + n.encode('latin1') + b'\0'; body += d
    open(path, 'wb').write(b'BIGF' + struct.pack('<I', head + len(body)) + struct.pack('>II', len(files), head) + names + body)

# --- pictures: DXT5 blocks that do not change are copied as they are
def picture(dds): return Image.open(io.BytesIO(dds)).convert('RGBA')
def blocks(im):
    b = io.BytesIO(); im.save(b, format='DDS', pixel_format='DXT5'); return b.getvalue()[128:]
def new_dds(like, im):
    d = blocks(im); h = bytearray(like[:128]); h[12:24] = struct.pack('<III', im.height, im.width, len(d)); return bytes(h) + d
def put(dds, im, x, y):
    """im (sides divisible by 4) at x, y of the picture"""
    assert not (x % 4 or y % 4 or im.width % 4 or im.height % 4)
    wide = struct.unpack('<I', dds[16:20])[0] // 4; out = bytearray(dds); b = blocks(im); w = im.width // 4 * 16
    for r in range(im.height // 4):
        at = 128 + ((y // 4 + r) * wide + x // 4) * 16; out[at:at+w] = b[r*w:(r+1)*w]
    return bytes(out)
def clear(dds, x0, y0, x1, y1): return put(dds, Image.new('RGBA', (x1 - x0, y1 - y0)), x0, y0)

def drawn(w, h, paint, S=4):
    im = Image.new('RGBA', (w * S, h * S)); d = ImageDraw.Draw(im)
    paint(d, lambda pts: [(x * S, y * S) for x, y in pts], S); return im.resize((w, h), Image.LANCZOS)
def meter(c):
    """36 x 184: a head with two chevrons, and a frame with ten steps, open where the rank rises (5..31, 36..176)"""
    a = tuple(int(v * .8) for v in c) + (255,); dim = tuple(int(v * .5) for v in c) + (255,)
    def paint(d, P, S):
        d.rectangle([S, S, 35 * S, 183 * S], outline=dim, width=S)
        d.line(P([(1, 31), (35, 31)]), fill=dim, width=S)
        for y in (9, 17): d.line(P([(9, y + 7), (18, y), (27, y + 7)]), fill=a, width=3 * S, joint='curve')
        for i in range(1, 10):
            y = 36 + 14 * i; n = 9 if i % 5 == 0 else 5
            d.line(P([(2, y), (2 + n, y)]), fill=a, width=S); d.line(P([(34 - n, y), (34, y)]), fill=a, width=S)
    return drawn(36, 184, paint)
def alarm(c):
    """68 x 68, the picture at 3, 3: the lit corner of the radar when the base is attacked"""
    dim = tuple(int(v * .45) for v in c) + (255,); a = tuple(min(255, int(v * .8) + 50) for v in c) + (255,); im = Image.new('RGBA', (68, 68)); d = ImageDraw.Draw(im)
    for box, col in (((3, 3, 66, 10), (30, 36, 46, 255)), ((59, 3, 66, 66), (30, 36, 46, 255)), ((25, 3, 65, 10), dim), ((59, 3, 66, 44), dim)): d.rectangle(box, fill=col)
    for i in range(12): d.rectangle([28 + 3 * i, 6, 29 + 3 * i, 7], fill=a)
    for i in range(13): d.rectangle([62, 6 + 3 * i, 63, 7 + 3 * i], fill=a)
    im.putpixel((66, 3), (0, 0, 0, 0)); return im
def pennant(c):
    """196 x 860: falls onto the star button at a promotion"""
    def paint(d, P, S):
        for i in range(780):
            t = i / 780; col = tuple(min(255, int(v * (.55 + .35 * t) + 60 * t)) for v in c) + (int(40 + 170 * t),)
            d.rectangle([46 * S, i * S, 150 * S, (i + 1) * S - 1], fill=col)
            for x in (22, 168): d.rectangle([x * S, i * S, (x + 6) * S, (i + 1) * S - 1], fill=col)
        end = tuple(min(255, int(v * .9) + 60) for v in c) + (210,)
        d.polygon(P([(22, 780), (28, 780), (98, 840), (168, 780), (174, 780), (98, 852)]), fill=end)
        d.polygon(P([(46, 780), (150, 780), (98, 826)]), fill=end)
        for k in range(5):
            y = 180 + 130 * k; d.polygon(P([(62, y), (98, y + 34), (134, y), (134, y + 26), (98, y + 60), (62, y + 26)]), fill=(255, 255, 255, 60 + 35 * k))
    return drawn(196, 860, paint, 2)
def panel(w, h):
    """the quit menu's window: dark, fine stripes, a grid of 40, a blue edge"""
    def paint(d, P, S):
        d.rounded_rectangle([S, S, (w - 1) * S - 1, (h - 1) * S - 1], 4 * S, fill=(13, 13, 12, 245))
        for y in range(4, h - 4, 3): d.line(P([(3, y), (w - 3, y)]), fill=(17, 17, 16, 245), width=S)
        for x in range(40, w - 10, 40): d.line(P([(x, 3), (x, h - 3)]), fill=(16, 27, 40, 245), width=S)
        for y in range(40, h - 10, 40): d.line(P([(3, y), (w - 3, y)]), fill=(16, 27, 40, 245), width=S)
        d.rounded_rectangle([S, S, (w - 1) * S - 1, (h - 1) * S - 1], 4 * S, outline=(40, 130, 255, 255), width=2 * S)
    return drawn(w, h, paint, 2)

def noise(h, w, seed):
    """a grain like brushed, worn metal: spots of several sizes, -1..1"""
    r = np.random.default_rng(seed); out = np.zeros((h, w))
    for size, part in ((1, .45), (2, .5), (4, .55), (9, .4)):
        spots = Image.fromarray(r.normal(0, 1, (h // size + 2, w // size + 2)).astype('f4'))
        out += part * np.asarray(spots.resize(((w // size + 2) * size, (h // size + 2) * size), Image.BICUBIC))[:h, :w]
    return np.clip(out / 1.2, -2, 2)

def box(a, n):
    """mean over n x n"""
    p = np.pad(a.astype('f8'), n // 2 + 1, mode='edge'); c = p.cumsum(0).cumsum(1); k = n
    return ((c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k))[:a.shape[0], :a.shape[1]]

def shifted(a, dy, dx):
    n = max(abs(dy), abs(dx)); p = np.pad(a, [(n, n), (n, n)] + [(0, 0)] * (a.ndim - 2), mode='edge')
    return p[n+dy:n+dy+a.shape[0], n+dx:n+dx+a.shape[1]]

def new_grain(im, seed, soft=(), keep=(), plates=()):
    """The metal's grain in the original is of unknown origin: it is smoothed away along the lines, and a computed one of the same
    strength is laid on. soft: rectangles with fine detail (buttons); keep: rectangles that stay; plates: drawn anew, only their shade is taken"""
    A = np.asarray(im).astype('f4'); rgb = A[..., :3]; solid = A[..., 3] > 8; light = rgb.max(2)
    limit = np.where(solid & (light > 42), np.minimum(light * .6, 62), 0)
    for x0, y0, x1, y1 in soft: limit[y0:y1, x0:x1] = np.where(solid[y0:y1, x0:x1], 14, 0)
    for x0, y0, x1, y1 in keep: limit[y0:y1, x0:x1] = 0
    g = np.where(solid, light, 0); jy = box(np.abs(shifted(box(g, 1), 1, 0) - g), 7); jx = box(np.abs(shifted(g, 0, 1) - g), 7)
    # along a line for frames, all around for plates and buttons
    across = [(0, d) for d in range(-22, 23)]; down = [(d, 0) for d in range(-22, 23)]; around = [(y, x) for y in range(-6, 7) for x in range(-6, 7)]
    def mean(steps, rounds=2):
        ref = rgb
        for _ in range(rounds):
            total = np.zeros_like(rgb); n = np.zeros(light.shape)
            for dy, dx in steps:
                q = shifted(rgb, dy, dx); ok = (np.abs(q - ref).max(2) <= limit * 1.1) & shifted(solid, dy, dx)
                total += q * ok[..., None]; n += ok
            ref = np.where(n[..., None] > 0, total / np.maximum(n, 1)[..., None], rgb)
        return ref
    H, V, P = mean(across), mean(down), mean(around)
    flat = np.maximum(jx, jy) < 6
    new = np.where(flat[..., None], P, np.where((jy >= jx)[..., None], H, V))
    new = np.where((limit > 0)[..., None], new, rgb)
    for x0, y0, x1, y1 in plates:
        y, x = np.mgrid[-1:1:(y1 - y0) * 1j, -1:1:(x1 - x0) * 1j]; m = np.stack([x * 0 + 1, x, y, x * x, y * y, x * y], -1).reshape(-1, 6)
        new[y0:y1, x0:x1] = (m @ np.linalg.lstsq(m, rgb[y0:y1, x0:x1].reshape(-1, 3), rcond=None)[0]).reshape(y1 - y0, x1 - x0, 3)
    rest = (rgb - new).mean(2); strong = np.sqrt(np.maximum(box(rest ** 2, 15), 0)); strong = np.minimum(strong * 1.5, 11) * (limit > 0)
    out = np.clip(new + (noise(*light.shape, seed) * strong)[..., None] * np.clip(new / np.maximum(new.max(2, keepdims=True), 1), 0, 1), 0, 255)
    return Image.fromarray(np.dstack([out, A[..., 3]]).round().astype('u1'))

# --- texts: "=<first line> <count>" copies lines of the player's file, "+" adds one of ours
def mark(b):
    h = 2166136261
    for c in b: h = (h ^ c) * 16777619 & 0xffffffff
    return h
def changes(base, new):
    A = base.split(b'\n'); same = {l.strip(): l for l in A}; have = set(A); where = {}; out = []; j = 0
    B = [l if l in have else same.get(l.strip(), l) for l in new.split(b'\n')]; new = b'\n'.join(B) # blanks at the ends of a line mean nothing
    for i, l in enumerate(A): where.setdefault(l, []).append(i)
    while j < len(B):
        n, at = 0, 0
        for i in where.get(B[j], []):
            k = 0
            while i + k < len(A) and j + k < len(B) and A[i+k] == B[j+k]: k += 1
            if k > n: n, at = k, i
        if n: out.append(b'=%d %d' % (at, n)); j += n
        else: out.append(b'+' + B[j]); j += 1
    d = b'COLDWAKE CHANGES %d %u\n' % (len(base), mark(base)) + b'\n'.join(out) + b'\n'
    assert apply(base, d) == new
    return d
def apply(base, d):
    A = base.split(b'\n'); out = []
    for l in d.split(b'\n')[1:-1]:
        if l[:1] == b'+': out.append(l[1:])
        else: s, n = map(int, l[1:].split()); out += A[s:s+n]
    return b'\n'.join(out)

def image(name, tex, w, h, r): return 'MappedImage %s\r\n  Texture = %s.tga\r\n  TextureWidth = %d\r\n  TextureHeight = %d\r\n  Coords = Left:%d Top:%d Right:%d Bottom:%d\r\n  Status = NONE\r\nEnd\r\n\r\n' % (name, tex, w, h, *r)

def main():
    data, art, own, game, target = sys.argv[1:]
    data, art, own = big(data), big(art), big(own); base = {**big(game + '/WindowZH.big'), **{k: v for k, v in big(game + '/INIZH.big').items() if 'mappedimages' not in k}}
    files = {}; images = own[HAND + 'sbar.ini'].decode('latin1')
    for label, c in GEN.items():
        d = own[TEX + 'sbar%s.dds' % label.lower()]; files[TEX + 'SBar%s.dds' % label] = new_dds(d, new_grain(picture(d), 1, [(296, 170, 344, 180), (332, 170, 344, 216)], [(1030, 310, 1128, 336)], [(1832, 238, 1912, 263), (1832, 276, 1912, 301)]))
        d = own[TEX + 'sbar%sp.dds' % label.lower()]; d = new_dds(d, new_grain(picture(d), 2, [(540, 612, 772, 680), (0, 836, 256, 1024), (544, 896, 940, 1024)], [], [(453, 484, 508, 527)]))
        d = clear(d, 256, 828, 488, 1016); d = clear(d, 504, 828, 544, 1016); d = clear(d, 828, 0, 1024, 860)
        m = Image.new('RGBA', (40, 188)); m.paste(meter(c), (1, 2)); d = put(d, m, 504, 828); d = put(d, alarm(c), 688, 824)
        files[TEX + 'SBar%sP.dds' % label] = put(d, pennant(c), 828, 0)
    images = re.sub(r'(?s)MappedImage SBar\w+_Logo\r?\n.*?End\s*', '', images)
    images = re.sub(r'(?s)MappedImage SBar\w+_TraySmall(Top)?\r?\n.*?End\s*', '', images)
    # the frames of the superweapon buttons at the right edge
    like = art[TEX + 'glapowerspro_2048_2048.dds']; tray = Image.new('RGBA', (512, 128))
    for i, side in enumerate(('America', 'China', 'Gla')):
        tray.paste(picture(art[TEX + side.lower() + 'powerspro_2048_2048.dds']).crop((551, 781, 670, 891)), (i * 128, 0))
        for n, h in (('TraySmall', 110), ('TraySmallTop', 92)): images += image(side + 'Pro' + n, 'SBarTrays', 512, 128, (i * 128, 0, i * 128 + 119, h))
    files[TEX + 'SBarTrays.dds'] = new_dds(like, new_grain(tray, 3))
    quit_ = Image.new('RGBA', (512, 1024)); quit_.paste(panel(480, 480), (0, 0)); quit_.paste(panel(480, 540), (0, 484))
    files[TEX + 'QuitWindowPro_1024_2048.dds'] = new_dds(like, quit_)
    files[TEX + 'ControlButtonsPro_512_512.dds'] = clear(art[TEX + 'controlbuttonspro_512_512.dds'], 0, 0, 256, 28)
    b = picture(files[TEX + 'ControlButtonsPro_512_512.dds']); b.paste((0, 0, 0, 0), (0, 28, 256, 30)); files[TEX + 'ControlButtonsPro_512_512.dds'] = put(files[TEX + 'ControlButtonsPro_512_512.dds'], b.crop((0, 28, 256, 32)), 0, 28)
    for n in ('DiplomacyWindowPro_2048_1024.dds', 'DisconnectWindowPro_2048_2048.dds', 'HelpboxPro_1024_256.dds', 'ObsCommandBarPro_4096_1024.dds', 'ObsPlayerWindowPro_1024_512.dds', 'BlankTexture_16.tga'):
        files[TEX + n] = art[TEX + n.lower()]
    for n in ('ObsCommandBarPro_4096_1024.dds', 'ObsPlayerWindowPro_1024_512.dds'): files[TEX + n] = new_dds(files[TEX + n], new_grain(picture(files[TEX + n]), 4))
    for n in ('ControlButtonsPro', 'DiplomacyWindowPro', 'DisconnectWindowPro', 'HelpboxPro', 'ObsCommandBarPro', 'ObsPlayerWindowPro', 'QuitWindowPro', 'BlankTexture'):
        images += data[HAND + n.lower() + '.ini'].decode('latin1').rstrip() + '\r\n\r\n'
    images = re.sub(r'(?s)MappedImage SSObserver\w+.*?End\s*', '', images)
    files['Data\\INI\\MappedImages\\HandCreated\\SBar.ini'] = images.encode('latin1')

    # the scheme: the Boss General has China's bar, the observer borrows from the USA, the emblems are the game's
    scheme = own['data\\ini\\controlbarscheme.ini'].decode('latin1')
    parts = re.split(r'(?m)^(?=ControlBarScheme )', scheme); china = next(p for p in parts if p.startswith('ControlBarScheme China8x6'))
    for i, p in enumerate(parts):
        if p.startswith('ControlBarScheme ChinaBossGeneral8x6'):
            p = china.replace('ControlBarScheme China8x6', 'ControlBarScheme ChinaBossGeneral8x6'); p, n = re.subn(r'(?m)^(\s*Side )China\b', r'\1Boss', p); assert n == 1
        p = re.sub(r'\bAmericaPro(?=[A-Z])', 'SBarUSA_', p)
        side = re.search(r'(?m)^\s*Side (\S+)', p)
        if side: p, n = re.subn(r'(RightHUDImage )\S+', r'\1' + ('SNFactionLogo144_China' if re.match('China|Boss', side[1]) else 'SUFactionLogo144_GLA' if side[1].startswith('GLA') else 'SAFactionLogo144_US'), p); assert n == 1, side
        parts[i] = p
    texts = {'Data\\INI\\ControlBarScheme.ini': ''.join(parts).encode('latin1'), 'Data\\INI\\InGameUI.ini': data['data\\ini\\ingameui.ini']}
    for n, d in {**data, 'window\\controlbar.wnd': own['window\\controlbar.wnd']}.items():
        if n.startswith('window\\'): texts[n] = d
    # the game's title on the quit menus, from the player's own pictures
    title = '''  CHILD
  WINDOW
    WINDOWTYPE = USER;
    SCREENRECT = UPPERLEFT: 780 240,
                 BOTTOMRIGHT: 1140 358,
                 CREATIONRESOLUTION: 1920 1080;
    NAME = "%s:";
    STATUS = ENABLED+IMAGE;
    STYLE = USER;
    SYSTEMCALLBACK = "[None]";
    INPUTCALLBACK = "[None]";
    TOOLTIPCALLBACK = "[None]";
    DRAWCALLBACK = "[None]";
    FONT = NAME: "Arial", SIZE: 10, BOLD: 0;
    HEADERTEMPLATE = "[None]";
    TOOLTIPDELAY = -1;
    TEXTCOLOR = ENABLED:  255 255 255 0, ENABLEDBORDER:  255 255 255 0,
                DISABLED: 255 255 255 0, DISABLEDBORDER: 255 255 255 0,
                HILITE:   255 255 255 0, HILITEBORDER:   255 255 255 0;
'''
    for n in ('quitmenu', 'quitnosave'):
        w = texts['window\\menus\\' + n + '.wnd'].decode('latin1'); assert '  CHILD\r\n' in w
        rows = lambda key, first: '    %s = %s,\r\n%s;\r\n' % (key, first, ',\r\n'.join(['      IMAGE: NoImage, COLOR: 255 255 255 0, BORDERCOLOR: 255 255 255 0'] * 8))
        blank = 'IMAGE: NoImage, COLOR: 255 255 255 0, BORDERCOLOR: 255 255 255 0'
        t = title.replace('\n', '\r\n') % ('QuitMenu.wnd' if n == 'quitmenu' else 'QuitNoSave.wnd') + rows('ENABLEDDRAWDATA', blank.replace('NoImage', 'GeneralsLogo')) + rows('DISABLEDDRAWDATA', blank) + rows('HILITEDRAWDATA', blank.replace('NoImage', 'GeneralsLogo')) + '  END\r\n'
        texts['window\\menus\\' + n + '.wnd'] = w.replace('  CHILD\r\n', t + '  CHILD\r\n', 1).encode('latin1')
    for n, d in texts.items(): files[n] = changes(base[n.lower()], d)

    # every picture that the windows and the scheme name must exist, here or in the game
    have = set(re.findall(r'MappedImage (\S+)', images)); assert len(have) == len(re.findall(r'MappedImage (\S+)', images))
    named = {x for t in texts.values() for x in re.findall(r'\b(?:SBar\w+|\w*Pro(?=[A-Z])\w+|BlankTexture)\b', re.sub(r'(?m);.*$|NAME = "[^"]*"', '', t.decode('latin1')) if t is texts['Data\\INI\\ControlBarScheme.ini'] else ' '.join(re.findall(r'IMAGE: (\S+),', t.decode('latin1'))))}
    assert not named - have, named - have
    write_big(target, files); back = big(target); assert {k.lower(): v for k, v in files.items()} == back
    print(len(files), 'files', sum(map(len, files.values())), 'bytes; texts', sum(len(files[n]) for n in texts), 'bytes; unused pictures', sorted(have - named)[:12])
main()
