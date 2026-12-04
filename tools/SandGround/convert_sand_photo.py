"""Builds resource/Textures/Effects/SandGround/sand_ground.dds and sand_ground_n.dds, the textures of the piled and the
moving sand, from a Textures.com sand set (a 2 x 2 m patch). The source images are not part of the repository.
  sand_ground.dds    rgb albedo (with half of the AO baked in), a height (0..1)
  sand_ground_n.dds  r roughness, g normal y (OpenGL), b roughness, a normal x
1024 x 1024 A8R8G8B8 with a full mip chain. Also prints the set's mean colour and the dust values derived from it
(the Sandstorm's DustColorR/G/B), the normal map's convention and how well the set tiles.

Usage: py -3 convert_sand_photo.py <folder with *_albedo/ao/height/normal/roughness.tif> [output folder]
(needs numpy and Pillow)
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_sand_ground import write  # noqa: E402

SIZE = 1024
WARMTH = 0.25  # the Sandstorm's Warmth default


def load(folder, name):
    found = sorted(folder.glob(f"*_{name}.tif"))
    if len(found) != 1:
        sys.exit(f"need exactly one *_{name}.tif in {folder}, found {len(found)}")
    image = np.asarray(Image.open(found[0]))
    scale = 65535.0 if image.dtype == np.uint16 else 255.0
    return image.astype(np.float64) / scale


def shrink(a):
    """Box filter down to SIZE (a 2048 source: 2 x 2 averages)."""
    n = a.shape[0]
    if n % SIZE or a.shape[1] != n:
        sys.exit(f"source must be square and a multiple of {SIZE}, got {a.shape}")
    k = n // SIZE
    return a.reshape(SIZE, k, SIZE, k, *a.shape[2:]).mean(axis=(1, 3))


def correlation(a, b):
    a, b = a - a.mean(), b - b.mean()
    return float((a * b).sum() / np.sqrt((a * a).sum() * (b * b).sum()))


def seam(a):
    """Mean absolute step across each wrap edge, against the mean step inside."""
    out = []
    for axis in (1, 0):
        inside = np.abs(np.diff(a, axis=axis)).mean()
        edge = np.abs(np.take(a, 0, axis=axis) - np.take(a, -1, axis=axis)).mean()
        out.append(edge / inside)
    return out


def blend_edges(a, border=64):
    """Cross-fades a border with the opposite side (half and half at the edge), so the image wraps."""
    for axis in (0, 1):
        a = np.moveaxis(a, axis, 0)
        t = 0.5 * (1.0 - np.arange(border) / border)
        t = t.reshape((border,) + (1,) * (a.ndim - 1))
        head, tail = a[:border].copy(), a[-border:][::-1].copy()
        a[:border] = head * (1 - t) + tail * t
        a[-border:] = (tail * (1 - t) + head * t)[::-1]
        a = np.moveaxis(a, 0, axis)
    return a


def linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    root = Path(__file__).resolve().parents[2]
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else root / "resource" / "Textures" / "Effects" / "SandGround"
    out.mkdir(parents=True, exist_ok=True)

    albedo = shrink(load(folder, "albedo")[..., :3])
    ao = shrink(load(folder, "ao"))
    ao = ao[..., 0] if ao.ndim == 3 else ao
    rough = shrink(load(folder, "roughness"))
    rough = rough[..., 0] if rough.ndim == 3 else rough
    normal = shrink(load(folder, "normal")[..., :3])
    height = shrink(load(folder, "height"))
    height = height[..., 0] if height.ndim == 3 else height

    low, high = np.percentile(height, [1, 99])
    height = np.clip((height - low) / (high - low), 0.0, 1.0)
    albedo = albedo * (1.0 + (ao[..., None] - 1.0) * 0.5)

    # normal y: OpenGL (green = up the image) or DirectX. A surface rising toward the top of the image leans its normal down,
    # so an OpenGL map's green follows +d(height)/dy with y counted down the image (as make_sand_ground.py packs it).
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5
    green = correlation(normal[..., 1], dy)
    red = correlation(normal[..., 0], -dx)
    print(f"normal green vs d(height)/dy (down): {green:+.3f} -> {'OpenGL, kept' if green > 0 else 'DirectX, green flipped'}")
    print(f"normal red vs -d(height)/dx: {red:+.3f} (positive: the usual convention)")
    if green < 0:
        normal[..., 1] = 1.0 - normal[..., 1]

    maps = {"albedo": albedo, "height": height, "normal": normal, "roughness": rough}
    ratios = {name: seam(a) for name, a in maps.items()}
    for name, (across, down) in ratios.items():
        print(f"seam {name}: edge step / inner step = {across:.2f} across, {down:.2f} down")
    if max(max(r) for r in ratios.values()) > 1.5:
        print("not seamless: blending a 64 px border with the opposite edge")
        albedo, height, normal, rough = (blend_edges(a.copy()) for a in (albedo, height, normal, rough))
    else:
        print("the set tiles: no blending")

    write(out / "sand_ground.dds", np.concatenate([albedo, height[..., None]], axis=-1))
    packed = np.stack([rough, normal[..., 1], rough, normal[..., 0]], axis=-1)
    write(out / "sand_ground_n.dds", packed)

    srgb = albedo.mean(axis=(0, 1))
    lin = linear(albedo).mean(axis=(0, 1))
    ssa = np.minimum(1.0 - (1.0 - lin / lin.max()) * WARMTH, 0.97)
    print(f"mean albedo sRGB {np.rint(srgb * 255).astype(int).tolist()}, linear {np.round(lin, 3).tolist()}")
    print(f"dust single-scatter albedo at Warmth {WARMTH}: DustColorR {ssa[0]:.2f}  DustColorG {ssa[1]:.2f}  DustColorB {ssa[2]:.2f}")
    print(f"height mean {height.mean():.3f} std {height.std():.3f}, roughness mean {rough.mean():.3f}")


if __name__ == "__main__":
    main()
