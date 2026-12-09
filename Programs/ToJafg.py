#!/usr/bin/env python3
# Copyright mzoesch. All rights reserved.
#
# Turns the maps of a downloaded pbr material into the textures that the material subsystem finds next to a pbr.json
# (see LPbrMaterialTemplate::TextureBindings): Renames them to their names in Jafg (Albedo_2k.png, Normal_2k.png, ...)
# and combines the ones that a material holds in one map with CombineArm.py, CombineAnisotropy.py and
# CombineSpecular.py (e.g., Ao_2k.png, Roughness_2k.png and Metallic_2k.png into Arm_2k.png).
#
# Usage:
#   python3 ToJafg.py <directory> [--dry-run] [--half-turn] [--force]
#
# The names of the maps can be about anything that the usual sources give them (Poly Haven, ambientCG, FreePBR,
# Megascans, Poliigon, ...): A name is split into words (cotton_jersey_nor_gl_2k.png is cotton, jersey, nor, gl;
# Metal053C_2K-PNG_NormalGL.png is metal, 053, c, png, normal, gl), the words of the asset name that all maps in the
# directory start with are dropped, and the last words that name a map say which one it is (diff / Color / BaseColor
# is the albedo, nor_gl / NormalGL the normal map, spec_ior the IOR level, ORM the arm map, ...; see MAPS for all of
# them). Maps that have their name in Jafg already (Albedo_2k.png, SpecIor_2k.png, ...) keep it.
#
# The maps can also be in a folder for each size in the directory, named like the size (1K/, 2K/, 4K/, ..., as
# Poliigon gives them). They are moved out of it into the directory, as the material subsystem finds them only next to
# the pbr.json. What is left in a folder (the .mtlx of Poliigon, a displacement map that is no png, ...) stays there,
# and a folder that is empty in the end is removed.
#
# The size (_2k, ...) is taken from the folder of the size that the map is in, or else from the name (_2k, _2K-PNG,
# ...), or else from the larger side of the png, rounded to 1k (2048x2050 is 2k). The material subsystem finds 1k, 2k,
# 4k and 8k.
#
# Maps that Jafg does not use (gloss, opacity, bump, ...), files that are no map (Preview.png, the base color Foo.png of a
# Foo.pbr.json, ...) and images that are no png (jpg, exr, ...) are left as they are. Of OpenGl and DirectX normal maps,
# one kind is used for all sizes if one kind is there for all (OpenGl first), as the DirectXNormals flag of the pbr.json
# is for all sizes. Else each size uses its OpenGl one, or its DirectX one if it has no OpenGl one.
#
# Nothing is renamed or written if something does not work out (two maps for the same name, a name that is taken, maps
# of different sizes to combine, ...). The maps are combined first (from their current names) and then renamed.
# Combined maps that exist already are kept, unless --force is given (a downloaded one, e.g., an arm map of Poly Haven,
# is always kept).
#
# In the end it writes a pbr.json with the parameters that the maps need (the material multiplies the maps with them,
# e.g., "base_color": [1.0, 1.0, 1.0] for an albedo map), if there is none yet (the material subsystem only finds the
# maps next to one). If there is one already, it only lists them.
#
# Requires numpy and pillow (python3 -m venv .venv && .venv/bin/pip install numpy pillow).

import argparse
import json
import math
import os
import re
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import CombineAnisotropy  # noqa: E402
import CombineArm  # noqa: E402
import CombineSpecular  # noqa: E402

#: The names of the maps in Jafg (lower case) to how they are spelled. Maps with these names are not renamed, they only
#: get a size if they have none.
NAMES: dict[str, str] = {name.lower(): name for name in (
    # The textures of the material subsystem (LPbrMaterialTemplate::ETextureType).
    "Albedo", "Normal", "Arm", "Emissive", "Specular", "Anisotropy", "ThinFilm", "Subsurface", "CoatNormal",
    "Shader0", "Shader1", "Shader2", "Shader3",
    # The maps that the Combine*.py scripts combine into them.
    "Ao", "Roughness", "Metallic", "MetallicRoughness", "AnisotropyRotation", "AnisotropyStrength",
    "SpecularColor", "SpecularWeight", "SpecIor",
    # Maps that are not used, but kept next to the others.
    "Displacement", "Height",
)}

