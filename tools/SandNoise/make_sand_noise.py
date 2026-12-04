"""Builds resource/Textures/Effects/SandNoise3D.dds, the noise volume of the sandstorm (Effects/Sandstorm.fx.hlsl).

64^3 A8R8G8B8 volume with a full mip chain, tiling in every direction. Four octaves of gradient noise, one per channel:
R 4 cells across the tile, G 8, B 16, A 32 (independent seeds). Each channel is stretched so that 1 % .. 99 % of its values
span 0 .. 1 (mean about 0.5). The shader takes one tile as 4 x NoiseScale units, so R's cells are NoiseScale across.

Usage: py -3 make_sand_noise.py [output.dds]   (needs numpy)
"""
import struct
import sys
from pathlib import Path

import numpy as np

SIZE = 64
PERIODS = {"r": 4, "g": 8, "b": 16, "a": 32}


def perlin(period, seed):
    rng = np.random.default_rng(seed)
    grad = rng.normal(size=(period, period, period, 3))
    grad /= np.linalg.norm(grad, axis=-1, keepdims=True)
    # texel centres, in cells
    p = (np.arange(SIZE) + 0.5) / SIZE * period
    i = np.floor(p).astype(int)
    f = p - i
    fade = f * f * f * (f * (f * 6 - 15) + 10)
    corners = {}
    for oz in (0, 1):
        for oy in (0, 1):
            for ox in (0, 1):
                g = grad[np.ix_((i + oz) % period, (i + oy) % period, (i + ox) % period)]
                dz = (f - oz)[:, None, None]
                dy = (f - oy)[None, :, None]
                dx = (f - ox)[None, None, :]
                corners[(oz, oy, ox)] = g[..., 0] * dx + g[..., 1] * dy + g[..., 2] * dz
    u = fade[None, None, :]
    v = fade[None, :, None]
    w = fade[:, None, None]
    lerp = lambda a, b, t: a + (b - a) * t
    y0 = lerp(lerp(corners[0, 0, 0], corners[0, 0, 1], u), lerp(corners[0, 1, 0], corners[0, 1, 1], u), v)
    y1 = lerp(lerp(corners[1, 0, 0], corners[1, 0, 1], u), lerp(corners[1, 1, 0], corners[1, 1, 1], u), v)
    out = lerp(y0, y1, w)
    lo, hi = np.percentile(out, (1, 99))
    return np.clip((out - lo) / (hi - lo), 0.0, 1.0)


def main():
    root = Path(__file__).resolve().parents[2]
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "resource" / "Textures" / "Effects" / "SandNoise3D.dds"
    r, g, b, a = (perlin(PERIODS[c], seed) for seed, c in enumerate("rgba", start=11))
    volume = np.stack([b, g, r, a], axis=-1).astype(np.float64)  # A8R8G8B8 is B, G, R, A in memory

    levels = []
    level = volume
    while True:
        levels.append(np.rint(level * 255).astype(np.uint8))
        n = level.shape[0]
        if n == 1:
            break
        h = n // 2
        level = level.reshape(h, 2, h, 2, h, 2, 4).mean(axis=(1, 3, 5))

    DDSD = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000 | 0x800000  # caps, height, width, pitch, pixelformat, mipcount, depth
    header = struct.pack(
        "<4s7I44x8I4I4x",
        b"DDS ", 124, DDSD, SIZE, SIZE, SIZE * 4, SIZE, len(levels),
        32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000,  # pixel format: RGB + alpha
        0x401008, 0x200000, 0, 0)  # caps: complex, texture, mipmap; caps2: volume
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(header + b"".join(l.tobytes() for l in levels))
    print(f"{out}: {out.stat().st_size} bytes, {len(levels)} mips; means "
          + ", ".join(f"{c.mean():.3f}" for c in (r, g, b, a)))


if __name__ == "__main__":
    main()
