r"""Real-ESRGAN x4plus on one picture, tiled (a build tool for make_bolts.py: nothing of it ships; Real-ESRGAN is BSD-3).

Run with the ComfyUI venv python (ROCm torch + spandrel), see F:\test\upscale\upscale_rocm.py:
    "F:\test\AI Work Space\ComfyUI\venv\Scripts\python.exe" upscale_tiles.py in.npy out.npy
in.npy = uint8 H x W x 3 (RGB); out.npy = uint8 4H x 4W x 3.  512 px tiles with 32 px overlap, blended with a linear ramp.
"""
import sys
import numpy as np
import torch
from spandrel import ModelLoader

MODEL = r"F:\test\AI Work Space\ComfyUI\models\upscale_models\RealESRGAN_x4plus.pth"
TILE, PAD = 512, 32


def main(src, dst):
    img = np.load(src)
    H, W, _ = img.shape
    model = ModelLoader().load_from_file(MODEL).model.eval().half().cuda()
    out = np.zeros((H * 4, W * 4, 3), np.float32)
    wsum = np.zeros((H * 4, W * 4, 1), np.float32)
    step = TILE - 2 * PAD
    ys = list(range(0, max(H - 2 * PAD, 1), step)) or [0]
    xs = list(range(0, max(W - 2 * PAD, 1), step)) or [0]
    for y0 in ys:
        for x0 in xs:
            ya, yb = max(0, y0 - PAD), min(H, y0 + step + PAD)
            xa, xb = max(0, x0 - PAD), min(W, x0 + step + PAD)
            t = torch.from_numpy(img[ya:yb, xa:xb]).cuda().permute(2, 0, 1)[None].half().div_(255)
            with torch.inference_mode():
                y = model(t).float().clamp_(0, 1)[0].permute(1, 2, 0).mul(255).cpu().numpy()
            h, w, _ = y.shape
            ry = np.minimum(np.arange(h), h - 1 - np.arange(h)) + 1.0
            rx = np.minimum(np.arange(w), w - 1 - np.arange(w)) + 1.0
            ramp = np.minimum(np.minimum.outer(ry, rx), PAD * 4.0)[..., None]
            out[ya * 4:yb * 4, xa * 4:xb * 4] += y * ramp
            wsum[ya * 4:yb * 4, xa * 4:xb * 4] += ramp
            del t
    np.save(dst, np.clip(out / np.maximum(wsum, 1e-6), 0, 255).round().astype(np.uint8))
    print("upscaled", src, (H, W), "->", (H * 4, W * 4))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