#: Words that name a map (lower case, without separators) to its name in Jafg. NormalDx is a DirectX normal map.
MAPS: dict[str, str] = {
    **dict.fromkeys(("albedo", "alb", "diff", "diffuse", "diffusecolor", "col", "color", "colour", "basecolor",
                     "basecolour", "basecol"), "Albedo"),
    **dict.fromkeys(("normal", "nor", "nrm", "norm", "normalgl", "norgl", "nrmgl", "normgl", "normalogl", "norogl",
                     "normalopengl"), "Normal"),
    **dict.fromkeys(("normaldx", "nordx", "nrmdx", "normdx", "normaldirectx"), "NormalDx"),
    **dict.fromkeys(("arm", "orm", "occlusionroughnessmetallic"), "Arm"),
    **dict.fromkeys(("ao", "ambientocclusion", "occlusion", "occ"), "Ao"),
    **dict.fromkeys(("rough", "roughness", "rgh"), "Roughness"),
    **dict.fromkeys(("metal", "metallic", "metalness"), "Metallic"),
    **dict.fromkeys(("metallicroughness", "metalroughness", "metalrough"), "MetallicRoughness"),
    **dict.fromkeys(("emission", "emissive", "emit", "emissioncolor"), "Emissive"),
    **dict.fromkeys(("anisotropyrotation", "anisotropicrotation", "anisotropyangle", "anisorotation", "anisoangle"),
                    "AnisotropyRotation"),
    **dict.fromkeys(("anisotropystrength", "anisotropicstrength", "anisostrength", "anisotropyamount"),
                    "AnisotropyStrength"),
    **dict.fromkeys(("specior", "speciorlevel", "speculariorlevel", "iorlevel"), "SpecIor"),
    **dict.fromkeys(("specularcolor", "specularcolour", "speccolor", "speculartint", "spectint"), "SpecularColor"),
    **dict.fromkeys(("specularweight", "specweight"), "SpecularWeight"),
    **dict.fromkeys(("coatnormal", "clearcoatnormal"), "CoatNormal"),
    **dict.fromkeys(("disp", "displacement", "displace"), "Displacement"),
    **dict.fromkeys(("height", "heightmap"), "Height"),
}

#: Words that name a map which Jafg does not use (lower case, without separators) to why.
UNUSED: dict[str, str] = {
    **dict.fromkeys(("specular", "spec"), "a specular map of the specular / glossiness workflow, not a specular_color"),
    **dict.fromkeys(("gloss", "glossiness"), "glossiness, the inverted roughness"),
    **dict.fromkeys(("opacity", "alpha", "transparency"), "opacity, it would go into the alpha of the albedo"),
    **dict.fromkeys(("bump",), "bump map"),
    **dict.fromkeys(("cavity",), "cavity map"),
    **dict.fromkeys(("translucency", "transmission"), "translucency"),
    **dict.fromkeys(("fuzz", "sheen"), "fuzz / sheen"),
    **dict.fromkeys(("roughao",), "roughness and ambient occlusion in one map"),
    **dict.fromkeys(("anisotropy", "anisotropic", "aniso"),
                    "anisotropy without saying whether it is the rotation or the strength"),
}

#: Endings of words that are dropped when looking for a map ("normalmap" is "normal").
FILLERS = ("map", "texture", "tex")

#: Images that are no png. The textures of a material are pngs.
IMAGES = (".jpg", ".jpeg", ".exr", ".tif", ".tiff", ".tga", ".webp", ".bmp", ".hdr", ".psd")

#: E.g., "_2k" or "2K-PNG". Not after a digit, so that the 3k of 053k is no size.
SIZE = re.compile(r"(?<![0-9])(\d+)k(?![a-z0-9])", re.IGNORECASE)

