#!/usr/bin/env python
"""Build the Lightning effect's thunder files from the raw CC0 recordings.

Run (the recordings are untrusted data, so use -I; numpy/scipy are found through the user site dir added below):
    python -I make_thunder.py <src_dir> <out_dir> [--analyze]
  <src_dir>  folder with raw\\<id>.ogg, SOURCES.md and (written here) work\\, clips.csv, reel_*.ogg
  <out_dir>  Source Code\\resource\\Sound\\fx\\NVR\\Thunder   (near_NN.ogg / mid_NN.ogg / far_NN.ogg)

Steps per recording: decode (ffmpeg) to mono 44.1 kHz -> spectral gating from the quietest stretch (rain) ->
cut single strikes (onsets + tails) -> features (attack, energy above 1 kHz, SNR, clipping) -> class near/mid/far ->
low-pass for mid/far -> loudness per class -> trim + fades -> .ogg.  Thin classes get variants of good near clips.
"""
import sys, os, site, subprocess, csv, math
for p in [site.getusersitepackages()] + [os.path.join(os.environ.get('APPDATA', ''), 'Python', d, 'site-packages')
                                          for d in ('Python313', 'Python37')]:
    if os.path.isdir(p) and p not in sys.path:
        sys.path.append(p)
import numpy as np
from scipy import signal
from scipy.ndimage import uniform_filter, uniform_filter1d, minimum_filter1d

SR = 44100
HOP = 220  # 5 ms

# ---- manual verdicts from reading the sources (see SOURCES.md); everything else is judged by the numbers ----
DROP_SOURCE = {
    '581125': 'frogs/crickets under the thunder',
    '717844': 'mic overload (clipped) in places',
}
# per-source overrides (id -> class) only when the numbers cannot tell; empty = fully automatic
FORCE_CLASS = {}
# targets per class
RMS_DB = {'near': -15.0, 'mid': -19.0, 'far': -23.0}
PEAK_MAX = 0.85  # about -1.4 dBFS, leaves room for the Vorbis overshoot
LP_HZ = {'near': 12000.0, 'mid': 3500.0, 'far': 1800.0}


def decode(path):
    r = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-'],
                       stdout=subprocess.PIPE, check=True)
    return np.frombuffer(r.stdout, dtype='<f4').astype(np.float64)


def encode(path, x):
    x = np.clip(x, -1, 1).astype('<f4')
    subprocess.run(['ffmpeg', '-y', '-v', 'error', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-',
                    '-c:a', 'libvorbis', '-q:a', '5', path], input=x.tobytes(), check=True)


def env_db(x, n=HOP):
    m = len(x) // n
    p = (x[:m * n].reshape(m, n) ** 2).mean(axis=1)
    return 10 * np.log10(p + 1e-12)


def smooth_db(e, frames):
    return 10 * np.log10(uniform_filter1d(10 ** (e / 10), frames, mode='nearest') + 1e-12)


# ---------------- rain removal ----------------
def quiet_profile(x):
    """Quietest 2 s stretch (rain only, ignoring digital silence); returns (start, end) samples."""
    e = 10 ** (env_db(x, 4410) / 10)  # 100 ms
    w = 20
    if len(e) <= w:
        return 0, len(x)
    s = np.convolve(e, np.ones(w) / w, mode='valid')
    ok = np.where(s > 1e-11)[0]
    i = ok[np.argmin(s[ok])] if len(ok) else 0
    return i * 4410, (i + w) * 4410


def denoise(x, strength=1.0):
    a, b = quiet_profile(x)
    nz = x[a:b]
    f, t, Z = signal.stft(x, SR, nperseg=2048, noverlap=1536)
    _, _, N = signal.stft(nz, SR, nperseg=2048, noverlap=1536)
    mag = np.abs(Z)
    nm = np.abs(N)
    thr = (nm.mean(axis=1) + 2.0 * nm.std(axis=1))[:, None] * strength + 1e-9
    r = mag / thr
    g = np.where(r > 1, 1 - 1 / np.maximum(r, 1e-9), 0.0)
    g = uniform_filter(g, size=(3, 5), mode='nearest')
    g = np.maximum(g, 0.10)
    _, y = signal.istft(Z * g, SR, nperseg=2048, noverlap=1536)
    y = y[:len(x)]
    if len(y) < len(x):
        y = np.pad(y, (0, len(x) - len(y)))
    hf_floor = 10 * np.log10((nm[f > 2000] ** 2).mean() + 1e-12) if nm.size else -99
    return y, hf_floor


