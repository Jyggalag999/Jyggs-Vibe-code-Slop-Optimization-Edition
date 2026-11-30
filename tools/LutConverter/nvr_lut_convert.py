"""
NVR LUT Converter (NVR Unofficial Jyggs Vibecoded Slop, Shaders.Lut).

Drop a file on the exe (or pass paths). For each one it writes <name>_nvr.dds next to it: a 32x32x32 volume LUT
for Data\\Textures\\Effects\\LUT. What it does depends on the file:

  .cube                     Adobe / Resolve / Photoshop 3-D LUT: converted as is (resampled to 32 if needed).
  strip PNG (W = H * H)     ReShade / Unreal LUT strip (e.g. 1024x32, 4096x64): converted as is.
  HALD image (square)       HALD CLUT (e.g. 512x512 = level 8): converted as is.
  any other image           Reference picture: the converter builds a LUT that moves the game's usual colors toward
                            the picture's colors (overall color cast, saturation, shadow and highlight tints).
                            Brightness and contrast are left to NVR's tonemapping. Night pictures are matched
                            against night game colors, day against day.

It also writes a mod-ready folder <name>_NVR_LUT next to the input (install it like any mod):
  Textures\\Effects\\LUT\\<name>_nvr.dds
  Config\\Cartographer\\NVRPresets\\LUT_<name>.ini     sets [Shaders.Lut.Main] File / Strength
  KEYWORDS\\LUT_<name>.ini                            only with --for: the cells / worldspaces that use it
With --attach Preset the preset is named <Preset>+LUT_<name>.ini: it loads automatically wherever <Preset> is used
(e.g. --attach MojaveExt), without editing that mod's files. Players turn the Lut effect on once.

Options (command line only; dropping files uses the defaults):
  --amount 0..1     strength of a reference match (default 0.75)
  --game IMG        match from this game screenshot instead of the built-in game colors
  --size N          LUT size (default 32)
  --out DIR         write here instead of next to the input
  --preview IMG     also write <name>_nvr_preview.jpg: IMG before | after
  --attach PRESET   name the preset <PRESET>+LUT_<name> so it follows that existing preset
  --for "ID1, ID2"  cell / worldspace editor IDs that get the LUT (writes a KEYWORDS file)
  --strength 0..1   Strength written to the preset (default 1)
  --nomod           only write the .dds, no mod folder
"""
import argparse
import os
import struct
import sys
import traceback

import numpy as np
from PIL import Image

SIZE = 32

# Typical NVR game colors (Lab: chroma mean a/b, chroma spread a/b, shadow and highlight tint offsets a/b), measured
# from in-game screenshots of the A Blue Moon 2.0 list with `--measure DIR`. The HUD area is cropped out.
BASELINE = {  # 2026-11-25: 18 day and 85 night screenshots
    'day':   {'mean': [8.4, 8.2], 'std': [5.9, 8.9], 'shadow': [-3.9, -3.8], 'highlight': [2.4, 2.3]},
    'night': {'mean': [3.2, 6.5], 'std': [5.6, 8.6], 'shadow': [-1.6, -4.8], 'highlight': [1.7, 6.3]},
}
NIGHT_L = 22.0  # reference pictures with a median Lab L below this are treated as night


# ------------------------------------------------------------------ color

def to_lin(x):
    return np.power(np.clip(x, 0, None), 2.2)


def to_gam(x):
    return np.power(np.clip(x, 0, None), 1 / 2.2)


def rgb_to_lab(x):
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]], np.float32)
    xyz = to_lin(x) @ M.T / np.array([0.9505, 1.0, 1.089], np.float32)
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


def lab_to_rgb(lab):
    fy = (lab[..., 0] + 16) / 116
    f = np.stack([fy + lab[..., 1] / 500, fy, fy - lab[..., 2] / 200], -1)
    xyz = np.where(f ** 3 > 0.008856, f ** 3, (f - 16 / 116) / 7.787) * np.array([0.9505, 1.0, 1.089], np.float32)
    Mi = np.array([[3.2406, -1.5372, -0.4986], [-0.9689, 1.8758, 0.0415], [0.0557, -0.2040, 1.0570]], np.float32)
    return to_gam(np.clip(xyz @ Mi.T, 0, None))


def identity(n):
    v = np.linspace(0.0, 1.0, n, dtype=np.float32)
    b, g, r = np.meshgrid(v, v, v, indexing='ij')
    return np.stack([r, g, b], -1)  # [b, g, r, 3]


