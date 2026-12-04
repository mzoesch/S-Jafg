#!/usr/bin/env python3
# Copyright mzoesch. All rights reserved.
#
# Combines an ambient occlusion, a roughness and a metallic map into an arm map (r: Ambient occlusion, g: Roughness,
# b: Metallic), the one map of a pbr material that holds all three (see LPbrMaterialTemplate::ETextureType::Arm).
#
# Usage:
#   python3 CombineArm.py <directory> [--force]
#       Combines the maps of each size in the directory, named like the textures that the material subsystem finds next
#       to a pbr.json (e.g., Materials/MetalPlates001 of Jgc): Ao_2k.png, Roughness_2k.png and Metallic_2k.png become
#       Arm_2k.png. Maps without a size (Roughness.png, ...) become Arm.png. The names are not case-sensitive, and
#       AmbientOcclusion / Occlusion for Ao and Metalness for Metallic are fine too.
#   python3 CombineArm.py [--ao <png>] [--roughness <png>] [--metallic <png>] [--metallic-roughness <png>] \
#                         --output <png> [--force]
#       Combines the given maps.
#
# Every map is optional, but at least one has to be there. A missing map is 1 everywhere: The material multiplies the
# channels of the arm map with its parameters (specular_roughness, base_metalness, ...), so without a map they apply as
# they are. A MetallicRoughness map is one of glTF: Roughness in its green and metalness in its blue channel (its red
# channel is ignored). It cannot be combined with a Roughness or a Metallic map.
#
# All maps of one arm map have to be the same size. Maps with more than one channel (gray saved as rgb, ...) give their
# first channel. The values are copied as they are, with no color conversion, as all of them are linear data. The arm
# map is an 8 bit rgb png (16 bit maps are rounded). It is not overwritten if it exists, unless --force is given.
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

#: The channels of the arm map, in order.
CHANNELS = ("ao", "roughness", "metallic")

#: Names of the maps in a directory (lower case) to what they hold: The channels of the arm map and where each one is
#: in the map.
KINDS: dict[str, dict[str, int]] = {
    "ao":                {"ao": 0},
    "ambientocclusion":  {"ao": 0},
    "occlusion":         {"ao": 0},
    "roughness":         {"roughness": 0},
    "metallic":          {"metallic": 0},
    "metalness":         {"metallic": 0},
    "metallicroughness": {"roughness": 1, "metallic": 2},
}

#: E.g., "Roughness_2k.png" or "Roughness.png".
MAP_NAME = re.compile(r"^(?P<kind>[a-z]+)(?:_(?P<size>\d+)k)?\.png$", re.IGNORECASE)


class Job:
    """One arm map to write: For each of its channels the map and the channel in it, if there is one."""

    def __init__(self, output: str):
        self.output = output
        self.sources: dict[str, tuple[str, int]] = {}

    def add(self, path: str, channels: dict[str, int]) -> None:
        for name, channel in channels.items():
            if name in self.sources:
                sys.exit(f"error: [{self.output}]: Both [{self.sources[name][0]}] and [{path}] give the {name}.")
            self.sources[name] = (path, channel)


def describe(path: str) -> tuple[tuple[int, int], int]:
    """The size of a map and how many channels it has (without reading the pixels)."""
    try:
        with Image.open(path) as image:
            return image.size, 3 if image.mode in ("P", "PA") else len(image.getbands())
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
    """Exits if the maps of the job are not the same size or lack a channel that they should give."""
    sizes: dict[str, tuple[int, int]] = {}
    for path, channel in job.sources.values():
        size, bands = describe(path)
        if channel >= bands:
            sys.exit(f"error: [{path}]: Has {bands} channel(s), but the arm map needs channel {channel} of it.")
        sizes[path] = size
    if len(set(sizes.values())) > 1:
        listing = ", ".join(f"[{path}] is {w}x{h}" for path, (w, h) in sizes.items())
        sys.exit(f"error: [{job.output}]: The maps are not the same size: {listing}.")


def run(job: Job) -> None:
    maps = {path: load(path) for path, _ in job.sources.values()}
    shape = next(iter(maps.values())).shape[:2]
    arm = np.full((*shape, len(CHANNELS)), 255, dtype=np.uint8)
    for index, name in enumerate(CHANNELS):
        if name in job.sources:
            path, channel = job.sources[name]
            arm[..., index] = maps[path][..., channel]
    Image.fromarray(arm).save(job.output)

    def source(name: str) -> str:
        if name not in job.sources:
            return "1"
        path, channel = job.sources[name]
        return os.path.basename(path) + (f".{'rgba'[channel]}" if channel else "")
    print(f"{job.output} ({shape[1]}x{shape[0]}): " + ", ".join(f"{name} = {source(name)}" for name in CHANNELS))


def from_directory(directory: str) -> list[Job]:
    """One job for each size of the maps in the directory."""
    found: dict[str | None, dict[str, str]] = {}
    for file in sorted(os.listdir(directory)):
        match = MAP_NAME.match(file)
        if not match or match["kind"].lower() not in KINDS:
            continue
        kind = match["kind"].lower()
        size = match["size"]
        maps = found.setdefault(size, {})
        if kind in maps:
            sys.exit(f"error: [{directory}]: Both [{maps[kind]}] and [{file}] are a {kind} map.")
        maps[kind] = file

    if not found:
        sys.exit(f"error: [{directory}]: There are no maps to combine (e.g., Ao_2k.png, Roughness_2k.png, "
                 f"Metallic_2k.png or MetallicRoughness_2k.png).")

    jobs = []
    for size, maps in sorted(found.items(), key=lambda item: int(item[0] or 0)):
        job = Job(os.path.join(directory, f"Arm_{size}k.png" if size else "Arm.png"))
        for kind, file in maps.items():
            job.add(os.path.join(directory, file), KINDS[kind])
        jobs.append(job)
    return jobs


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Combines ambient occlusion (r), roughness (g) and metallic (b) maps into an arm map. Missing maps "
                    "are 1. See the top of this file for more.")
    parser.add_argument("directory", nargs="?", help="Combines the maps of each size in it (Ao_2k.png, ...).")
    parser.add_argument("--ao", help="Ambient occlusion map.")
    parser.add_argument("--roughness", help="Roughness map.")
    parser.add_argument("--metallic", help="Metallic map.")
    parser.add_argument("--metallic-roughness", help="glTF map with roughness in green and metalness in blue.")
    parser.add_argument("-o", "--output", help="Arm map to write (only without a directory).")
    parser.add_argument("-f", "--force", action="store_true", help="Overwrite existing arm maps.")
    args = parser.parse_args()

    files = {"ao": args.ao, "roughness": args.roughness, "metallic": args.metallic,
             "metallicroughness": args.metallic_roughness}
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
            parser.error("Give the arm map to write with --output.")
        job = Job(args.output)
        for kind, path in files.items():
            if path:
                job.add(path, KINDS[kind])
        jobs = [job]

    # Check everything before writing anything.
    existing = [job.output for job in jobs if os.path.exists(job.output)]
    if existing and not args.force:
        sys.exit("error: Exists already (give --force to overwrite): " + ", ".join(f"[{path}]" for path in existing))
    for job in jobs:
        check(job)

    for job in jobs:
        run(job)


if __name__ == "__main__":
    main()