# ---------------- segmentation ----------------
def segment(y):
    e5 = env_db(y)
    e20 = smooth_db(e5, 4)
    e50 = smooth_db(e5, 10)
    floor = np.percentile(e50, 10)
    active = e50 > floor + 12
    # close gaps < 2.5 s
    gap = int(2.5 / 0.005)
    idx = np.where(active)[0]
    if len(idx) == 0:
        return [], e5, floor
    regs = []
    s = p = idx[0]
    for i in idx[1:]:
        if i - p > gap:
            regs.append((s, p)); s = i
        p = i
    regs.append((s, p))
    regs = [r for r in regs if (r[1] - r[0]) * 0.005 > 1.5]
    # onsets inside regions
    rise = e20[12:] - e20[:-12]
    out = []
    for s, p in regs:
        cuts = [s]
        last = s
        for i in range(max(s, 12), p):
            if i - last > 600 and e20[i] > floor + 25 and i - 12 < len(rise) and rise[i - 12] > 14 \
                    and e20[i] >= e20[i - 12:i].max():
                # walk to the start of the rise
                j = i
                while j > last + 20 and e20[j - 1] < e20[j] and e20[i] - e20[j - 1] < 40:
                    j -= 1
                cuts.append(max(j - 10, last + 100)); last = i
        cuts.append(p)
        for a, b in zip(cuts[:-1], cuts[1:]):
            out.append((a, b))
    # split pieces over 45 s at deep minima (1 s smoothing)
    final = []
    e1 = smooth_db(e5, 200)
    def split(a, b):
        if (b - a) * 0.005 <= 45:
            final.append((a, b)); return
        lo, hi = a + 1200, b - 1200
        if hi <= lo:
            final.append((a, b)); return
        m = lo + int(np.argmin(e1[lo:hi]))
        split(a, m); split(m, b)
    for a, b in out:
        split(a, b)
    return final, e5, floor


def trim_region(y, e5, floor, a, b):
    """Samples [start,end) with a short lead-in and the tail down to near the floor."""
    seg = e5[a:b + 1]
    pk = seg.max()
    st = a
    # first frame within 30 dB of peak, back off 100 ms
    above = np.where(seg > pk - 30)[0]
    if len(above):
        st = a + max(above[0] - 20, 0)
    e50 = smooth_db(e5, 10)
    en = b
    tail = np.where(e50[st:b + 1] > floor + 7)[0]
    if len(tail):
        en = st + tail[-1]
    return st * HOP, min((en + 40) * HOP, len(y))


