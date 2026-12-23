"""Turns downloaded concrete scans into the textures the material reads.

Usage: python3 pack_scans.py <folder of scans> <output folder>

Each scan is a folder with diff.jpg, nor_dx.jpg, arm.jpg and disp.jpg. They come from
Poly Haven, whose scans are in the public domain (CC0): https://polyhaven.com/textures
The packed results are kept with the project, so this only runs again to change them.
"""

import sys
from multiprocessing import Pool
from pathlib import Path

import numpy as np
from PIL import Image

# Name here, name at Poly Haven, pixels, how much of its colour and contrast to keep.
SCANS = [
    ("Boards", "concrete_layers_02", 4096, 0.5, 1.15),
    ("UprightBoards", "concrete", 4096, 0.4, 0.75),
    ("Panels", "concrete_wall_008", 4096, 0.3, 1.2),
    ("Floor", "brushed_concrete", 2048, 0.35, 0.6),
]
MEAN = 0.27  # what bare concrete reflects
TINT = np.array([1.0, 0.982, 0.945])


def read(path, mode, size):
    image = Image.open(path).convert(mode)
    if image.size[0] != size:
        image = image.resize((size, size), Image.LANCZOS)
    return np.asarray(image, np.float32) / 255


def write(values, path):
    pixels = (np.clip(values, 0, 1) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(pixels).save(path, quality=94, subsampling=0)


def colour(srgb, saturation, contrast):
    linear = srgb**2.2
    gray = linear @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    # The scan's own cast goes; what differs from it, such as rust, stays.
    cast = linear.mean((0, 1)) / gray.mean()
    spots = linear / cast / np.maximum(gray, 1e-3)[..., None]
    shade = MEAN * (gray / gray.mean()) ** contrast
    shade *= MEAN / shade.mean()
    return (shade[..., None] * (1 + (spots - 1) * saturation) * TINT) ** (1 / 2.2)


def pack(job):
    (name, scan, size, saturation, contrast), source, target = job
    folder = source / scan
    write(colour(read(folder / "diff.jpg", "RGB", size), saturation, contrast),
          target / f"{name}_Color.jpg")
    write(read(folder / "nor_dx.jpg", "RGB", size), target / f"{name}_Normal.jpg")
    arm = read(folder / "arm.jpg", "RGB", size)
    height = read(folder / "disp.jpg", "L", size)
    low, high = np.percentile(height, [0.5, 99.5])
    surface = np.dstack([arm[..., 0], arm[..., 1], (height - low) / (high - low)])
    write(surface, target / f"{name}_Surface.jpg")
    return name


if __name__ == "__main__":
    source, target = Path(sys.argv[1]), Path(sys.argv[2])
    target.mkdir(parents=True, exist_ok=True)
    with Pool(len(SCANS)) as pool:
        for done in pool.imap(pack, [(s, source, target) for s in SCANS]):
            print(done)
