#!/usr/bin/env python3
# Copyright mzoesch. All rights reserved.
#
# Combines a specular color and a specular weight (or IOR level) map into a specular map (rgb: specular_color,
# a: specular_weight), the one map of a pbr material that holds both (see LPbrMaterialTemplate::ETextureType::Specular).
#
# Usage:
#   python3 CombineSpecular.py <directory> [--force]
#       Combines the maps of each size in the directory, named like the textures that the material subsystem finds next
#       to a pbr.json (e.g., Materials/Cotton of Jgc): SpecularColor_2k.png and SpecIor_2k.png become Specular_2k.png.
#       Maps without a size (SpecIor.png, ...) become Specular.png. The names are not case-sensitive, and SpecColor /
#       SpecularTint / SpecTint for SpecularColor, SpecWeight for SpecularWeight and SpecIorLevel / SpecularIorLevel /
#       IorLevel for SpecIor are fine too.
#   python3 CombineSpecular.py [--color <png>] [--weight <png>] [--ior-level <png>] --output <png> [--force]
#       Combines the given maps.
#
# A SpecIor map is Blender's "IOR Level" (the maps of Poly Haven are made for it, their glTFs use it as the
# KHR_materials_specular texture): 0.5 keeps the reflectance of the specular_ior, 0 removes it and 1 doubles it. That is
# half the specular_weight. The weight can be more than 1 but the map cannot, so the IOR level is copied as it is: Set
# specular_weight to 2 in the pbr.json to get the weight back. It cannot be combined with a SpecularWeight map, which is
# the specular_weight itself and copied as it is (with specular_weight 1 in the pbr.json).
#
# Every map is optional, but at least one has to be there. A missing map is 1 everywhere (white for the color): The
# material multiplies the channels of the specular map with its specular_color and specular_weight, so without a map
# they apply as they are.
#
# All maps of one specular map have to be the same size. A color map in gray is used for all three channels, and a
# weight map with more than one channel (gray saved as rgb, ...) gives its first channel. The values are copied as they
# are, with no color conversion: The color is stored as srgb (as color maps are), the weight is linear. The specular
# map is an 8 bit rgba png (16 bit maps are rounded). It is not overwritten if it exists, unless --force is given.
#
# Requires numpy and pillow (python3 -m venv .venv && .venv/bin/pip install numpy pillow).

import argparse
import os
import re
import sys

import numpy as np
from PIL import Image

#: Textures of the content can be large (16k), and they are trusted.
Image.MAX_IMAGE_PIXELS = None

#: Names of the maps in a directory (lower case) to what they hold.
KINDS: dict[str, str] = {
    "specularcolor":    "color",
    "speccolor":        "color",
    "speculartint":     "color",
    "spectint":         "color",
    "specularweight":   "weight",
    "specweight":       "weight",
    "specior":          "iorlevel",
    "speciorlevel":     "iorlevel",
    "speculariorlevel": "iorlevel",
    "iorlevel":         "iorlevel",
}

#: What each kind of map gives of the specular map.
GIVES: dict[str, str] = {"color": "color", "weight": "weight", "iorlevel": "weight"}

#: E.g., "SpecIor_2k.png" or "SpecIor.png".
MAP_NAME = re.compile(r"^(?P<kind>[a-z]+)(?:_(?P<size>\d+)k)?\.png$", re.IGNORECASE)


class Job:
    """One specular map to write: For the color and the weight the map and its kind, if there is one."""

    def __init__(self, output: str):
        self.output = output
        self.sources: dict[str, tuple[str, str]] = {}

    def add(self, path: str, kind: str) -> None:
        name = GIVES[kind]
        if name in self.sources:
            sys.exit(f"error: [{self.output}]: Both [{self.sources[name][0]}] and [{path}] give the {name}.")
        self.sources[name] = (path, kind)

    def uses_ior_level(self) -> bool:
        return self.sources.get("weight", ("", ""))[1] == "iorlevel"


def describe(path: str) -> tuple[int, int]:
    """The size of a map (without reading the pixels)."""
    try:
        with Image.open(path) as image:
            return image.size
    except OSError as e:
        sys.exit(f"error: [{path}]: {e}")


