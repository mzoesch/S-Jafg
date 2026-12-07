#!/usr/bin/env python3
# Copyright mzoesch. All rights reserved.
#
# Combines an anisotropy rotation and an anisotropy strength map into an anisotropy map (rg: Direction in tangent space,
# mapped from [-1,1] to [0,1], b: Strength), the one map of a pbr material that holds both (see
# LPbrMaterialTemplate::ETextureType::Anisotropy). It is laid out like the texture of KHR_materials_anisotropy.
#
# Usage:
#   python3 CombineAnisotropy.py <directory> [--half-turn] [--force]
#       Combines the maps of each size in the directory, named like the textures that the material subsystem finds next
#       to a pbr.json (e.g., Materials/Cotton of Jgc): AnisotropyRotation_2k.png and AnisotropyStrength_2k.png become
#       Anisotropy_2k.png. Maps without a size (AnisotropyRotation.png, ...) become Anisotropy.png. The names are not
#       case-sensitive, and AnisotropicRotation / AnisotropyAngle for AnisotropyRotation and AnisotropicStrength /
#       Anisotropic for AnisotropyStrength are fine too.
#   python3 CombineAnisotropy.py [--rotation <png>] [--strength <png>] --output <png> [--half-turn] [--force]
#       Combines the given maps.
#
# A rotation map turns the direction from the tangent towards the bitangent, with 1 going full circle (Blender's
# "Anisotropic Rotation", the maps of Poly Haven are made for it). Give --half-turn for maps where 1 is half a circle.
# The direction is computed with the full precision of the map (16 bit) and only then rounded to 8 bit. A strength map
# is the specular_roughness_anisotropy (Blender's "Anisotropic", which has the same parameterization as OpenPBR) and
# copied as it is.
#
# Every map is optional, but at least one has to be there. A missing rotation is 0 (the direction is the tangent) and a
# missing strength is 1. The material multiplies the strength with its specular_roughness_anisotropy, which is 0 by
# default: Set it to 1 in the pbr.json, else the anisotropy map does nothing.
#
# All maps of one anisotropy map have to be the same size. Maps with more than one channel (gray saved as rgb, ...) give
# their first channel. The values are linear data, so there is no color conversion. The anisotropy map is an 8 bit rgb
# png. It is not overwritten if it exists, unless --force is given.
#
# Requires numpy and pillow (python3 -m venv .venv && .venv/bin/pip install numpy pillow).

import argparse
import math
import os
import re
import sys

import numpy as np
from PIL import Image

#: Textures of the content can be large (16k), and they are trusted.
Image.MAX_IMAGE_PIXELS = None

#: The maps that make up an anisotropy map.
CHANNELS = ("rotation", "strength")

#: Names of the maps in a directory (lower case) to what they hold.
KINDS: dict[str, str] = {
    "anisotropyrotation":  "rotation",
    "anisotropicrotation": "rotation",
    "anisotropyangle":     "rotation",
    "anisotropystrength":  "strength",
    "anisotropicstrength": "strength",
    "anisotropic":         "strength",
}

#: E.g., "AnisotropyRotation_2k.png" or "AnisotropyRotation.png".
MAP_NAME = re.compile(r"^(?P<kind>[a-z]+)(?:_(?P<size>\d+)k)?\.png$", re.IGNORECASE)


class Job:
    """One anisotropy map to write: The map of each thing it holds, if there is one."""

    def __init__(self, output: str):
        self.output = output
        self.sources: dict[str, str] = {}

    def add(self, path: str, name: str) -> None:
        if name in self.sources:
            sys.exit(f"error: [{self.output}]: Both [{self.sources[name]}] and [{path}] give the {name}.")
        self.sources[name] = path


def describe(path: str) -> tuple[int, int]:
    """The size of a map (without reading the pixels)."""
    try:
        with Image.open(path) as image:
            return image.size
    except OSError as e:
        sys.exit(f"error: [{path}]: {e}")


def load(path: str) -> np.ndarray:
    """The first channel of a map as height x width of float32 in [0,1], with the full precision of the map."""
    with Image.open(path) as image:
        if image.mode.startswith("I"):
            # 16 bit gray.
            return np.clip(np.asarray(image).astype(np.float32), 0, 65535) / 65535
        if image.mode not in ("L", "LA", "RGB", "RGBA"):
            image = image.convert("RGB")
        data = np.asarray(image)
    data = data.reshape(data.shape[0], data.shape[1], -1)
    return data[..., 0].astype(np.float32) / 255


def quantize(data: np.ndarray) -> np.ndarray:
    """Values in [0,1] as uint8."""
    return np.rint(np.clip(data, 0, 1) * 255).astype(np.uint8)


