#!/usr/bin/env python
"""Build the snow footstep and storm wind files from the raw CC0 recordings (same pipeline idea as tools/Thunder).

Run (the recordings are untrusted data, so use -I; numpy/scipy are found through the user site dir added below):
    python -I make_storm_sounds.py <src_dir> <out_dir>
  <src_dir>  folder with raw\\<id>.ogg; clips.csv is written here
  <out_dir>  Source Code\\resource\\Sound\\fx\\NVR   (Snow\\walk_NN, run_NN; Wind\\sand_loop_NN, snow_loop_NN, gust_NN)

All output is mono 44.1 kHz Ogg Vorbis. Steps: single hits cut at their onsets, split into walk / run by the time to the
neighbouring step. Loops: the steadiest stretch of each recording, with the audio after the loop end crossfaded over the
start so the file repeats without a seam. Gusts: the strongest swells, cut at the quiet points around them.
"""
import sys, os, site, subprocess, csv
for p in [site.getusersitepackages()] + [os.path.join(os.environ.get('APPDATA', ''), 'Python', d, 'site-packages')
                                          for d in ('Python313', 'Python37')]:
    if os.path.isdir(p) and p not in sys.path:
        sys.path.append(p)
import numpy as np
from scipy import signal
from scipy.ndimage import uniform_filter1d

SR = 44100
HOP = 220  # 5 ms

WALK_SOURCES = ['613849', '614137', '611277', '773740', '452102', '559459']
RUN_SOURCES = ['773740', '452102', '559459', '712022']
SAND_LOOPS = ['438877', '454213', '574537']     # sand_loop_01..03
SNOW_LOOPS = ['117610', '505999', '117136']     # snow_loop_01..03
GUST_SOURCES = ['438869', '352421', '876000']
STEPS_PER_SET = 8
DROP_STEPS = ('run_01', 'run_07', 'walk_04')    # too short (run_01) or clicking
GUSTS = 8
LOOP_S, XFADE_S = 24.0, 3.0


def decode(path):
    r = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-'],
                       stdout=subprocess.PIPE, check=True)
    return np.frombuffer(r.stdout, dtype='<f4').astype(np.float64)


def encode(path, x):
    x = np.clip(x, -1, 1).astype('<f4')
    subprocess.run(['ffmpeg', '-y', '-v', 'error', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-',
                    '-c:a', 'libvorbis', '-q:a', '4', path], input=x.tobytes(), check=True)


def env_db(x, n=HOP):
    m = len(x) // n
    p = (x[:m * n].reshape(m, n) ** 2).mean(axis=1)
    return 10 * np.log10(p + 1e-12)


def highpass(x, hz):
    return signal.sosfiltfilt(signal.butter(2, hz / (SR / 2), 'high', output='sos'), x)


def level(x, rms_db, peak=0.85):
    """To the target RMS, but never above the peak limit."""
    g = 10 ** (rms_db / 20) / (np.sqrt((x ** 2).mean()) + 1e-9)
    return x * min(g, peak / (np.abs(x).max() + 1e-9))