#: A folder with the maps of one size, e.g., "2K" (Poliigon).
SIZE_FOLDER = re.compile(r"^(\d+)k$", re.IGNORECASE)

#: A name in Jafg, with or without a size: "Albedo_2k" or "Albedo".
JAFG_NAME = re.compile(r"^(?P<name>[a-z0-9]+?)(?:_(?P<size>\d+)k)?$", re.IGNORECASE)

#: The sizes that the material subsystem finds.
FOUND_SIZES = ("1", "2", "4", "8")

#: The scripts that combine maps and the name of the map that they write.
COMBINES = ((CombineArm, "Arm"), (CombineAnisotropy, "Anisotropy"), (CombineSpecular, "Specular"))


class Entry:
    """A png in the directory (or in a folder of a size in it) and what becomes of it."""

    def __init__(self, file: str):
        #: Its path relative to the directory: "Foo_Normal.png" or "2K/Foo_Normal.png".
        self.file = file
        #: Its name in Jafg (Albedo, ...), None if it is left as it is.
        self.name: str | None = None
        #: Its size, e.g., "2" for 2k.
        self.size: str | None = None
        #: Whether it had its name in Jafg already.
        self.jafg = False
        #: Whether it is a DirectX normal map.
        self.dx = False
        #: Why it is left as it is, or a note on its size.
        self.why = ""

    @property
    def final(self) -> str | None:
        """Its file name in the end, None if it is left as it is."""
        return f"{self.name}_{self.size}k.png" if self.name else None