def check(job: Job) -> None:
    """Exits if the maps of the job are not the same size."""
    sizes = {path: describe(path) for path in job.sources.values()}
    if len(set(sizes.values())) > 1:
        listing = ", ".join(f"[{path}] is {w}x{h}" for path, (w, h) in sizes.items())
        sys.exit(f"error: [{job.output}]: The maps are not the same size: {listing}.")


def run(job: Job, turn: float) -> None:
    """Writes the anisotropy map. The turn is the angle (radians) of a rotation of 1."""
    maps = {name: load(path) for name, path in job.sources.items()}
    shape = next(iter(maps.values())).shape
    anisotropy = np.empty((*shape, 3), dtype=np.uint8)
    # The rotation of 0 if there is no map: The tangent, (1, 0).
    angle = maps["rotation"] * np.float32(turn) if "rotation" in maps else np.zeros(shape, dtype=np.float32)
    anisotropy[..., 0] = quantize(np.cos(angle) * 0.5 + 0.5)
    anisotropy[..., 1] = quantize(np.sin(angle) * 0.5 + 0.5)
    anisotropy[..., 2] = quantize(maps["strength"]) if "strength" in maps else 255
    Image.fromarray(anisotropy).save(job.output)

    def source(name: str, otherwise: str) -> str:
        return os.path.basename(job.sources[name]) if name in job.sources else otherwise
    circle = "full" if turn == 2 * math.pi else "half"
    print(f"{job.output} ({shape[1]}x{shape[0]}): direction = {source('rotation', 'tangent')} "
          f"(1 is a {circle} circle), strength = {source('strength', '1')}")


def from_directory(directory: str) -> list[Job]:
    """One job for each size of the maps in the directory."""
    found: dict[str | None, dict[str, str]] = {}
    for file in sorted(os.listdir(directory)):
        match = MAP_NAME.match(file)
        if not match or match["kind"].lower() not in KINDS:
            continue
        name = KINDS[match["kind"].lower()]
        size = match["size"]
        maps = found.setdefault(size, {})
        if name in maps:
            sys.exit(f"error: [{directory}]: Both [{maps[name]}] and [{file}] are a {name} map.")
        maps[name] = file

    if not found:
        sys.exit(f"error: [{directory}]: There are no maps to combine (e.g., AnisotropyRotation_2k.png or "
                 f"AnisotropyStrength_2k.png).")

    jobs = []
    for size, maps in sorted(found.items(), key=lambda item: int(item[0] or 0)):
        job = Job(os.path.join(directory, f"Anisotropy_{size}k.png" if size else "Anisotropy.png"))
        for name, file in maps.items():
            job.add(os.path.join(directory, file), name)
        jobs.append(job)
    return jobs


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Combines anisotropy rotation (rg, as a direction) and strength (b) maps into an anisotropy map. "
                    "A missing rotation is 0, a missing strength is 1. See the top of this file for more.")
    parser.add_argument("directory", nargs="?", help="Combines the maps of each size in it (AnisotropyRotation_2k.png, ...).")
    parser.add_argument("--rotation", help="Anisotropy rotation map (1 is a full circle).")
    parser.add_argument("--strength", help="Anisotropy strength map.")
    parser.add_argument("-o", "--output", help="Anisotropy map to write (only without a directory).")
    parser.add_argument("--half-turn", action="store_true", help="A rotation of 1 is half a circle, not a full one.")
    parser.add_argument("-f", "--force", action="store_true", help="Overwrite existing anisotropy maps.")
    args = parser.parse_args()

    files = {"rotation": args.rotation, "strength": args.strength}
    if args.directory is not None:
        if any(files.values()) or args.output:
            parser.error("Give either a directory or the maps and an output, not both.")
        if not os.path.isdir(args.directory):
            parser.error(f"[{args.directory}] is not a directory.")
        jobs = from_directory(args.directory)
    else:
        if not any(files.values()):
            parser.error("Give a directory, or at least one map and an output.")
        if not args.output:
            parser.error("Give the anisotropy map to write with --output.")
        job = Job(args.output)
        for name, path in files.items():
            if path:
                job.add(path, name)
        jobs = [job]

    # Check everything before writing anything.
    existing = [job.output for job in jobs if os.path.exists(job.output)]
    if existing and not args.force:
        sys.exit("error: Exists already (give --force to overwrite): " + ", ".join(f"[{path}]" for path in existing))
    for job in jobs:
        check(job)

    turn = math.pi if args.half_turn else 2 * math.pi
    for job in jobs:
        run(job, turn)
    print("Set specular_roughness_anisotropy to 1 in the pbr.json: It is multiplied with the strength and 0 by default.")


if __name__ == "__main__":
    main()
