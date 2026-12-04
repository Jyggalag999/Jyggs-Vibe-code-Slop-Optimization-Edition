"""The earlier procedural pair of sand ground textures. The shipped sand_ground.dds / sand_ground_n.dds now come from a photo
set (convert_sand_photo.py, which also reuses write() below); this script is kept for reference. Layout (as the SnowGround pair):
  sand_ground.dds    rgb albedo (grain around 0.8), a height (around 0.7)
  sand_ground_n.dds  r roughness, g normal y (OpenGL), a normal x
512 x 512 A8R8G8B8 with a full mip chain, tiling; one tile is about 2.5 m: wind ripples some 16 cm apart plus grain.

Usage: py -3 make_sand_ground.py <output folder>   (needs numpy)
"""
import struct
import sys
from pathlib import Path

import numpy as np

SIZE = 512


def noise(seed, low, high):
    """Tiling noise holding the frequencies low..high (cycles per tile), mean 0, standard deviation 1."""
    white = np.random.default_rng(seed).normal(size=(SIZE, SIZE))
    f = np.fft.fftfreq(SIZE) * SIZE
    r = np.hypot(f[None, :], f[:, None])
    band = np.exp(-(r / high) ** 4) * (1.0 - np.exp(-(r / max(low, 1e-3)) ** 4))
    out = np.real(np.fft.ifft2(np.fft.fft2(white) * band))
    return out / out.std()


def write(path, rgba):
    size = rgba.shape[0]
    bgra = rgba[..., [2, 1, 0, 3]]
    levels = []
    level = bgra
    while True:
        levels.append(np.rint(np.clip(level, 0, 1) * 255).astype(np.uint8))
        n = level.shape[0]
        if n == 1:
            break
        level = level.reshape(n // 2, 2, n // 2, 2, 4).mean(axis=(1, 3))
    DDSD = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000  # caps, height, width, pitch, pixelformat, mipcount
    header = struct.pack(
        "<4s7I44x8I4I4x",
        b"DDS ", 124, DDSD, size, size, size * 4, 0, len(levels),
        32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000,
        0x401008, 0, 0, 0)
    path.write_bytes(header + b"".join(l.tobytes() for l in levels))
    print(f"{path}: {path.stat().st_size} bytes, {len(levels)} mips")


def main():
    if len(sys.argv) < 2:
        sys.exit("usage: make_sand_ground.py <output folder>  (not the shipped folder: that holds the photo textures)")
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    y, x = np.mgrid[0:SIZE, 0:SIZE] / SIZE
    # ripples running mostly across x, bent and broken by slow noise (whole numbers of cycles keep the tile seamless)
    warp = noise(1, 1, 4) * 0.26 + noise(2, 6, 18) * 0.07
    phase = (15 * x + 3 * y) + warp
    t = phase - np.floor(phase)
    ripple = np.where(t < 0.68, t / 0.68, (1.0 - t) / 0.32)          # long windward slope, short lee slope
    ripple = ripple * ripple * (3.0 - 2.0 * ripple)
    strength = np.clip(0.75 + 0.3 * noise(3, 2, 7), 0.2, 1.2)        # ripples fade in places
    broad = noise(4, 1, 8)
    grain = noise(5, 60, 220)
    height = 0.7 + (ripple - 0.5) * 0.24 * strength + broad * 0.045 + grain * 0.025

    albedo = 0.8 + grain * 0.016 + noise(6, 20, 70) * 0.008 + (ripple - 0.5) * 0.012
    specks = noise(7, 90, 256)
    albedo = albedo - np.clip(specks - 2.2, 0, None) * 0.07 + np.clip(-specks - 2.5, 0, None) * 0.05
    rgb = np.stack([albedo + 0.002, albedo, albedo - 0.003], axis=-1)
    write(out / "sand_ground.dds", np.concatenate([rgb, height[..., None]], axis=-1))

    # slopes of the surface (central differences, wrapped); y points up the image, as in OpenGL normal maps
    surface = (ripple - 0.5) * strength * 3.5 + broad * 0.8 + grain * 0.25   # in texels
    dx = (np.roll(surface, -1, 1) - np.roll(surface, 1, 1)) * 0.5
    dy = (np.roll(surface, 1, 0) - np.roll(surface, -1, 0)) * 0.5
    normal = np.stack([-dx, -dy, np.ones_like(dx)], axis=-1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    rough = np.full((SIZE, SIZE), 0.92)
    packed = np.stack([rough, normal[..., 1] * 0.5 + 0.5, rough, normal[..., 0] * 0.5 + 0.5], axis=-1)
    write(out / "sand_ground_n.dds", packed)
    print(f"height {height.mean():.3f} +- {height.std():.3f}, albedo {albedo.mean():.3f} +- {albedo.std():.3f}, "
          f"normal xy rms {np.sqrt((normal[..., :2] ** 2).mean()):.3f}")


if __name__ == "__main__":
    main()