# ---------------- features ----------------
def features(x, raw):
    e5 = env_db(x)
    e10 = smooth_db(e5, 2)
    pkf = int(np.argmax(e10))
    pk = e10[pkf]
    # attack: from last time below peak-20 dB before the peak to the peak
    j = pkf
    while j > 0 and e10[j] > pk - 20:
        j -= 1
    attack = (pkf - j) * 0.005
    # attack measured on the loudest crack: a 2 ms-resolution env around it, 10 dB-to-peak rise
    s = max(pkf * HOP - 4410, 0)
    seg = x[s:pkf * HOP + 4410]
    f2 = env_db(seg, 88)
    k = int(np.argmax(f2)); j2 = k
    while j2 > 0 and f2[j2] > f2[k] - 15:
        j2 -= 1
    attack_fast = (k - j2) * 0.002
    a0 = max(pkf * HOP - 2200, 0)
    w = x[a0:a0 + SR * 2]
    S = np.abs(np.fft.rfft(w * np.hanning(len(w)))) ** 2
    fr = np.fft.rfftfreq(len(w), 1 / SR)
    hf = S[fr > 1000].sum() / (S.sum() + 1e-12)
    hf4 = S[fr > 4000].sum() / (S.sum() + 1e-12)
    cent = (S * fr).sum() / (S.sum() + 1e-12)
    hpx = signal.sosfilt(signal.butter(4, 1500 / (SR / 2), 'high', output='sos'), x)
    lpx = signal.sosfilt(signal.butter(4, 250 / (SR / 2), 'low', output='sos'), x)
    hfdom = smooth_db(env_db(hpx), 4).max() - smooth_db(env_db(lpx), 4).max()
    hfall = float((hpx ** 2).sum() / ((x ** 2).sum() + 1e-12))
    floor = np.percentile(smooth_db(e5, 10), 10)
    clip = float((np.abs(raw) > 0.98).mean()) if len(raw) else 0
    return dict(attack=attack, attack_fast=attack_fast, hf=hf, hf4=hf4, cent=cent, snr=pk - floor,
                hfdom=hfdom, hfall=hfall, dur=len(x) / SR, peak=float(np.abs(x).max()), clip=clip,
                tail=(len(x) - pkf * HOP) / SR)


def classify(F):
    """near/mid/far from how much of the crack survives: high-band (>1.5 kHz) peak against the low-band (<250 Hz)
    peak (hfdom, dB), with the attack time as a check. Distance takes the highs and the sharp front first."""
    h = F['hfdom']; af = F['attack_fast'] * 1000; at = F['attack'] * 1000
    if h >= -23 and (af <= 50 or h >= -12) and F['cent'] >= 150 and F['dur'] <= 20:
        return 'near', ['attack %.0f ms (<50), >1.5k vs <250 Hz peak %.0f dB, centroid %.0f Hz' % (af, h, F['cent'])]
    if h >= -36 and at <= 450:
        return 'mid', ['crack softened: >1.5k vs <250 Hz %.0f dB, attack %.0f/%.0f ms, centroid %.0f Hz' % (h, af, at, F['cent'])]
    return 'far', ['mostly low rumble: >1.5k vs <250 Hz %.0f dB, attack %.0f/%.0f ms, centroid %.0f Hz' % (h, af, at, F['cent'])]


