#!/usr/bin/env python
"""Cut real lightning photos into bolt masks and pack them into the Lightning effect's atlas.

Run (photos are untrusted data, so use -I; numpy/scipy come from the user site dir added below):
    python -I make_bolts.py cut   <src_dir>             cut-outs + contact sheet (work\\cuts\\, work\\sheet_*.png)
    python -I make_bolts.py credits <src_dir> [ids ...]      (the THIRD-PARTY-NOTICES lines for those cut-outs)
    python -I make_bolts.py tex <src_dir> <out_dir> ids ...   one 2048x4096 DXT1 per bolt (Real-ESRGAN upscaled crops, original photos in <src_dir>\\orig\\ when present)
    python -I make_bolts.py field <src_dir> <out_dir> [--sheet=x.png] ids ...   distance field + brightness DXT5 per bolt from work\\tex\\cell_NN.npy (1024x2048)
    python -I make_bolts.py rb <png_dir> <out_dir> NN:kind ...   Resource Boy PNGs (white on transparent) -> field DXT5 + BoltTextures.toml (sharp, no upscaling)
    python -I make_bolts.py atlas <src_dir> <out_dir> [ids ...]   (the older single 4096 atlas)
        ids = the cut-out numbers to keep (default: every cut-out). Writes <out_dir>\\Bolts.dds (4096x4096 DXT1, 6 mips)
        and <out_dir>\\Bolts.toml's [Atlas] / [Bolt.NN] tables (appended to the kind tables that file already has).
  <src_dir>  folder with raw\\NN.jpg (the photos), list.json (title / licence / author / Commons page per photo, same index)
             and crops.csv.  Keep it OUT of git (like _thunder_src).

crops.csv, one cut-out per line:   photo, x0, y0, x1, y1, kind
  photo   the NN of raw\\NN.jpg;  x0..y1  the crop box as fractions of the photo (0..1), above the horizon;
  kind    single | branched | forked | multi | c2c   (c2c = sideways, cloud to cloud: landscape cell)

Per cut-out: crop + fit into the cell's inner box (cell minus a 32 px black gutter) -> grey -> subtract a wide blur
(sigma 18) so only thin bright channels survive -> crush the rest to black -> drop specks and clouds' blobs ->
feather the border -> trace the brightest channel (dynamic programming, top to ground) to 16 points.
The colour comes from the shader (strike colour + white core); the atlas is a white-on-black mask.
"""
import sys, os, site, subprocess, json, csv, struct
for p in [site.getusersitepackages()] + [os.path.join(os.environ.get('APPDATA', ''), 'Python', d, 'site-packages')
                                          for d in ('Python313', 'Python37')]:
    if os.path.isdir(p) and p not in sys.path:
        sys.path.append(p)
import numpy as np
from scipy import ndimage as ndi

ATLAS = 4096
GUTTER = 32
CELL = {'p': (512, 1024), 'l': (1024, 512)}      # (w, h): portrait for everything but cloud to cloud
SIGMA = 18.0
MIPS = 6


def ffmpeg_gray(path, box, inner):
    """Crop (fractions), fit into the inner box (w, h), return a float32 array 0..255 and the scaled size."""
    x0, y0, x1, y1 = box
    vf = ("crop=iw*%f:ih*%f:iw*%f:ih*%f,scale=%d:%d:force_original_aspect_ratio=decrease:flags=lanczos,format=gray"
          % (x1 - x0, y1 - y0, x0, y0, inner[0], inner[1]))
    # the scaled size is only known after the run: ask ffprobe through a second invocation of the same filter
    probe = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-vf', vf, '-frames:v', '1', '-f', 'image2pipe',
                            '-vcodec', 'png', '-'], stdout=subprocess.PIPE, check=True).stdout
    # png header: width, height at bytes 16..24
    w, h = struct.unpack('>II', probe[16:24])
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-vf', vf, '-frames:v', '1', '-f', 'rawvideo',
                          '-pix_fmt', 'gray', '-'], stdout=subprocess.PIPE, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(h, w).astype(np.float32)


def cut_one(path, box, kind):
    cw, ch = CELL['l' if kind == 'c2c' else 'p']
    inner = (cw - 2 * GUTTER, ch - 2 * GUTTER)
    g = ffmpeg_gray(path, box, inner)
    return mask_cell(g, kind, (cw, ch), GUTTER, 1.0)