def words(stem: str) -> list[str]:
    """The words of a name in lower case: "Metal053C_NormalGL" is metal, 053, c, normal, gl."""
    return [word.lower() for word in re.findall(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+|\d+", stem)]


def find_map(tokens: list[str], skip: int) -> str | None:
    """The last words that name a map (the longest if there are some), joined. Words that are only within the first
    skip words (the asset name) do not count."""
    for end in range(len(tokens), skip, -1):
        for start in range(end):
            joined = "".join(tokens[start:end])
            for key in (joined, *(joined.removesuffix(filler) for filler in FILLERS if joined.endswith(filler))):
                if key in MAPS or key in UNUSED:
                    return key
    return None


def size_of(path: str) -> tuple[str, str]:
    """The size of a png from its pixels (the larger side rounded to 1k) and a note if it is an odd one."""
    try:
        with Image.open(path) as image:
            w, h = image.size
    except OSError as e:
        sys.exit(f"error: [{path}]: {e}")
    k = int(max(w, h) / 1024 + 0.5)
    if k < 1:
        return "1", f"{w}x{h} is less than 1k, named 1k (the smallest size that the material subsystem finds)"
    if str(k) not in FOUND_SIZES:
        return str(k), f"{w}x{h}, the material subsystem finds only 1k, 2k, 4k and 8k"
    return str(k), f"{w}x{h}"


def size_folders(directory: str) -> dict[str, str]:
    """The folders in the directory that hold the maps of one size (1K, 2K, ... of Poliigon) to their size."""
    return {folder: str(int(match[1])) for folder in sorted(os.listdir(directory))
            if (match := SIZE_FOLDER.match(folder)) and os.path.isdir(os.path.join(directory, folder))}


def files_in(directory: str) -> list[str]:
    """The names of the files in a directory, sorted."""
    return sorted(file for file in os.listdir(directory) if os.path.isfile(os.path.join(directory, file)))


def scan(directory: str, folders: dict[str, str]) -> tuple[list[Entry], list[str]]:
    """The pngs of the directory and of its folders of a size (with what becomes of them) and the other images, which
    are left as they are. All as paths relative to the directory."""
    top = files_in(directory)
    templates = {file[:-len(".pbr.json")].lower() for file in top if file.lower().endswith(".pbr.json")}
    #: The files with the size of their folder (None for those directly in the directory).
    files: list[tuple[str, str | None]] = [(file, None) for file in top]
    for folder, size in folders.items():
        files += [(os.path.join(folder, file), size) for file in files_in(os.path.join(directory, folder))]
    entries: list[Entry] = []
    others: list[str] = []
    #: The words of the pngs that do not have their name in Jafg yet, without the size.
    tokens: dict[str, list[str]] = {}
    sizes: dict[str, str] = {}

    for file, folder_size in files:
        stem, extension = os.path.splitext(os.path.basename(file))
        if extension.lower() in IMAGES:
            others.append(file)
            continue
        if extension.lower() != ".png":
            continue
        entry = Entry(file)
        entries.append(entry)
        if folder_size is None and stem.lower() in templates:
            entry.why = f"the base color of {stem}.pbr.json"
            continue
        match = JAFG_NAME.match(stem)
        if match and match["name"].lower() in NAMES:
            entry.name = NAMES[match["name"].lower()]
            entry.size = folder_size or match["size"]
            entry.jafg = True
            continue
        sizes_in_name = list(SIZE.finditer(stem))
        if sizes_in_name:
            last = sizes_in_name[-1]
            sizes[file] = str(int(last[1]))
            stem = stem[:last.start()] + "_" + stem[last.end():]
        if folder_size:
            sizes[file] = folder_size
        tokens[file] = words(stem)

    # The asset name is what all maps that are not in Jafg yet start with (if they are not only different in size).
    distinct = {tuple(words_) for words_ in tokens.values() if find_map(words_, 0) is not None}
    prefix = os.path.commonprefix(list(distinct)) if len(distinct) >= 2 else ()

    for entry in entries:
        if entry.file not in tokens:
            continue
        key = find_map(tokens[entry.file], len(prefix))
        if key is None:
            entry.why = "no map"
        elif key in UNUSED:
            entry.why = UNUSED[key]
        else:
            entry.name = "Normal" if MAPS[key] == "NormalDx" else MAPS[key]
            entry.dx = MAPS[key] == "NormalDx"
            entry.size = sizes.get(entry.file)

    for entry in entries:
        if entry.name and entry.size is None:
            entry.size, entry.why = size_of(os.path.join(directory, entry.file))
    return entries, others


def resolve(directory: str, entries: list[Entry]) -> None:
    """Drops DirectX normal maps that have an OpenGl one, and exits if two maps get the same name or a name is taken."""
    # One kind of normal map for all sizes if there is one, as the DirectXNormals flag of the pbr.json is for all.
    gl = [entry for entry in entries if entry.name == "Normal" and not entry.dx]
    dx = [entry for entry in entries if entry.dx]
    gl_sizes = {entry.size for entry in gl}
    dx_sizes = {entry.size for entry in dx}
    if dx and not dx_sizes <= gl_sizes and gl_sizes <= dx_sizes and not any(entry.jafg for entry in gl):
        for entry in gl:
            entry.name = None
            entry.why = "an OpenGl normal map, but only DirectX ones are there for all sizes"
    else:
        for entry in dx:
            if entry.size in gl_sizes:
                entry.name = None
                entry.why = "a DirectX normal map, there is an OpenGl one of its size"

    finals: dict[str, list[Entry]] = {}
    for entry in entries:
        if entry.final:
            finals.setdefault(entry.final.lower(), []).append(entry)
    problems = [f"[{', '.join(entry.file for entry in same)}] would all be {same[0].final}"
                for same in finals.values() if len(same) > 1]
    for entry in entries:
        if not entry.final or entry.final == entry.file:
            continue
        target = os.path.join(directory, entry.final)
        if os.path.exists(target) and not os.path.samefile(target, os.path.join(directory, entry.file)):
            problems.append(f"[{entry.file}] would be {entry.final}, which exists already")
    if problems:
        sys.exit("error: Nothing was renamed:\n  " + "\n  ".join(problems))


def plan_combines(directory: str, entries: list[Entry], force: bool) -> tuple[list[tuple], list[str], list[str]]:
    """The combine jobs, from the maps by their current names to the combined map by its name in Jafg. And the combined
    maps that are kept: Those from another map (downloaded, ...) with which, and those that exist already."""
    by_final = {entry.final: entry for entry in entries if entry.final}
    jobs: list[tuple] = []
    kept: list[str] = []
    existing: list[str] = []
    for module, output_name in COMBINES:
        groups: dict[str, object] = {}
        for final, entry in sorted(by_final.items()):
            match = module.MAP_NAME.match(final)
            if not match or match["kind"].lower() not in module.KINDS:
                continue
            output = f"{output_name}_{match['size']}k.png"
            if output in by_final:
                there = by_final[output]
                if not there.jafg or there.file != output:
                    # Downloaded, or renamed after combining (which would replace the combined one).
                    kept.append(f"{output} (from {there.file})")
                    continue
                if not force:
                    existing.append(output)
                    continue
            if output not in groups:
                groups[output] = module.Job(os.path.join(directory, output))
            groups[output].add(os.path.join(directory, entry.file), module.KINDS[match["kind"].lower()])
        jobs.extend((module, job) for job in groups.values())
    return jobs, sorted(set(kept)), sorted(set(existing))


def arm_has_metalness(path: str) -> bool:
    """Whether the metalness (b) of an arm map is not 1 everywhere."""
    with Image.open(path) as image:
        return len(image.getbands()) >= 3 and image.getchannel(2).getextrema()[0] < 255


def needs(directory: str, entries: list[Entry], combined: set[str]) -> list[tuple[str, object, str]]:
    """The parameters of the pbr.json that the maps need, as (key, value, why). The value is None if it cannot be told."""
    names = {entry.name for entry in entries if entry.name} | combined
    downloaded_arm = any(entry.name == "Arm" and not entry.jafg for entry in entries)
    kept_arms = [entry for entry in entries if entry.name == "Arm" and entry.jafg]
    result: list[tuple[str, object, str]] = []
    if "Albedo" in names:
        result.append(("base_color", [1.0, 1.0, 1.0], "the albedo map is multiplied with it, 0.8 by default"))
    if names & {"Metallic", "MetallicRoughness"} or downloaded_arm:
        result.append(("base_metalness", 1, "the arm map holds the metalness"))
    elif "Arm" in combined:
        result.append(("base_metalness", 0, "the arm map has no metalness, its b is 1 everywhere"))
    elif kept_arms:
        smallest = min(kept_arms, key=lambda entry: int(entry.size))
        if arm_has_metalness(os.path.join(directory, smallest.file)):
            result.append(("base_metalness", 1, "the arm map holds the metalness"))
        else:
            result.append(("base_metalness", None, "1 if the material is a metal, else 0, the default: The metalness (b) "
                                                   "of the arm map is 1 everywhere, as if it was combined without one"))
    if "SpecIor" in names:
        result.append(("specular_weight", 2, "the specular map holds the IOR level, which is half the weight"))
    if names & {"Roughness", "MetallicRoughness"} or downloaded_arm or kept_arms:
        result.append(("specular_roughness", 1, "the arm map holds the roughness"))
    if names & {"Anisotropy", "AnisotropyRotation", "AnisotropyStrength"}:
        result.append(("specular_roughness_anisotropy", 1, "it is 0 by default, the anisotropy map holds the strength"))
    if "Emissive" in names:
        result.append(("emission_luminance", 1.0, "it is 0 by default and multiplied with the emissive map, raise it "
                                                  "for a brighter emission"))
    dx = sorted({entry.size for entry in entries if entry.dx and entry.name}, key=int)
    gl = sorted({entry.size for entry in entries if entry.name == "Normal" and not entry.dx}, key=int)
    if dx and gl:
        result.append(("flags", None, f'"DirectXNormals" is for all sizes, but the normal maps of {"k, ".join(dx)}k '
                                      f'are DirectX ones and those of {"k, ".join(gl)}k OpenGl ones'))
    elif dx:
        result.append(("flags", "DirectXNormals", "the normal maps are DirectX ones"))
    return result


def pbr_json(fields: dict[str, object]) -> str:
    """A pbr.json with the fields, written like the others (four spaces, arrays in one line)."""
    lines = [f'    "{key}": {json.dumps(value)}' for key, value in fields.items()]
    return "{\n" + ",\n".join(lines) + ("\n" if lines else "") + "}\n"


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Renames the maps of a downloaded pbr material to their names in Jafg (Albedo_2k.png, ...) and "
                    "combines them into the arm, anisotropy and specular maps. See the top of this file for more.")
    parser.add_argument("directory", help="The material: Its maps (and its pbr.json).")
    parser.add_argument("-n", "--dry-run", action="store_true", help="Only show what would happen.")
    parser.add_argument("--half-turn", action="store_true",
                        help="An anisotropy rotation of 1 is half a circle, not a full one (see CombineAnisotropy.py).")
    parser.add_argument("-f", "--force", action="store_true", help="Combine maps again that exist already.")
    args = parser.parse_args()
    if not os.path.isdir(args.directory):
        parser.error(f"[{args.directory}] is not a directory.")
    directory = args.directory

    # Check everything before writing anything.
    folders = size_folders(directory)
    entries, others = scan(directory, folders)
    resolve(directory, entries)
    jobs, kept, existing = plan_combines(directory, entries, args.force)
    for module, job in jobs:
        module.check(job)

    renames = [entry for entry in entries if entry.final and entry.final != entry.file]
    print("Rename:" if renames else "Rename: Nothing")
    for entry in renames:
        print(f"  {entry.file} -> {entry.final}" + (f" ({entry.why})" if entry.why else ""))
    unchanged = [entry.file for entry in entries if entry.final == entry.file]
    if unchanged:
        print("Keep: " + ", ".join(unchanged))
    for entry in entries:
        if not entry.final:
            print(f"Leave: {entry.file} ({entry.why})")
    for file in others:
        print(f"Leave: {file} (no png)")
    # The folders of a size that only hold maps that are moved out of them.
    moved = {entry.file for entry in renames}
    emptied = [folder for folder in folders
               if all(os.path.join(folder, file) in moved for file in os.listdir(os.path.join(directory, folder)))]
    for folder in emptied:
        print(f"Remove: {folder}/ (empty in the end)")
    if kept:
        print("Not combined (there is a map for them already): " + ", ".join(kept))
    if existing:
        print("Not combined again (--force does): " + ", ".join(existing))

    print("Combine:" if jobs else "Combine: Nothing")
    turn = math.pi if args.half_turn else 2 * math.pi
    for module, job in jobs:
        if args.dry_run:
            sources = [source if isinstance(source, str) else source[0] for source in job.sources.values()]
            print(f"  {os.path.basename(job.output)} from " + ", ".join(os.path.relpath(path, directory) for path in sources))
        elif module is CombineAnisotropy:
            module.run(job, turn)
        else:
            module.run(job)

    if not args.dry_run:
        for entry in renames:
            os.rename(os.path.join(directory, entry.file), os.path.join(directory, entry.final))
        for folder in emptied:
            os.rmdir(os.path.join(directory, folder))

    combined = {name for module, name in COMBINES for m, _ in jobs if m is module}
    required = needs(directory, entries, combined)
    has_pbr_json = any(file.lower() == "pbr.json" or file.lower().endswith(".pbr.json") for file in os.listdir(directory))
    if has_pbr_json:
        if required:
            print("The pbr.json multiplies the maps with its parameters, so it needs:")
        for key, value, why in required:
            print(f'  "{key}": {why}' if value is None else f'  "{key}": {json.dumps(value)} ({why})')
    elif any(entry.name for entry in entries):
        # The material subsystem only finds the maps next to a pbr.json.
        print(("Would write" if args.dry_run else "Write") + " pbr.json (there is none yet):")
        for key, value, why in required:
            print(f'  "{key}" is left out: {why}' if value is None else f'  "{key}": {json.dumps(value)} ({why})')
        if not args.dry_run:
            fields = {key: value for key, value, _ in required if value is not None}
            with open(os.path.join(directory, "pbr.json"), "w", encoding="utf-8", newline="\n") as file:
                file.write(pbr_json(fields))
    if args.dry_run:
        print("Dry run: Nothing was renamed or written.")


if __name__ == "__main__":
    main()