def fades(x, fin=0.01, fout=0.6):
    x = x.copy()
    n = int(fin * SR); m = int(fout * SR)
    m = min(m, len(x) // 2); n = min(n, len(x) // 4)
    if n: x[:n] *= np.linspace(0, 1, n)
    if m: x[-m:] *= np.cos(np.linspace(0, np.pi / 2, m)) ** 2
    return x


def lowpass(x, hz, order=4):
    sos = signal.butter(order, hz / (SR / 2), 'low', output='sos')
    return signal.sosfiltfilt(sos, x)


def highpass(x, hz=25):
    sos = signal.butter(2, hz / (SR / 2), 'high', output='sos')
    return signal.sosfilt(sos, x)


def rms_db(x):
    e = x[np.abs(x) > 1e-4]
    return 10 * np.log10((x ** 2).mean() + 1e-12)


def level(x, cls):
    g = 10 ** ((RMS_DB[cls] - rms_db(x)) / 20)
    pk = np.abs(x).max() * g
    if pk > PEAK_MAX:
        # soft limit the crack instead of shrinking the rumble
        y = x * g
        t = 0.6
        m = np.abs(y) > t
        y[m] = np.sign(y[m]) * (t + (PEAK_MAX - t) * np.tanh((np.abs(y[m]) - t) / (PEAK_MAX - t)))
        return y
    return x * g


# ---------------- variants from near clips ----------------
def make_variant(x, kind, rng):
    """kind: 'mid' or 'far'. Slower (lower pitch), low-passed, softer attack, longer tail."""
    if kind == 'mid':
        stretch, lp, att, rev = rng.uniform(1.12, 1.3), rng.uniform(2200, 3200), rng.uniform(0.05, 0.12), 0.9
    else:
        stretch, lp, att, rev = rng.uniform(1.35, 1.8), rng.uniform(900, 1500), rng.uniform(0.25, 0.5), 1.8
    n = int(len(x) * stretch)
    y = signal.resample(x, n)
    y = lowpass(y, lp, 4)
    pk = int(np.argmax(np.abs(y)))
    ramp = np.ones(len(y))
    r = int(att * SR); s0 = max(pk - r, 0)
    ramp[:s0] = 0.0
    ramp[s0:pk] = np.linspace(0.05, 1, pk - s0) ** 2 if pk > s0 else 1
    y = y * ramp
    # longer tail: add a decaying low rumble (noise shaped like the clip) after convolution
    L = int(rev * SR)
    ir = rng.standard_normal(L) * np.exp(-np.arange(L) / (L / 4.5))
    ir = lowpass(ir, lp * 0.8, 2)
    ir[0] = 0
    wet = signal.fftconvolve(y, ir / np.sqrt((ir ** 2).sum()))[:len(y) + L]
    out = np.zeros(len(wet))
    out[:len(y)] += y
    out += wet * 0.55
    return out / max(np.abs(out).max(), 1e-9) * 0.8


def main():
    src = sys.argv[1]; outd = sys.argv[2]
    analyze = '--analyze' in sys.argv
    work = os.path.join(src, 'work'); os.makedirs(work, exist_ok=True); os.makedirs(outd, exist_ok=True)
    rng = np.random.default_rng(20261129)
    ids = sorted(f[:-4] for f in os.listdir(os.path.join(src, 'raw')) if f.endswith('.ogg'))
    cands = []  # dict(id, a, b, x, F, cls, why, drop)
    print('%-8s %6s %6s %5s' % ('source', 'len_s', 'strk', 'rainHF dB'))
    for sid in ids:
        raw = decode(os.path.join(src, 'raw', sid + '.ogg'))
        y, hfn = denoise(raw)
        segs, e5, floor = segment(y)
        print('%-8s %6.1f %6d %9.1f' % (sid, len(raw) / SR, len(segs), hfn))
        for k, (a, b) in enumerate(segs):
            s, e = trim_region(y, e5, floor, a, b)
            if e - s < SR * 1.0:
                continue
            x = y[s:e]; r = raw[s:e]
            F = features(x, r)
            cls, why = classify(F)
            drop = []
            if sid in DROP_SOURCE: drop.append(DROP_SOURCE[sid])
            if F['clip'] > 0.002: drop.append('clipped (%.2f%% samples)' % (F['clip'] * 100))
            if F['snr'] < 22: drop.append('weak / still rainy (SNR %.0f dB)' % F['snr'])
            if F['hfall'] > 0.25 and F['cent'] > 2500: drop.append('broadband hiss/rain or non-thunder noise (centroid %.0f Hz)' % F['cent'])
            if sid in FORCE_CLASS: cls = FORCE_CLASS[sid]; why.append('forced')
            cands.append(dict(sid=sid, a=s / SR, b=e / SR, x=x, F=F, cls=cls, why=why, drop=drop))
    print()
    print('%-4s %-7s %7s %7s %5s %5s %5s %6s %6s %5s %6s %6s %-5s %s' % ('#', 'src', 'start', 'end', 'att', 'attF', 'hf%', 'cent', 'snr', 'clip%', 'hfdom', 'hfall%', 'class', 'reasons'))
    for i, c in enumerate(cands):
        F = c['F']
        print('%-4d %-7s %7.1f %7.1f %5.0f %5.0f %5.1f %6.0f %6.0f %5.2f %6.1f %6.1f %-5s %s%s' % (
            i, c['sid'], c['a'], c['b'], F['attack'] * 1000, F['attack_fast'] * 1000, F['hf'] * 100, F['cent'], F['snr'],
            F['clip'] * 100, F['hfdom'], F['hfall'] * 100, c['cls'], '; '.join(c['why']), '  DROP: ' + ', '.join(c['drop']) if c['drop'] else ''))
    if analyze:
        return

    keep = [c for c in cands if not c['drop']]
    # distinct: limit clips from one source and one class so the set stays varied; prefer high SNR
    by = {'near': [], 'mid': [], 'far': []}
    for cls in by:
        pool = sorted([c for c in keep if c['cls'] == cls], key=lambda c: -c['F']['snr'])
        for rnd in range(3):  # round-robin over sources: one per source per round, best SNR first
            for c in list(pool):
                if len(by[cls]) >= 14: break
                if any(d['sid'] == c['sid'] for d in by[cls][-0:]) and sum(1 for d in by[cls] if d['sid'] == c['sid']) > rnd:
                    continue
                by[cls].append(c); pool.remove(c)
    # variants where thin
    for cls in ('mid', 'far'):
        need = 8 - len(by[cls])
        pool = [c for c in by['near'] if c['F']['snr'] > 30]
        for i in range(max(need, 0)):
            if not pool: break
            base = pool[(i * 2 + (1 if cls == 'far' else 0)) % len(pool)]
            x = make_variant(base['x'], cls, rng)
            F = features(x, x)
            by[cls].append(dict(sid=base['sid'], a=base['a'], b=base['b'], x=x, F=F, cls=cls,
                                why=['variant of near clip %s %.1f-%.1f s (slower, low-passed, softer attack, longer tail)' % (base['sid'], base['a'], base['b'])],
                                drop=[], variant=True))
    rows = []
    reel = {}
    for cls in ('near', 'mid', 'far'):
        lst = by[cls]
        # order: real ones first by source, then variants
        outs = []
        for n, c in enumerate(lst, 1):
            x = c['x']
            x = highpass(x)
            long = len(x) > 35 * SR
            if long: x = x[:35 * SR]
            if cls != 'near' and not c.get('variant'):
                x = lowpass(x, LP_HZ[cls], 4)
            elif cls == 'near':
                x = lowpass(x, LP_HZ[cls], 2)
            x = fades(x, 0.01, 3.0 if long else 0.6)
            x = level(x, cls)
            name = '%s_%02d' % (cls, n)
            encode(os.path.join(outd, name + '.ogg'), x)
            outs.append((name, x))
            rows.append([name + '.ogg', c['sid'], '%.1f' % c['a'], '%.1f' % c['b'], cls,
                         ('VARIANT: ' if c.get('variant') else '') + '; '.join(c['why']) + ' | snr %.0f dB, len %.1f s' % (c['F']['snr'], len(x) / SR)])
        # preview reel: <= 30 s, each clip's first 3.2 s, 0.3 s gaps, listing in reel_<cls>.txt
        pieces = []; tot = 0.0; lines = []
        for name, x in outs:
            seg = fades(x[:int(3.2 * SR)], 0.005, 0.4)
            if tot + len(seg) / SR > 30: break
            lines.append('%5.1f s  %s' % (tot, name))
            pieces.append(seg); pieces.append(np.zeros(int(0.3 * SR))); tot += len(seg) / SR + 0.3
        if pieces:
            encode(os.path.join(src, 'reel_%s.ogg' % cls), np.concatenate(pieces))
            open(os.path.join(src, 'reel_%s.txt' % cls), 'w').write('\n'.join(lines) + '\n')
        print(cls, len(outs), 'clips, reel', round(tot, 1), 's')
    with open(os.path.join(src, 'clips.csv'), 'w', newline='') as f:
        w = csv.writer(f); w.writerow(['clip', 'source_id', 'start_s', 'end_s', 'class', 'reasons'])
        w.writerows(rows)
    dropped = [(c['sid'], c['a'], c['b'], c['drop']) for c in cands if c['drop']]
    with open(os.path.join(src, 'dropped.txt'), 'w') as f:
        for d in dropped:
            f.write('%s %.1f-%.1f s: %s\n' % (d[0], d[1], d[2], ', '.join(d[3])))


if __name__ == '__main__':
    main()