def mask_cell(g, kind, cell_size, gutter, k):
    """Grey picture (already fitted to the inner box) -> white-on-black bolt mask placed in a cell of cell_size (w, h).
    k = how much bigger than the atlas cell this is (scales the blur, the speck limits and the feather)."""
    cw, ch = cell_size
    inner = (cw - 2 * gutter, ch - 2 * gutter)
    h, w = g.shape
    # high-pass (thin channels only) and crush
    if k > 1.5:     # the wide blur on a reduced copy (a sigma of 75 px at full size takes minutes)
        f = int(k)
        small = ndi.zoom(g, 1.0 / f, order=1)
        blur = ndi.zoom(ndi.gaussian_filter(small, SIGMA * k / f), (h / small.shape[0], w / small.shape[1]), order=1)
    else:
        blur = ndi.gaussian_filter(g, SIGMA * k)
    hp = g - blur
    m = np.clip((hp - 8.0) * 4.0, 0, 255)
    # drop specks (stars, grain, lamps): keep connected pieces that span at least 7% of the box's long side
    lab, n = ndi.label(m > 40, structure=np.ones((3, 3)))
    if n:
        sl = ndi.find_objects(lab)
        keep = np.zeros(n + 1, bool)
        need = 0.07 * max(inner)
        for i, s in enumerate(sl, 1):
            span = max(s[0].stop - s[0].start, s[1].stop - s[1].start)
            area = (lab[s] == i).sum()
            hh, ww = s[0].stop - s[0].start, s[1].stop - s[1].start
            flat = (ww > 3 * hh and hh < 14 * k) or (hh > 3 * ww and ww < 14 * k and kind == 'c2c')   # cloud edges, horizon lines
            if span >= need and area >= 30 * k * k and not flat:
                keep[i] = True
        m = np.where(keep[lab], m, 0.0)
    # feather the border of the fitted picture so no crop edge shows
    f = 18 * k
    ramp_y = np.clip(np.minimum(np.arange(h), h - 1 - np.arange(h)) / f, 0, 1)[:, None]
    ramp_x = np.clip(np.minimum(np.arange(w), w - 1 - np.arange(w)) / f, 0, 1)[None, :]
    m = m * ramp_y * ramp_x
    # normalise: the 99.7th percentile of the lit pixels becomes full white
    lit = m[m > 20]
    if lit.size < 50:
        return None
    m = np.clip(m / max(np.percentile(lit, 99.7), 1.0) * 255.0, 0, 255)
    # place into the cell: portrait bolts sit on the top-centre, sideways ones on the left-centre of the inner box
    cell = np.zeros((ch, cw), np.float32)
    ox = gutter + (inner[0] - w) // 2
    oy = gutter if kind != 'c2c' else gutter + (inner[1] - h) // 2
    cell[oy:oy + h, ox:ox + w] = m
    return cell


def trace(cell, kind):
    """Brightest connected channel top to ground (left to right for c2c): 16 points (x, y) in cell pixels + extents."""
    a = ndi.gaussian_filter(cell, 1.5)
    if kind == 'c2c':
        a = a.T
    H, W = a.shape
    rows = np.where(a.max(axis=1) > 60)[0]
    if rows.size < 8:
        return None
    r0, r1 = int(rows[0]), int(rows[-1])
    S = 4
    score = np.full((H, W), -1e9, np.float32)
    back = np.zeros((H, W), np.int8)
    score[r0] = a[r0]
    for y in range(r0 + 1, r1 + 1):
        best = np.full(W, -1e9, np.float32)
        arg = np.zeros(W, np.int8)
        for d in range(-S, S + 1):
            sh = np.full(W, -1e9, np.float32)
            if d < 0: sh[-d:] = score[y - 1][:W + d]
            elif d > 0: sh[:W - d] = score[y - 1][d:]
            else: sh = score[y - 1].copy()
            sh = sh - 3.0 * abs(d)
            better = sh > best
            best = np.where(better, sh, best)
            arg = np.where(better, d, arg)
        score[y] = best + a[y]
        back[y] = arg
    x = int(np.argmax(score[r1]))
    path = [(x, r1)]
    for y in range(r1, r0, -1):
        x = x + int(back[y, x])
        x = min(max(x, 0), W - 1)
        path.append((x, y - 1))
    path.reverse()                                                  # top -> ground
    idx = np.linspace(0, len(path) - 1, 16).round().astype(int)
    pts = [path[i] for i in idx]
    if kind == 'c2c':
        pts = [(y, x) for (x, y) in pts]
    # extents of the bolt: the traced path's first and last point decide where it hangs from and lands
    return pts


def read_rows(src):
    rows = []
    with open(os.path.join(src, 'crops.csv'), newline='') as fh:
        for r in csv.reader(fh):
            if not r or r[0].strip().startswith('#'):
                continue
            rows.append((int(r[0]), [float(v) for v in r[1:5]], r[5].strip()))
    return rows


def sheet(src, cuts, name):
    sheet_part(src, [c for c in cuts if c[1] != 'c2c'], name, 16, 8, 240, 480)
    sheet_part(src, [c for c in cuts if c[1] == 'c2c'], name + '_c2c', 8, 2, 960, 480)