def load(path: str) -> np.ndarray:
    """The channels of a map as height x width x channels of uint8."""
    with Image.open(path) as image:
        if image.mode.startswith("I"):
            # 16 bit gray.
            data = np.clip(np.asarray(image).astype(np.uint32), 0, 65535)
            data = ((data * 255 + 32767) // 65535).astype(np.uint8)
        else:
            if image.mode not in ("L", "LA", "RGB", "RGBA"):
                image = image.convert("RGB")
            data = np.asarray(image)
    return data.reshape(data.shape[0], data.shape[1], -1)


def check(job: Job) -> None:
    """Exits if the maps of the job are not the same size."""
    sizes = {path: describe(path) for path, _ in job.sources.values()}
    if len(set(sizes.values())) > 1:
        listing = ", ".join(f"[{path}] is {w}x{h}" for path, (w, h) in sizes.items())
        sys.exit(f"error: [{job.output}]: The maps are not the same size: {listing}.")


def run(job: Job) -> None:
    maps = {name: load(path) for name, (path, _) in job.sources.items()}
    shape = next(iter(maps.values())).shape[:2]
    specular = np.full((*shape, 4), 255, dtype=np.uint8)
    if "color" in maps:
        color = maps["color"]
        # Gray (with or without alpha) is the same in all three channels.
        specular[..., :3] = color[..., :3] if color.shape[2] >= 3 else color[..., :1]
    if "weight" in maps:
        specular[..., 3] = maps["weight"][..., 0]
    Image.fromarray(specular, "RGBA").save(job.output)

    def source(name: str) -> str:
        if name not in job.sources:
            return "1"
        path, kind = job.sources[name]
        return os.path.basename(path) + (" (IOR level)" if kind == "iorlevel" else "")
    print(f"{job.output} ({shape[1]}x{shape[0]}): color = {source('color')}, weight = {source('weight')}")


def from_directory(directory: str) -> list[Job]:
    """One job for each size of the maps in the directory."""
    found: dict[str | None, dict[str, str]] = {}
    for file in sorted(os.listdir(directory)):
        match = MAP_NAME.match(file)
        if not match or match["kind"].lower() not in KINDS:
            continue
        kind = KINDS[match["kind"].lower()]
        size = match["size"]
        maps = found.setdefault(size, {})
        if kind in maps:
            sys.exit(f"error: [{directory}]: Both [{maps[kind]}] and [{file}] are a {kind} map.")
        maps[kind] = file

    if not found:
        sys.exit(f"error: [{directory}]: There are no maps to combine (e.g., SpecularColor_2k.png, "
                 f"SpecularWeight_2k.png or SpecIor_2k.png).")

    jobs = []
    for size, maps in sorted(found.items(), key=lambda item: int(item[0] or 0)):
        job = Job(os.path.join(directory, f"Specular_{size}k.png" if size else "Specular.png"))
        for kind, file in maps.items():
            job.add(os.path.join(directory, file), kind)
        jobs.append(job)
    return jobs


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Combines specular color (rgb) and specular weight or IOR level (a) maps into a specular map. "
                    "Missing maps are 1. See the top of this file for more.")
    parser.add_argument("directory", nargs="?", help="Combines the maps of each size in it (SpecIor_2k.png, ...).")
    parser.add_argument("--color", help="Specular color (tint) map.")
    parser.add_argument("--weight", help="Specular weight map.")
    parser.add_argument("--ior-level", help="Blender's IOR level map (half the specular weight).")
    parser.add_argument("-o", "--output", help="Specular map to write (only without a directory).")
    parser.add_argument("-f", "--force", action="store_true", help="Overwrite existing specular maps.")
    args = parser.parse_args()

    files = {"color": args.color, "weight": args.weight, "iorlevel": args.ior_level}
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
            parser.error("Give the specular map to write with --output.")
        job = Job(args.output)
        for kind, path in files.items():
            if path:
                job.add(path, kind)
        jobs = [job]

    # Check everything before writing anything.
    existing = [job.output for job in jobs if os.path.exists(job.output)]
    if existing and not args.force:
        sys.exit("error: Exists already (give --force to overwrite): " + ", ".join(f"[{path}]" for path in existing))
    for job in jobs:
        check(job)

    for job in jobs:
        run(job)
    if any(job.uses_ior_level() for job in jobs):
        print("Set specular_weight to 2 in the pbr.json: The alpha holds the IOR level, which is half the weight.")


if __name__ == "__main__":
    main()
