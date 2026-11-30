"""
LUT tool for NVR Unofficial Jyggs Vibecoded Slop (Shaders.Lut).

Strip layout (same as ReShade / Unreal LUT strips): N tiles of N x N side by side, image size N*N x N.
Inside tile b: x = red (0..N-1, left to right), y = green (0..N-1, top to bottom), tile index = blue.

  python lut_strip_to_dds.py --neutral 32 out_dir     writes neutral_32.dds and neutral_32_strip.png
  python lut_strip_to_dds.py graded_strip.png out.dds converts a graded strip (needs Pillow: pip install pillow)

Workflow: take a screenshot, paste neutral_32_strip.png into a corner, grade the whole image in Photoshop / Resolve /
GIMP (color only: no blur, sharpen, vignette or other local effects), crop the strip back out (exactly 1024x32 for
N = 32), convert it, put the .dds in Data\\Textures\\Effects\\LUT and pick it on the menu's Lut page.
"""
import os
import struct
import sys
import zlib


def write_volume_dds(path, n, texel):
    """texel(r, g, b) -> (R, G, B) 0..255. A8R8G8B8 volume texture, n x n x n, no mips."""
    DDSD_CAPS, DDSD_HEIGHT, DDSD_WIDTH, DDSD_PITCH, DDSD_PIXELFORMAT, DDSD_DEPTH = 0x1, 0x2, 0x4, 0x8, 0x1000, 0x800000
    DDPF_ALPHAPIXELS, DDPF_RGB = 0x1, 0x40
    DDSCAPS_COMPLEX, DDSCAPS_TEXTURE = 0x8, 0x1000
    DDSCAPS2_VOLUME = 0x200000
    header = struct.pack('<4s7I44x', b'DDS ', 124,
                         DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT | DDSD_DEPTH,
                         n, n, n * 4, n, 0)
    header += struct.pack('<8I', 32, DDPF_RGB | DDPF_ALPHAPIXELS, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    header += struct.pack('<4I4x', DDSCAPS_COMPLEX | DDSCAPS_TEXTURE, DDSCAPS2_VOLUME, 0, 0)
    assert len(header) == 128
    data = bytearray()
    for b in range(n):          # depth = blue
        for g in range(n):      # rows = green
            for r in range(n):  # columns = red
                R, G, B = texel(r, g, b)
                data += bytes((B, G, R, 255))
    with open(path, 'wb') as f:
        f.write(header)
        f.write(data)


def write_png_rgb(path, width, height, pixel):
    """Minimal PNG writer (no Pillow needed). pixel(x, y) -> (R, G, B)."""
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw += bytes(pixel(x, y))

    def chunk(tag, body):
        return struct.pack('>I', len(body)) + tag + body + struct.pack('>I', zlib.crc32(tag + body) & 0xFFFFFFFF)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
    png += chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(png)


def neutral(n, out_dir):
    v = lambda i: round(i * 255 / (n - 1))
    os.makedirs(out_dir, exist_ok=True)
    dds = os.path.join(out_dir, 'neutral_%d.dds' % n)
    png = os.path.join(out_dir, 'neutral_%d_strip.png' % n)
    write_volume_dds(dds, n, lambda r, g, b: (v(r), v(g), v(b)))
    write_png_rgb(png, n * n, n, lambda x, y: (v(x % n), v(y), v(x // n)))
    print('wrote', dds)
    print('wrote', png)


def convert(strip_path, dds_path):
    try:
        from PIL import Image
    except ImportError:
        sys.exit('Converting a strip needs Pillow: pip install pillow')
    img = Image.open(strip_path).convert('RGB')
    w, h = img.size
    n = h
    if w != n * n:
        sys.exit('Expected a strip of N*N x N pixels (e.g. 1024x32), got %dx%d' % (w, h))
    px = img.load()
    write_volume_dds(dds_path, n, lambda r, g, b: px[b * n + r, g])
    print('wrote %s (%dx%dx%d)' % (dds_path, n, n, n))


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) == 3 and a[0] == '--neutral':
        neutral(int(a[1]), a[2])
    elif len(a) == 2:
        convert(a[0], a[1])
    else:
        sys.exit(__doc__)