def sheet_part(src, cuts, name, per_sheet, cols, tw, th):
    for s0 in range(0, len(cuts), per_sheet):
        part = cuts[s0:s0 + per_sheet]
        rows = (len(part) + cols - 1) // cols
        img = np.zeros((rows * th, cols * tw), np.uint8)
        labels = []
        for k, (num, kind, cell) in enumerate(part):
            c = cell.astype(np.uint8)
            small = np.asarray(ndi.zoom(c.astype(np.float32), ((th / c.shape[0]) if kind != 'c2c' else (tw / c.shape[1]),) * 2, order=1))
            sh, sw = small.shape
            ry, rx = (k // cols) * th, (k % cols) * tw
            img[ry:ry + sh, rx:rx + sw] = np.clip(small * 1.6, 0, 255).astype(np.uint8)
            img[ry, rx:rx + tw] = 60; img[ry:ry + th, rx] = 60
            labels.append((num, kind, rx + 6, ry + 4))
        raw = os.path.join(src, 'work', 'sheet_tmp.raw')
        img.tofile(raw)
        dt = ",".join("drawtext=fontfile='C\\:/Windows/Fonts/arialbd.ttf':text='%d %s':x=%d:y=%d:fontsize=30:fontcolor=yellow:box=1:boxcolor=black@0.7"
                      % (n, k, x, y) for (n, k, x, y) in labels)
        out = os.path.join(src, 'work', '%s_%02d.png' % (name, s0 // per_sheet + 1))
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'gray', '-s', '%dx%d' % (cols * tw, rows * th),
                        '-i', raw, '-vf', dt, '-frames:v', '1', out], check=True)
        os.remove(raw)
        print('wrote', out)


def cmd_cut(src):
    os.makedirs(os.path.join(src, 'work', 'cuts'), exist_ok=True)
    cuts = []
    for num, (photo, box, kind) in enumerate(read_rows(src), 1):
        path = os.path.join(src, 'raw', '%02d.jpg' % photo)
        cell = cut_one(path, box, kind)
        if cell is None:
            print('cut %d (photo %d): nothing survived, dropped' % (num, photo)); continue
        pts = trace(cell, kind)
        np.save(os.path.join(src, 'work', 'cuts', '%02d.npy' % num), cell)
        json.dump({'photo': photo, 'kind': kind, 'pts': pts}, open(os.path.join(src, 'work', 'cuts', '%02d.json' % num), 'w'))
        cuts.append((num, kind, cell))
        print('cut %d (photo %d, %s)' % (num, photo, kind))
    sheet(src, cuts, 'sheet')


# ---- DXT1 (greyscale mask) ----
def to565(v):
    r = np.rint(v * 31.0 / 255.0).astype(np.uint16)
    g = np.rint(v * 63.0 / 255.0).astype(np.uint16)
    return (r << 11) | (g << 5) | r


def dxt1(level):
    h, w = level.shape
    b = level.reshape(h // 4, 4, w // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
    hi = b.max(axis=1); lo = b.min(axis=1)
    c0 = to565(hi); c1 = to565(lo)
    flat = c0 == c1
    # four-colour mode needs c0 > c1; a flat block can use either (all index 0)
    span = np.maximum(hi - lo, 1e-3)
    t = np.clip((b - lo[:, None]) / span[:, None], 0, 1)              # 0 = lo, 1 = hi
    q = np.rint(t * 3.0).astype(np.uint32)                            # 0 lo, 1, 2, 3 hi
    # palette order for c0 > c1: 0 = c0 (hi), 1 = c1 (lo), 2 = 2/3 hi + 1/3 lo, 3 = 1/3 hi + 2/3 lo
    lut = np.array([1, 3, 2, 0], np.uint32)
    idx = lut[q]
    idx[flat] = 0
    bits = np.zeros(len(b), np.uint32)
    for i in range(16):
        bits |= idx[:, i] << (2 * i)
    out = np.empty((len(b), 3), np.uint32)
    out = np.zeros(len(b), dtype=[('c0', '<u2'), ('c1', '<u2'), ('bits', '<u4')])
    out['c0'] = c0; out['c1'] = c1; out['bits'] = bits
    return out.tobytes()


def write_dds(path, img, mips_count=None):
    mips_count = mips_count or MIPS
    mips = [img]
    for _ in range(mips_count - 1):
        p = mips[-1]
        mips.append(p.reshape(p.shape[0] // 2, 2, p.shape[1] // 2, 2).mean(axis=(1, 3)))
    hdr = bytearray(128)
    struct.pack_into('<4s', hdr, 0, b'DDS ')
    # size, flags (CAPS|HEIGHT|WIDTH|PIXELFORMAT|MIPMAPCOUNT|LINEARSIZE), h, w, linear size, depth, mips
    struct.pack_into('<7I', hdr, 4, 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, img.shape[0], img.shape[1],
                     (img.shape[0] // 4) * (img.shape[1] // 4) * 8, 0, mips_count)
    struct.pack_into('<8I', hdr, 76, 32, 0x4, 0x31545844, 0, 0, 0, 0, 0)              # pixel format: FourCC 'DXT1'
    struct.pack_into('<5I', hdr, 108, 0x1000 | 0x8 | 0x400000, 0, 0, 0, 0)             # caps: TEXTURE | COMPLEX | MIPMAP
    with open(path, 'wb') as fh:
        fh.write(bytes(hdr))
        for m in mips:
            fh.write(dxt1(m))


def pack(items):
    """Shelf packing: portrait cells on 1024 px shelves, landscape on 512 px shelves. Returns (x, y, kind) per item or None if full."""
    placed = {}
    y = 0
    for shape, (cw, ch) in (('p', CELL['p']), ('l', CELL['l'])):
        x = 0
        mine = [it for it in items if (it[1] == 'c2c') == (shape == 'l')]
        for it in mine:
            if x + cw > ATLAS:
                x = 0; y += ch
            if y + ch > ATLAS:
                return None
            placed[it[0]] = (x, y)
            x += cw
        if mine:
            y += ch
    return placed


def cmd_atlas(src, out, ids):
    cuts = {}
    for f in sorted(os.listdir(os.path.join(src, 'work', 'cuts'))):
        if f.endswith('.npy'):
            n = int(f[:2]); meta = json.load(open(os.path.join(src, 'work', 'cuts', '%02d.json' % n)))
            cuts[n] = (np.load(os.path.join(src, 'work', 'cuts', f)), meta)
    ids = ids or sorted(cuts)
    missing = [n for n in ids if n not in cuts]
    if missing:
        print('no such cut-outs (ignored): %s' % missing)
    ids = [n for n in ids if n in cuts]
    items = [(n, cuts[n][1]['kind']) for n in ids]
    placed = pack(items)
    if placed is None:
        sys.exit('too many cut-outs for one 4096x4096 atlas (%d)' % len(items))
    atlas = np.zeros((ATLAS, ATLAS), np.float32)
    lines = ['# Photo bolts atlas (Data\\Lightning\\Bolts.dds). Written by tools/Bolts/make_bolts.py: do not edit by hand.',
             '# Per bolt: Rect = [u0, v0, u1, v1] of the inner cell (gutter excluded), Kind, Top / Ground = where the traced main channel',
             '# starts and lands (u, v), Points = 16 points of the channel top to ground (u, v), Photo = index in the credits list.',
             '[Atlas]', 'File = "Bolts.dds"', 'Size = %d' % ATLAS, 'Count = %d' % len(items), '']
    for k, (n, kind) in enumerate(items):
        cell, meta = cuts[n]
        cw, ch = CELL['l' if kind == 'c2c' else 'p']
        x, y = placed[n]
        atlas[y:y + ch, x:x + cw] = cell
        u = lambda px: (x + px[0]) / ATLAS
        v = lambda px: (y + px[1]) / ATLAS
        pts = meta['pts']
        rect = [(x + GUTTER) / ATLAS, (y + GUTTER) / ATLAS, (x + cw - GUTTER) / ATLAS, (y + ch - GUTTER) / ATLAS]
        lines += ['[Bolt.%02d]' % (k + 1), 'Kind = "%s"' % kind, 'Photo = %d' % meta['photo'],
                  'Rect = [%s]' % ', '.join('%.6f' % r for r in rect),
                  'Top = [%.6f, %.6f]' % (u(pts[0]), v(pts[0])), 'Ground = [%.6f, %.6f]' % (u(pts[-1]), v(pts[-1])),
                  'Points = [%s]' % ', '.join('%.5f, %.5f' % (u(p), v(p)) for p in pts), '']
    os.makedirs(out, exist_ok=True)
    write_dds(os.path.join(out, 'Bolts.dds'), atlas)
    open(os.path.join(out, 'BoltAtlas.toml'), 'w', newline='\r\n').write('\n'.join(lines))
    print('atlas: %d bolts -> %s' % (len(items), out))


def cmd_credits(src, ids):
    """Prints the THIRD-PARTY-NOTICES block for the photos the chosen cut-outs come from."""
    L = json.load(open(os.path.join(src, 'list.json')))
    used = {}
    for f in sorted(os.listdir(os.path.join(src, 'work', 'cuts'))):
        if f.endswith('.json'):
            n = int(f[:2])
            if ids and n not in ids:
                continue
            meta = json.load(open(os.path.join(src, 'work', 'cuts', f)))
            used.setdefault(meta['photo'], []).append(n)
    lines = []
    for photo in sorted(used):
        o = L[photo]
        author = o['artist'] or 'unknown (US government / uncredited)'
        lines.append('  "%s" - %s - %s - %s (cut-out%s %s)' % (o['title'], author, o['page'].split('?')[0], o['lic'],
                                                           's' if len(used[photo]) > 1 else '', ', '.join(str(n) for n in used[photo])))
    print(chr(10).join(lines))


# ---- one 2048 x 4096 texture per bolt (Real-ESRGAN upscaled crops) ----
VENV_PY = r"F:\test\AI Work Space\ComfyUI\venv\Scripts\python.exe"
TEX = {'p': (2048, 4096), 'l': (4096, 2048)}
TEX_GUTTER = 64


def crop_rgb(path, box):
    """The crop box (fractions) of a photo at full resolution as uint8 H x W x 3."""
    probe = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v', '-show_entries', 'stream=width,height', '-of', 'csv=p=0', path],
                           stdout=subprocess.PIPE, check=True).stdout.decode().strip().split(',')
    W, H = int(probe[0]), int(probe[1])
    x0, y0, x1, y1 = box
    cx, cy, cw, ch = int(round(x0 * W)), int(round(y0 * H)), int(round((x1 - x0) * W)), int(round((y1 - y0) * H))
    cx, cy = cx // 2 * 2, cy // 2 * 2
    cw, ch = min(cw, W - cx) // 2 * 2, min(ch, H - cy) // 2 * 2     # even sizes: ffmpeg rounds odd crops itself
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-vf', 'crop=%d:%d:%d:%d' % (cw, ch, cx, cy), '-frames:v', '1', '-f', 'rawvideo',
                          '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(ch, cw, 3)


def resize_rgb(a, w, h):
    h0, w0, _ = a.shape
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', '%dx%d' % (w0, h0), '-i', '-', '-vf',
                          'scale=%d:%d:flags=lanczos' % (w, h), '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'], input=a.tobytes(),
                         stdout=subprocess.PIPE, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(h, w, 3)


def esrgan(a, tmp):
    """One Real-ESRGAN x4plus pass through upscale_tiles.py in the ComfyUI venv (ROCm)."""
    src, dst = os.path.join(tmp, 'up_in.npy'), os.path.join(tmp, 'up_out.npy')
    np.save(src, np.ascontiguousarray(a))
    r = subprocess.run([VENV_PY, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'upscale_tiles.py'), src, dst],
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if r.returncode != 0 or not os.path.exists(dst):
        sys.exit('upscale failed: %s' % r.stderr.decode(errors='replace')[-600:])
    out = np.load(dst)
    os.remove(src); os.remove(dst)
    return out


def cmd_tex(src, out, ids):
    """Per cut-out number in ids: crop the photo (original if src\\orig\\NN.jpg exists), upscale with Real-ESRGAN until the bolt reaches the
    texture's inner height (x4 passes, at most two), fit, cut out at that size, trace, write <out>\\Bolt_NN.dds + BoltTextures.toml."""
    rows = read_rows(src)
    work = os.path.join(src, 'work'); os.makedirs(os.path.join(work, 'tex'), exist_ok=True)
    os.makedirs(out, exist_ok=True)
    lines = ['# Photo bolt textures (Data\\Lightning\\Bolt_NN.dds, one 2048x4096 DXT1 each, sideways ones 4096x2048). Written by tools/Bolts/make_bolts.py: do not edit by hand.',
             '# Per bolt: File, Kind, Rect = [u0, v0, u1, v1] of the picture inside its texture (gutter excluded), Top / Ground = where the traced main channel',
             '# starts and lands (u, v), Points = 16 points of the channel top to ground (u, v), Photo = index in the credits list.', '']
    count = 0
    for n in ids:
        photo, box, kind = rows[n - 1]
        tw, th = TEX['l' if kind == 'c2c' else 'p']
        inner = (tw - 2 * TEX_GUTTER, th - 2 * TEX_GUTTER)
        path = os.path.join(src, 'orig', '%02d.jpg' % photo)
        if not os.path.exists(path):
            path = os.path.join(src, 'raw', '%02d.jpg' % photo)
        a = crop_rgb(path, box)
        h, w, _ = a.shape
        s = min(inner[0] / w, inner[1] / h)
        passes = 0
        cache = os.path.join(work, 'tex', 'up_%02d_%d.npy' % (n, int(1000 * s)))
        scale_now = 1.0
        while s > scale_now * 1.25 and passes < 2:
            a = esrgan(a, os.path.join(work, 'tex')); scale_now *= 4.0; passes += 1
        fw, fh = max(1, int(round(w * s))), max(1, int(round(h * s)))
        fw, fh = min(fw, inner[0]), min(fh, inner[1])
        a = resize_rgb(a, fw, fh)
        g = (a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114).astype(np.float32)
        cell = mask_cell(g, kind, (tw, th), TEX_GUTTER, th / 1024.0)
        if cell is None:
            print('cut %d: nothing survived' % n); continue
        # trace on a 4x reduced copy (the path search is slow at full size), points back in texture pixels
        small = cell[::4, ::4]
        pts = trace(small, kind)
        if pts is None:
            print('cut %d: no channel' % n); continue
        pts = [(x * 4, y * 4) for (x, y) in pts]
        count += 1
        write_dds(os.path.join(out, 'Bolt_%02d.dds' % n), cell, 10)
        u = lambda p: p[0] / tw
        v = lambda p: p[1] / th
        rect = [TEX_GUTTER / tw, TEX_GUTTER / th, (tw - TEX_GUTTER) / tw, (th - TEX_GUTTER) / th]
        lines += ['[Bolt.%02d]' % n, 'File = "Bolt_%02d.dds"' % n, 'Kind = "%s"' % kind, 'Photo = %d' % photo,
                  'Rect = [%s]' % ', '.join('%.6f' % r for r in rect),
                  'Top = [%.6f, %.6f]' % (u(pts[0]), v(pts[0])), 'Ground = [%.6f, %.6f]' % (u(pts[-1]), v(pts[-1])),
                  'Points = [%s]' % ', '.join('%.5f, %.5f' % (u(p), v(p)) for p in pts), '']
        np.save(os.path.join(work, 'tex', 'cell_%02d.npy' % n), cell[::4, ::4].astype(np.uint8))
        print('bolt %d: photo %d %s crop %dx%d, %d AI pass(es), picture %dx%d in %dx%d' % (n, photo, kind, w, h, passes, fw, fh, tw, th), flush=True)
    open(os.path.join(out, 'BoltTextures.toml'), 'w', newline='\r\n').write('\n'.join(lines))
    print('textures: %d bolts -> %s' % (count, out))


# ---- distance field + brightness textures (DXT5, 1024x2048 per bolt, sideways 2048x1024) ----
FIELD = {'p': (1024, 2048), 'l': (2048, 1024)}      # (w, h)
FIELD_RANGE = 32.0                                 # alpha = distance in texels / FIELD_RANGE (clamped)


def _neighbours(skel):
    k = np.ones((3, 3), np.int32); k[1, 1] = 0
    return ndi.convolve(skel.astype(np.int32), k, mode='constant') * skel


def _prune(skel, n=10):
    """Remove spurs shorter than n pixels (end points eaten n times, true branch tips grown back n times)."""
    cur = skel.copy()
    for _ in range(n):
        cur &= ~(_neighbours(cur) == 1)
    ends = (_neighbours(cur) == 1)
    out = cur.copy(); front = ends.copy()
    for _ in range(n):
        front = ndi.binary_dilation(front, structure=np.ones((3, 3))) & skel & ~out
        out |= front
    return out


def _bridge(skel, reach=70, cosmin=0.42):
    """Join each end point to the nearest other piece of skeleton ahead of it (within reach pixels, within ~65 degrees of the end's direction)."""
    from scipy.spatial import cKDTree
    from skimage.draw import line as sk_line
    lab, n = ndi.label(skel, structure=np.ones((3, 3)))
    if n < 2:
        return skel
    pts = np.argwhere(skel)
    labs = lab[skel]
    tree = cKDTree(pts)
    ends = np.argwhere(_neighbours(skel) == 1)
    out = skel.copy()
    for e in ends:
        near = tree.query_ball_point(e, 10)
        c = pts[near].mean(axis=0)
        dvec = e - c
        nd = np.linalg.norm(dvec)
        if nd < 1e-3:
            continue
        dvec /= nd
        mine = lab[e[0], e[1]]
        best, bp = None, None
        for j in tree.query_ball_point(e, reach):
            if labs[j] == mine:
                continue
            v = pts[j] - e
            dist = np.linalg.norm(v)
            if dist < 1: continue
            cs = float(np.dot(v / dist, dvec))
            if cs < cosmin: continue
            cost = dist * (1.6 - cs)
            if best is None or cost < best:
                best, bp = cost, pts[j]
        if bp is not None:
            rr, cc = sk_line(int(e[0]), int(e[1]), int(bp[0]), int(bp[1]))
            out[rr, cc] = True
    return out


def make_field(cell, kind):
    """cut-out cell (quarter size of the old texture) -> (R brightness, G branch factor, A distance) float arrays 0..255 at FIELD size, and a debug dict."""
    from skimage.filters import apply_hysteresis_threshold
    from skimage.morphology import skeletonize, binary_closing, disk, remove_small_holes
    fw, fh = FIELD['l' if kind == 'c2c' else 'p']
    f = fw // cell.shape[1]
    m = np.clip(ndi.zoom(cell.astype(np.float32), f, order=3), 0, 255)
    m = ndi.gaussian_filter(m, 0.9)
    mask = apply_hysteresis_threshold(m, 7.0, 45.0)               # low: faint stretches stay in, high: they must touch a real channel
    mask = binary_closing(mask, disk(2))
    mask = remove_small_holes(mask, 80)
    skel = skeletonize(mask)
    skel = _prune(skel, 10)
    skel = _bridge(skel)
    skel = skeletonize(binary_closing(skel, np.ones((3, 3))))      # merge bridge lines that touched
    skel = _bridge(skel, reach=110, cosmin=0.6)
    skel = skeletonize(binary_closing(skel, np.ones((3, 3))))
    lab, n = ndi.label(skel, structure=np.ones((3, 3)))
    if n:
        sizes = ndi.sum(skel, lab, np.arange(1, n + 1))
        keep = np.concatenate([[False], sizes >= max(60, 0.03 * max(fw, fh))])
        skel = keep[lab]
    if skel.sum() < 30:
        return None
    # distance to the centreline, smoothed (the skeleton is pixel-jagged), the blur's bias at the line taken off again
    d, idx = ndi.distance_transform_edt(~skel, return_indices=True)
    d = np.maximum(ndi.gaussian_filter(d, 1.3) - 1.05, 0.0)
    alpha = np.clip(d / FIELD_RANGE, 0, 1) * 255.0
    # brightness along the line: local max of the photo, smoothed along the line, floor so faint stretches still read
    sk = skel.astype(np.float32)
    bl = ndi.maximum_filter(m, 7) / 255.0
    num = ndi.gaussian_filter(bl * sk, 10.0); den = ndi.gaussian_filter(sk, 10.0)
    b = np.where(den > 1e-4, num / np.maximum(den, 1e-4), 0.0)
    b = 0.45 + 0.55 * np.clip(b / 0.75, 0, 1)
    # branch factor: 1 on the main channel, down to ~0.4 far from it; tips taper
    pts = trace(cell, kind)
    mainmask = np.ones_like(skel)
    if pts:
        from skimage.draw import line as sk_line
        mm = np.zeros_like(skel)
        P = [(int(round(y * f)), int(round(x * f))) for (x, y) in pts]
        for (y0, x0), (y1, x1) in zip(P[:-1], P[1:]):
            rr, cc = sk_line(min(max(y0, 0), fh - 1), min(max(x0, 0), fw - 1), min(max(y1, 0), fh - 1), min(max(x1, 0), fw - 1))
            mm[rr, cc] = True
        dmain = ndi.distance_transform_edt(~mm)
    else:
        dmain = np.zeros(skel.shape, np.float32)
    ends = (_neighbours(skel) == 1)
    dend = ndi.distance_transform_edt(~ends) if ends.any() else np.full(skel.shape, 1e3)
    t = np.clip((dmain - 30.0) / 370.0, 0, 1); t = t * t * (3 - 2 * t)
    g = (1.0 - 0.6 * t) * (0.55 + 0.45 * np.clip(dend / 50.0, 0, 1))
    bf = b[idx[0], idx[1]]
    gf = g[idx[0], idx[1]]
    return bf * 255.0, np.clip(gf, 0, 1) * 255.0, alpha, skel, m


def _to565_2(r, g):
    r5 = np.rint(np.clip(r, 0, 255) * 31.0 / 255.0).astype(np.uint16)
    g6 = np.rint(np.clip(g, 0, 255) * 63.0 / 255.0).astype(np.uint16)
    return (r5 << 11) | (g6 << 5), r5.astype(np.float32) * 255.0 / 31.0, g6.astype(np.float32) * 255.0 / 63.0


def dxt5(r, g, a):
    """r, g (B = 0), a: float 0..255 level arrays -> DXT5 bytes."""
    h, w = a.shape
    def blk(x): return x.reshape(h // 4, 4, w // 4, 4).transpose(0, 2, 1, 3).reshape(-1, 16)
    R, G, A = blk(r), blk(g), blk(a)
    nb = len(A)
    # alpha block: a0 = max, a1 = min, 8-level palette (a0 > a1: 6 steps between)
    a0 = np.rint(A.max(axis=1)).astype(np.int32); a1 = np.rint(A.min(axis=1)).astype(np.int32)
    pal = np.stack([a0, a1] + [((6 - i) * a0 + (i + 1) * a1) / 7.0 for i in range(6)], axis=1)       # nb x 8
    idx_a = np.abs(A[:, :, None] - pal[:, None, :]).argmin(axis=2).astype(np.uint64)
    flat = a0 == a1
    idx_a[flat] = 0
    bits_a = np.zeros(nb, np.uint64)
    for i in range(16):
        bits_a |= idx_a[:, i] << np.uint64(3 * i)
    # colour block: principal axis in (r, g), the extreme pixels along it are the end points
    mr, mg = R.mean(axis=1), G.mean(axis=1)
    dr, dg = R - mr[:, None], G - mg[:, None]
    sxx, syy, sxy = (dr * dr).mean(axis=1), (dg * dg).mean(axis=1), (dr * dg).mean(axis=1)
    ang = 0.5 * np.arctan2(2 * sxy, sxx - syy)
    ax, ay = np.cos(ang), np.sin(ang)
    proj = dr * ax[:, None] + dg * ay[:, None]
    imax, imin = proj.argmax(axis=1), proj.argmin(axis=1)
    ar = np.arange(nb)
    c0, r0d, g0d = _to565_2(R[ar, imax], G[ar, imax]); c1, r1d, g1d = _to565_2(R[ar, imin], G[ar, imin])
    sw = c0 < c1
    c0, c1 = np.where(sw, c1, c0), np.where(sw, c0, c1)
    r0d, r1d = np.where(sw, r1d, r0d), np.where(sw, r0d, r1d)
    g0d, g1d = np.where(sw, g1d, g0d), np.where(sw, g0d, g1d)
    vr, vg = r0d - r1d, g0d - g1d
    den = np.maximum(vr * vr + vg * vg, 1e-3)
    tt = np.clip(((R - r1d[:, None]) * vr[:, None] + (G - g1d[:, None]) * vg[:, None]) / den[:, None], 0, 1)
    q = np.rint(tt * 3.0).astype(np.int64)
    idx_c = np.array([1, 3, 2, 0], np.uint32)[q]
    idx_c[c0 == c1] = 0
    bits_c = np.zeros(nb, np.uint32)
    for i in range(16):
        bits_c |= idx_c[:, i].astype(np.uint32) << np.uint32(2 * i)
    out = np.zeros(nb, dtype=[('a0', 'u1'), ('a1', 'u1'), ('ai', 'u1', 6), ('c0', '<u2'), ('c1', '<u2'), ('ci', '<u4')])
    out['a0'] = a0; out['a1'] = a1
    for k in range(6):
        out['ai'][:, k] = ((bits_a >> np.uint64(8 * k)) & np.uint64(255)).astype(np.uint8)
    out['c0'] = c0; out['c1'] = c1; out['ci'] = bits_c
    return out.tobytes()


def write_dds5(path, r, g, a):
    levels = [(r, g, a)]
    while min(levels[-1][2].shape) > 4:
        p = levels[-1]
        levels.append(tuple(x.reshape(x.shape[0] // 2, 2, x.shape[1] // 2, 2).mean(axis=(1, 3)) for x in p))
    h, w = a.shape
    hdr = bytearray(128)
    struct.pack_into('<4s', hdr, 0, b'DDS ')
    struct.pack_into('<7I', hdr, 4, 124, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | 0x80000, h, w, (h // 4) * (w // 4) * 16, 0, len(levels))
    struct.pack_into('<8I', hdr, 76, 32, 0x4, 0x35545844, 0, 0, 0, 0, 0)              # FourCC 'DXT5'
    struct.pack_into('<5I', hdr, 108, 0x1000 | 0x8 | 0x400000, 0, 0, 0, 0)
    with open(path, 'wb') as fh:
        fh.write(bytes(hdr))
        for (lr, lg, la) in levels:
            fh.write(dxt5(lr, lg, la))
    return len(levels)


def save_png(path, img):
    """uint8 H x W (grey) or H x W x 3 -> png through ffmpeg."""
    img = np.ascontiguousarray(img)
    h, w = img.shape[:2]
    fmt = 'gray' if img.ndim == 2 else 'rgb24'
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', fmt, '-s', '%dx%d' % (w, h), '-i', '-', '-frames:v', '1', path],
                   input=img.tobytes(), check=True)


def cmd_field(src, out, ids, sheet_path=None):
    """Per cut-out number: <src>\\work\\tex\\cell_NN.npy (the upscaled cut-out, quarter size) -> <out>\\Bolt_NN.dds (DXT5: R brightness, G branch factor, A distance / 32 texels).
    BoltTextures.toml in <out> stays as it is (same layout, the picture sits in the same fractions of the texture)."""
    rows = read_rows(src)
    os.makedirs(out, exist_ok=True)
    picked = {}
    for n in ids:
        kind = rows[n - 1][2]
        cell = np.load(os.path.join(src, 'work', 'tex', 'cell_%02d.npy' % n)).astype(np.float32)
        res = make_field(cell, kind)
        if res is None:
            print('bolt %d: no centreline' % n); continue
        r, g, a, skel, m = res
        nm = write_dds5(os.path.join(out, 'Bolt_%02d.dds' % n), r, g, a)
        print('bolt %d (%s): %d skeleton px, %d mips' % (n, kind, int(skel.sum()), nm), flush=True)
        if kind not in picked or (kind in ('single', 'branched', 'c2c') and kind not in picked):
            picked[kind] = (n, cell, skel, m)
    if sheet_path:
        panels = []
        for kind in ('single', 'branched', 'c2c', 'forked', 'multi'):
            if kind in picked: panels.append((kind,) + picked[kind])
        panels = [p for p in panels if p[0] in ('single', 'branched', 'c2c')][:3] or panels[:3]
        port = [p for p in panels if p[0] != 'c2c']; side = [p for p in panels if p[0] == 'c2c']
        def pair(p, w):
            kind, n, cell, skel, m = p
            old = np.clip(ndi.zoom(cell, 2, order=1) * 1.6, 0, 255)
            dil = ndi.binary_dilation(skel, iterations=2)
            new = np.zeros(skel.shape + (3,), np.uint8)
            new[..., :] = (old[..., None] * 0.25).astype(np.uint8)
            new[dil] = (255, 255, 255)
            new[skel] = (255, 60, 60)
            oldrgb = np.repeat(old[..., None], 3, axis=2).astype(np.uint8)
            both = np.concatenate([oldrgb, np.full((oldrgb.shape[0], 8, 3), 90, np.uint8), new], axis=1)
            sc = w / both.shape[1]
            return np.clip(ndi.zoom(both.astype(np.float32), (sc, sc, 1), order=1), 0, 255).astype(np.uint8)
        top = [pair(p, 900) for p in port]
        bot = [pair(p, 1800) for p in side]
        W = max([sum(t.shape[1] for t in top)] + [b.shape[1] for b in bot] + [1])
        rows_img = []
        if top:
            h = max(t.shape[0] for t in top)
            r0 = np.zeros((h, W, 3), np.uint8); x = 0
            for t in top:
                r0[:t.shape[0], x:x + t.shape[1]] = t; x += t.shape[1]
            rows_img.append(r0)
        for b in bot:
            r1 = np.zeros((b.shape[0], W, 3), np.uint8); r1[:, :b.shape[1]] = b; rows_img.append(r1)
        save_png(sheet_path, np.concatenate(rows_img, axis=0))
        print('sheet:', sheet_path, [p[1] for p in panels])



def cmd_rb(src_dir, out, spec):
    """Resource Boy pack: <src_dir>/NN.png (white bolt on transparent) -> <out>/Bolt_NN.dds (DXT5 field, as `field`) + BoltTextures.toml.
    spec = NN:kind pairs, e.g. 27:single 3:branched. The PNG is fitted (area filter, no blur) into the texture minus a 32 px gutter, top aligned."""
    os.makedirs(out, exist_ok=True)
    lines = ['# Bolt textures (Data\Lightning\Bolt_NN.dds, DXT5 1024x2048, sideways 2048x1024: R brightness, G branch factor, A distance / 32 texels). Written by tools/Bolts/make_bolts.py rb: do not edit by hand.',
             '# Per bolt: File, Kind, Rect = [u0, v0, u1, v1] of the picture inside its texture (gutter excluded), Top / Ground = where the traced main channel',
             '# starts and lands (u, v), Points = 16 points of the channel top to ground (u, v), Photo = index in the credits list (unused).', '']
    G = 32
    for item in spec:
        n, kind = item.split(':'); n = int(n)
        fw, fh = FIELD['l' if kind == 'c2c' else 'p']
        iw, ih = fw - 2 * G, fh - 2 * G
        path = os.path.join(src_dir, '%02d.png' % n)
        pr = subprocess.run(['ffprobe', '-v', 'error', '-show_entries', 'stream=width,height', '-of', 'csv=p=0', path], stdout=subprocess.PIPE, check=True).stdout.decode().strip().split(',')
        W, H = int(pr[0]), int(pr[1])
        s = min(iw / W, ih / H)
        w, h = max(1, int(round(W * s))), max(1, int(round(H * s)))
        raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-vf', 'scale=%d:%d:flags=area' % (w, h), '-f', 'rawvideo', '-pix_fmt', 'rgba', '-'],
                             stdout=subprocess.PIPE, check=True).stdout
        im = np.frombuffer(raw, np.uint8).reshape(h, w, 4).astype(np.float32)
        a = im[..., 3] * im[..., :3].max(axis=2) / 255.0
        a = np.clip(a * 1.6, 0, 255)                                   # thin lines lose a lot of value in the downscale
        cell = np.zeros((fh, fw), np.float32)
        x0 = G + (iw - w) // 2
        y0 = G if kind != 'c2c' else G + (ih - h) // 2
        cell[y0:y0 + h, x0:x0 + w] = a
        res = make_field(cell, kind)
        if res is None:
            print('bolt %d: no centreline' % n); continue
        r, g, al, skel, m = res
        pts = trace(cell, kind)
        nm = write_dds5(os.path.join(out, 'Bolt_%02d.dds' % n), r, g, al)
        u = lambda p: p[0] / fw
        v = lambda p: p[1] / fh
        rect = [G / fw, G / fh, (fw - G) / fw, (fh - G) / fh]
        lines += ['[Bolt.%02d]' % n, 'File = "Bolt_%02d.dds"' % n, 'Kind = "%s"' % kind, 'Photo = 0',
                  'Rect = [%s]' % ', '.join('%.6f' % q for q in rect),
                  'Top = [%.6f, %.6f]' % (u(pts[0]), v(pts[0])), 'Ground = [%.6f, %.6f]' % (u(pts[-1]), v(pts[-1])),
                  'Points = [%s]' % ', '.join('%.5f, %.5f' % (u(p), v(p)) for p in pts), '']
        print('bolt %d (%s): %dx%d in %dx%d, %d skeleton px, %d mips' % (n, kind, w, h, fw, fh, int(skel.sum()), nm), flush=True)
    open(os.path.join(out, 'BoltTextures.toml'), 'w', newline=chr(13)+chr(10)).write(chr(10).join(lines))


if __name__ == '__main__':
    if len(sys.argv) >= 3 and sys.argv[1] == 'cut':
        cmd_cut(sys.argv[2])
    elif len(sys.argv) >= 3 and sys.argv[1] == 'credits':
        cmd_credits(sys.argv[2], [int(v) for v in sys.argv[3:]])
    elif len(sys.argv) >= 5 and sys.argv[1] == 'tex':
        cmd_tex(sys.argv[2], sys.argv[3], [int(v) for v in sys.argv[4:]])
    elif len(sys.argv) >= 5 and sys.argv[1] == 'rb':
        cmd_rb(sys.argv[2], sys.argv[3], sys.argv[4:])
    elif len(sys.argv) >= 5 and sys.argv[1] == 'field':
        a = sys.argv[4:]
        sp = None
        if a and a[0].startswith('--sheet='):
            sp = a[0][8:]; a = a[1:]
        cmd_field(sys.argv[2], sys.argv[3], [int(v) for v in a], sp)
    elif len(sys.argv) >= 4 and sys.argv[1] == 'atlas':
        cmd_atlas(sys.argv[2], sys.argv[3], [int(v) for v in sys.argv[4:]])
    else:
        print(__doc__)