def resample(lut, n):
    """Trilinear resample of a [b, g, r, 3] LUT to n^3."""
    if lut.shape[0] == n:
        return lut
    return apply_lut(identity(n), lut)


def apply_lut(img, lut):
    n = lut.shape[0]
    p = np.clip(img, 0, 1) * (n - 1)
    i0 = np.floor(p).astype(np.int32)
    i1 = np.minimum(i0 + 1, n - 1)
    f = p - i0
    r0, g0, b0, r1, g1, b1 = i0[..., 0], i0[..., 1], i0[..., 2], i1[..., 0], i1[..., 1], i1[..., 2]
    fr, fg, fb = f[..., 0:1], f[..., 1:2], f[..., 2:3]
    c = lambda b, g, r: lut[b, g, r]
    c0 = (c(b0, g0, r0) * (1 - fr) + c(b0, g0, r1) * fr) * (1 - fg) + (c(b0, g1, r0) * (1 - fr) + c(b0, g1, r1) * fr) * fg
    c1 = (c(b1, g0, r0) * (1 - fr) + c(b1, g0, r1) * fr) * (1 - fg) + (c(b1, g1, r0) * (1 - fr) + c(b1, g1, r1) * fr) * fg
    return c0 * (1 - fb) + c1 * fb


# ------------------------------------------------------------------ io