def fades(x, fin, fout):
    x = x.copy()
    n, m = min(int(fin * SR), len(x) // 4), min(int(fout * SR), len(x) // 2)
    if n: x[:n] *= np.linspace(0, 1, n)
    if m: x[-m:] *= np.cos(np.linspace(0, np.pi / 2, m)) ** 2
    return x


# ---------------- footsteps ----------------
def steps(sid, x, max_len):
    x = highpass(x, 80)
    e = env_db(x)
    floor = np.percentile(e, 10)
    es = uniform_filter1d(e, 3)
    pk, _ = signal.find_peaks(es, height=max(floor + 15, np.percentile(es, 99) - 22), distance=int(0.22 / 0.005),
                              prominence=8)
    out = []
    for i, p in enumerate(pk):
        gaps = ([p - pk[i - 1]] if i else []) + ([pk[i + 1] - p] if i + 1 < len(pk) else [])
        gap = min(gaps) * 0.005 if gaps else 9.0
        a = p
        while a > 0 and p - a < 40 and es[a] > max(es[p] - 25, floor + 6):
            a -= 1
        s = max(a * HOP - int(0.01 * SR), 0)
        stop = pk[i + 1] - 12 if i + 1 < len(pk) else len(es) - 1
        b = p
        while b < stop and (b * HOP - s) < max_len * SR and es[b] > max(es[p] - 28, floor + 6):
            b += 1
        seg = x[s:b * HOP]
        if len(seg) < 0.09 * SR or np.abs(seg).max() > 0.99:
            continue
        sp = np.abs(np.fft.rfft(seg)) ** 2
        fr = np.fft.rfftfreq(len(seg), 1 / SR)
        crunch = sp[fr > 1000].sum() / (sp.sum() + 1e-12)  # crunch has highs; breath and thumps have little
        out.append(dict(sid=sid, t=s / SR, x=seg, gap=gap, snr=es[p] - floor, crunch=crunch))
    return out


def pick(cands, n):
    """Round-robin over the sources, best signal-to-noise first, crunchy clips only."""
    pools = {}
    for c in sorted(cands, key=lambda c: -c['snr']):
        if c['crunch'] > 0.15:
            pools.setdefault(c['sid'], []).append(c)
    out = []
    while len(out) < n and any(pools.values()):
        for sid in list(pools):
            if pools[sid] and len(out) < n:
                out.append(pools[sid].pop(0))
    return out


# ---------------- loops ----------------
def steady_window(x, length):
    """Start of the stretch whose level moves least (and has no drop-out)."""
    e = env_db(x, SR // 4)  # 250 ms
    w = int(length * 4)
    best, at = 1e9, 0
    med = np.median(e)
    for i in range(4, max(len(e) - w - 4, 5)):
        s = e[i:i + w]
        score = s.std() + max(med - s.min() - 6, 0) + max(med - s.mean(), 0) * 0.5
        if score < best:
            best, at = score, i
    return at * (SR // 4), best


def make_loop(x):
    x = highpass(x, 30)
    length = min(LOOP_S, len(x) / SR - XFADE_S - 3)
    n, f = int(length * SR), int(XFADE_S * SR)
    s, score = steady_window(x, length + XFADE_S)
    seg = x[s:s + n + f]
    out = seg[:n].copy()
    t = np.linspace(0, np.pi / 2, f)
    out[:f] = seg[:f] * np.sin(t) + seg[n:n + f] * np.cos(t)
    return level(out, -20.0), s / SR, score


# ---------------- gusts ----------------
def gusts(sid, x):
    x = highpass(x, 40)
    e = uniform_filter1d(env_db(x, 4410), 7)  # 100 ms frames, 0.7 s smoothing
    pk, prop = signal.find_peaks(e, distance=40, prominence=3)
    out = []
    for p, prom in zip(pk, prop['prominences']):
        a = p - 10 - int(np.argmin(e[max(p - 35, 0):max(p - 10, 1)][::-1])) if p > 11 else 0
        b = min(p + 10 + int(np.argmin(e[p + 10:p + 45])) if p + 11 < len(e) else len(e), len(e))
        seg = x[max(a, 0) * 4410:b * 4410]
        # skip handling noise at the start of a file, short blips and clips with bangs in them
        if len(seg) > 3 * SR and a * 0.1 >= 1.5 and np.abs(seg).max() < 9 * np.sqrt((seg ** 2).mean()):
            out.append(dict(sid=sid, t=max(a, 0) * 0.1, x=seg[:6 * SR], prom=float(prom)))
    return sorted(out, key=lambda c: -c['prom'])


def main():
    src, outd = sys.argv[1], sys.argv[2]
    snow, wind = os.path.join(outd, 'Snow'), os.path.join(outd, 'Wind')
    os.makedirs(snow, exist_ok=True)
    os.makedirs(wind, exist_ok=True)
    cache = {}

    def load(sid):
        if sid not in cache:
            cache[sid] = decode(os.path.join(src, 'raw', sid + '.ogg'))
        return cache[sid]

    rows = []

    def save(folder, name, x, sid, start, note):
        encode(os.path.join(folder, name + '.ogg'), x)
        rows.append([name + '.ogg', sid, '%.2f' % start, '%.2f' % (len(x) / SR), note])

    walks = [c for s in WALK_SOURCES for c in steps(s, load(s), 0.55)]
    runs = [c for s in RUN_SOURCES for c in steps(s, load(s), 0.30)]
    walk = pick([c for c in walks if c['gap'] > 0.45], STEPS_PER_SET)
    run = pick([c for c in runs if c['gap'] <= 0.42], STEPS_PER_SET)
    for name, lst, rms in (('walk', walk, -20.0), ('run', run, -18.0)):
        for n, c in enumerate(lst, 1):
            if '%s_%02d' % (name, n) in DROP_STEPS:
                continue    # the other clips keep their numbers
            x = level(fades(c['x'], 0.003, 0.06), rms)
            save(snow, '%s_%02d' % (name, n), x, c['sid'], c['t'],
                 'gap %.2f s, snr %.0f dB, >1 kHz %.0f%%' % (c['gap'], c['snr'], c['crunch'] * 100))
    for name, sources in (('sand_loop', SAND_LOOPS), ('snow_loop', SNOW_LOOPS)):
        for n, sid in enumerate(sources, 1):
            x, start, score = make_loop(load(sid))
            save(wind, '%s_%02d' % (name, n), x, sid, start, 'level spread %.1f dB' % score)
    per = [gusts(s, load(s)) for s in GUST_SOURCES]
    chosen = []
    while len(chosen) < GUSTS and any(per):
        for lst in per:
            if lst and len(chosen) < GUSTS:
                chosen.append(lst.pop(0))
    for n, c in enumerate(chosen, 1):
        x = level(fades(c['x'], 0.5, 1.2), -18.0)
        save(wind, 'gust_%02d' % n, x, c['sid'], c['t'], 'swell %.0f dB' % c['prom'])

    with open(os.path.join(src, 'clips.csv'), 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['clip', 'source_id', 'start_s', 'len_s', 'notes'])
        w.writerows(rows)
    for r in rows:
        print('  '.join(r))


if __name__ == '__main__':
    main()