def write_dds(path, lut):
    n = lut.shape[0]
    header = struct.pack('<4s7I44x', b'DDS ', 124, 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x800000, n, n, n * 4, n, 0)
    header += struct.pack('<8I', 32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    header += struct.pack('<4I4x', 0x8 | 0x1000, 0x200000, 0, 0)
    rgb = np.clip(np.round(lut * 255.0), 0, 255).astype(np.uint8)
    bgra = np.empty(rgb.shape[:3] + (4,), np.uint8)
    bgra[..., 0], bgra[..., 1], bgra[..., 2], bgra[..., 3] = rgb[..., 2], rgb[..., 1], rgb[..., 0], 255
    with open(path, 'wb') as f:
        f.write(header + bgra.tobytes())


def read_cube(path):
    size, dmin, dmax, vals = None, np.zeros(3, np.float32), np.ones(3, np.float32), []
    for line in open(path, 'r', encoding='utf-8', errors='replace'):
        t = line.strip()
        if not t or t.startswith('#'):
            continue
        u = t.upper()
        if u.startswith('LUT_3D_SIZE'):
            size = int(t.split()[1])
        elif u.startswith('LUT_1D_SIZE'):
            raise ValueError('1-D .cube LUTs are not supported (needs a 3-D LUT)')
        elif u.startswith('DOMAIN_MIN'):
            dmin = np.array([float(v) for v in t.split()[1:4]], np.float32)
        elif u.startswith('DOMAIN_MAX'):
            dmax = np.array([float(v) for v in t.split()[1:4]], np.float32)
        elif u.startswith('TITLE') or u.startswith('LUT_'):
            continue
        else:
            parts = t.split()
            if len(parts) >= 3:
                try:
                    vals.append([float(parts[0]), float(parts[1]), float(parts[2])])
                except ValueError:
                    pass
    if not size or len(vals) < size ** 3:
        raise ValueError('not a valid 3-D .cube file (size %s, %d values)' % (size, len(vals)))
    # .cube order: red changes fastest, then green, then blue -> [b, g, r, 3]
    lut = np.array(vals[:size ** 3], np.float32).reshape(size, size, size, 3)
    lut = (lut - dmin) / np.maximum(dmax - dmin, 1e-6)
    if np.any(dmin != 0) or np.any(dmax != 1):
        print('  note: input domain %s..%s rescaled to 0..1' % (dmin, dmax))
    return np.clip(lut, 0, 1)


def load_rgb(path, max_w=None):
    im = Image.open(path)
    im = im.convert('RGB')
    if max_w and im.width > max_w:
        im = im.resize((max_w, max(1, round(im.height * max_w / im.width))), Image.LANCZOS)
    return np.asarray(im, np.float32) / 255.0


def image_kind(im):
    w, h = im.size
    if h >= 8 and w == h * h:
        return 'strip'
    if w == h:
        level = round(w ** (1 / 3))
        if level ** 3 == w and level >= 4:
            return 'hald'
    return 'picture'


def read_strip(img):
    n = img.shape[0]
    return np.stack([img[:, b * n:(b + 1) * n] for b in range(n)], 0)  # [b, g(row), r(col), 3]


def read_hald(img):
    level = round(img.shape[0] ** (1 / 3))
    n = level * level
    return img.reshape(-1, 3).reshape(n, n, n, 3)  # index = r + g*n + b*n*n


# ------------------------------------------------------------------ reference match

def color_stats(img):
    """Chroma statistics in Lab, ignoring near-black and near-white pixels."""
    lab = rgb_to_lab(img.reshape(-1, 3))
    L = lab[:, 0]
    keep = (L > 3) & (L < 97)
    if keep.sum() < 100:
        keep = np.ones_like(L, bool)
    lab = lab[keep]
    L = lab[:, 0]
    ab = lab[:, 1:]
    mean = ab.mean(0)
    lo, hi = np.percentile(L, 30), np.percentile(L, 70)
    sh = ab[L <= lo].mean(0) - mean if (L <= lo).any() else np.zeros(2)
    hl = ab[L >= hi].mean(0) - mean if (L >= hi).any() else np.zeros(2)
    return {'mean': mean, 'std': ab.std(0) + 1e-3, 'shadow': sh, 'highlight': hl, 'median_L': float(np.median(L))}


def match_lut(n, ref, game, amount):
    base = identity(n)
    lab = rgb_to_lab(base)
    L, ab = lab[..., 0:1], lab[..., 1:]
    gm, gs = np.array(game['mean'], np.float32), np.array(game['std'], np.float32)
    rm, rs = np.array(ref['mean'], np.float32), np.array(ref['std'], np.float32)
    k = np.clip(rs / gs, 0.6, 1.6)                      # saturation / spread
    shift = np.clip(rm - gm, -20, 20)                   # overall color cast
    out = (ab - gm) * k + gm + shift
    w = np.clip((L - 20) / 50, 0, 1)
    w = w * w * (3 - 2 * w)                             # 0 in shadows, 1 in highlights
    sh = np.clip(np.array(ref['shadow']) - np.array(game['shadow']), -15, 15)
    hl = np.clip(np.array(ref['highlight']) - np.array(game['highlight']), -15, 15)
    out = out + sh * (1 - w) + hl * w
    graded = lab_to_rgb(np.concatenate([L, out], -1))
    return np.clip(base + (graded - base) * amount, 0, 1)


# ------------------------------------------------------------------ main

def convert(path, args):
    name = os.path.splitext(os.path.basename(path))[0]
    out_dir = args.out or os.path.dirname(os.path.abspath(path))
    ext = os.path.splitext(path)[1].lower()
    if ext == '.cube':
        lut = read_cube(path)
        what = '.cube LUT (%d^3)' % lut.shape[0]
    else:
        with Image.open(path) as im:
            kind = image_kind(im)
        img = load_rgb(path)
        if kind == 'strip':
            lut, what = read_strip(img), 'LUT strip (%d^3)' % img.shape[0]
        elif kind == 'hald':
            lut = read_hald(img)
            what = 'HALD CLUT (%d^3)' % lut.shape[0]
        else:
            ref = color_stats(load_rgb(path, 640))
            if args.game:
                game = color_stats(load_rgb(args.game, 640))
                src = 'your screenshot'
            else:
                key = 'night' if ref['median_L'] < NIGHT_L else 'day'
                game, src = BASELINE[key], 'typical %s game colors' % key
            lut = match_lut(args.size, ref, game, args.amount)
            what = 'reference picture, matched from %s, amount %.2f' % (src, args.amount)
    lut = resample(lut.astype(np.float32), args.size)
    os.makedirs(out_dir, exist_ok=True)
    dds = os.path.join(out_dir, name + '_nvr.dds')
    write_dds(dds, lut)
    print('%s -> %s  [%s]' % (os.path.basename(path), dds, what))
    if not args.nomod:
        write_mod(dds, name, args)
    if args.preview:
        img = load_rgb(args.preview, 1280)
        both = np.concatenate([img, np.ones((img.shape[0], 8, 3), np.float32), apply_lut(img, lut)], 1)
        p = os.path.join(out_dir, name + '_nvr_preview.jpg')
        Image.fromarray(np.clip(np.round(both * 255), 0, 255).astype(np.uint8)).save(p, quality=90)
        print('  preview', p)


def write_mod(lut_path, name, args):
    """Mod-ready folder: the LUT, its Cartographer preset and (with --for) a KEYWORDS file."""
    root = os.path.join(args.out or os.path.dirname(os.path.abspath(lut_path)), name + '_NVR_LUT')
    tex = os.path.join(root, 'Textures', 'Effects', 'LUT')
    presets = os.path.join(root, 'Config', 'Cartographer', 'NVRPresets')
    os.makedirs(tex, exist_ok=True)
    os.makedirs(presets, exist_ok=True)
    dds_name = os.path.basename(lut_path)
    with open(lut_path, 'rb') as src, open(os.path.join(tex, dds_name), 'wb') as dst:
        dst.write(src.read())
    preset = (args.attach + '+' if args.attach else '') + 'LUT_' + name
    lines = lambda *rows: ''.join(r + '\r\n' for r in rows)
    with open(os.path.join(presets, preset + '.ini'), 'w', newline='') as f:
        f.write(lines('[Shaders.Lut.Main]', 'File=' + dds_name, 'Strength=%g' % args.strength))
    ids = [i.strip() for i in (args.for_ids or '').split(',') if i.strip()]
    if ids:
        kw = os.path.join(root, 'KEYWORDS')
        os.makedirs(kw, exist_ok=True)
        with open(os.path.join(kw, 'LUT_' + name + '.ini'), 'w', newline='') as f:
            f.write(lines('; NVR LUT %s: these cells / worldspaces get the preset %s' % (name, preset), '[1]', preset + '=' + ', '.join(ids)))
    if args.attach:
        how = 'The preset %s.ini loads automatically wherever the preset %s is used.' % (preset, args.attach)
    elif ids:
        how = 'Used in: %s (KEYWORDS file LUT_%s.ini).' % (', '.join(ids), name)
    else:
        how = 'Give locations the keyword %s in a KEYWORDS file to use it there.' % preset
    with open(os.path.join(root, 'README.txt'), 'w', newline='') as f:
        f.write(lines('NVR LUT "%s" (made with NVR LUT Converter)' % name, '',
                      'Needs NVR Unofficial Jyggs Vibecoded Slop with Locations on and the Lut effect turned on (menu, Lut page).',
                      how, 'To use it everywhere instead, pick %s on the Lut page.' % dds_name))
    print('  mod folder', root, '(preset %s)' % preset)


def measure(folder):
    """Developer tool: print BASELINE values from a folder of in-game screenshots (HUD area cropped)."""
    groups = {'day': [], 'night': []}
    for f in sorted(os.listdir(folder)):
        if not f.lower().endswith(('.png', '.jpg', '.jpeg', '.bmp')):
            continue
        img = load_rgb(os.path.join(folder, f), 400)
        h, w = img.shape[:2]
        s = color_stats(img[int(h * 0.12):int(h * 0.85), int(w * 0.05):int(w * 0.8)])
        groups['night' if s['median_L'] < NIGHT_L else 'day'].append(s)
    for key, items in groups.items():
        if not items:
            continue
        avg = lambda k: [round(float(v), 1) for v in np.mean([np.array(i[k]) for i in items], 0)]
        print("'%s': {'mean': %s, 'std': %s, 'shadow': %s, 'highlight': %s},  # %d shots" % (
            key, avg('mean'), avg('std'), avg('shadow'), avg('highlight'), len(items)))


def pause(message):
    try:
        input(message)
    except (EOFError, KeyboardInterrupt):
        pass


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('files', nargs='*')
    ap.add_argument('--amount', type=float, default=0.75)
    ap.add_argument('--game')
    ap.add_argument('--size', type=int, default=SIZE)
    ap.add_argument('--out')
    ap.add_argument('--preview')
    ap.add_argument('--attach')
    ap.add_argument('--for', dest='for_ids')
    ap.add_argument('--strength', type=float, default=1.0)
    ap.add_argument('--nomod', action='store_true')
    ap.add_argument('--measure', help=argparse.SUPPRESS)
    args = ap.parse_args()
    if args.measure:
        measure(args.measure)
        return 0
    if not args.files:
        print(__doc__)
        pause('Drop files onto this exe to convert them. Press Enter to close.')
        return 0
    bad = 0
    for path in args.files:
        try:
            convert(path, args)
        except Exception as e:
            bad += 1
            print('%s: FAILED: %s' % (os.path.basename(path), e))
            if os.environ.get('NVR_LUT_DEBUG'):
                traceback.print_exc()
    if getattr(sys, 'frozen', False):  # double-clicked / drag-and-drop: keep the window open
        pause('\nDone (%d ok, %d failed). Copy the _nvr.dds files to Data\\Textures\\Effects\\LUT. Press Enter to close.' % (len(args.files) - bad, bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
