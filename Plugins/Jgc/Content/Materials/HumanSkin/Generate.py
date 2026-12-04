#!/usr/bin/env python3
# Copyright mzoesch. All rights reserved.
#
# Bakes the maps of the skin of the humanoid body (../../Rigged/Human/FacelessMale.glb) into this directory. They are
# drawn with Materials/Skin of Jafg: Content/Shaders/src/Skin.slang documents every channel and how it layers them with
# the parameters of a character (its age, its freckles, its moles, ...).
#
# Usage: python3 Generate.py [size]   (default 2048)
# Requires numpy. Every map is an 8 bit RGBA png with linear data, laid out in the texture coordinates of the body.
# Takes about a minute.
#
# Nothing is painted in texture space: Everything is evaluated at the position of each texel on the body in its rest
# pose (in meters, y up, the face looks along +z, the left of the body is +x). So noise, lines and spots continue across
# the seams of the texture coordinates, and they are as large on every part of the body, however much texture space it
# takes. Regions (the palms, the lips, the nails, ...) come from the skinning weights, the joints, and a few landmarks
# of the face (the eyes, the tip of the nose, the mouth) that are found on the mesh. A new body with other texture
# coordinates only needs to be baked again (the landmarks might need a look).
#
# The maps:
#   Normal.png  The relief that every skin has, in tangent space (OpenGL): Creases of the palms, the fingers and the
#               wrists, nail plates, the lines of the lips, and a fine grain.
#   Arm.png     r: Ambient occlusion of those creases. g: Roughness relative to the most of the skin (0.8). b: Zero.
#               a: How oily the skin is (the T-zone of the face, the chest, the back).
#   Pigment.png r: Melanin (signed, 0.5 is none): Lighter palms, soles and nails, darker knuckles, areolas, ...
#               g: Blood (signed): The red of the lips, the cheeks, the ears, the fingertips, ...
#               b: Veins, where they show through (1 at their middle).
#               a: Blotches (signed) of an uneven tone.
#   Marks.png   Freckles (r: shape, g: rank) and moles (b: shape, a: rank).
#   Spots.png   Age spots (r: shape, g: rank) and blemishes (b: shape, a: rank).
#   Aging.png   rg: The relief of old skin in tangent space (wrinkles and crepey skin; 0.5 is flat). b: How deep its
#               wrinkles are. a: How much sun a part of the body gets.
#
# Each mark (a freckle, a mole, ...) is a shape and a rank. The shape is 1 at its middle and falls to 0 at its edge
# (and beyond for blemishes, whose red ring is wider than their bump), as a distance field: Its edge stays sharp however
# close it is looked at. The rank is the same across all of a mark (and around it, so that filtering does not blend it
# with the next one): (band + u) / RANK_BANDS, with a band that says how early the mark appears (0: first, e.g., the
# freckles across the nose) and a random u in [0.02, 0.98]. A shader shows a mark if its rank is below an amount, after
# it shifted u (within its band) by a pattern of the character: So characters differ in which marks they have, but the
# few marks of a small amount are always where they are the most common.

import json
import os
import struct
import sys
import time
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MESH = os.path.join(HERE, "..", "..", "Rigged", "Human", "FacelessMale.glb")
SIZE = 2048
#: Uncovered texels next to the islands of the texture coordinates are filled with the nearest covered ones, so that
#: filtering and smaller mipmaps do not blend in the background.
PADDING = 16

#: @see the ranks of the marks above.
RANK_BANDS = 4

BODY_MESH = "MaleLow"
EYE_MESHES = ("MaleLowEyesL", "MaleLowEyesR")

T0 = time.time()


def log(text):
    print(f"[{time.time() - T0:6.1f}s] {text}", flush=True)


#######################################################################################################################
# Helpers.
#######################################################################################################################

def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def normalize(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


def dot(a, b):
    return np.sum(a * b, axis=-1)


def groove(d, width):
    """A groove across a line at the distance d: 1 at the line, falling off over about the width."""
    return np.exp(-(d / width) ** 2)


def segment_distance(p, a, b):
    """Distances of the points p (n, k) from the segment from a to b (k,), and where along it (in [0, 1]) they are."""
    ab = b - a
    t = np.clip(dot(p - a, ab) / max(float(np.dot(ab, ab)), 1e-12), 0.0, 1.0)
    return np.linalg.norm(p - (a + t[:, None] * ab), axis=1), t


def write_png(name, rgba):
    """rgba: Floats (h, w, 4) in [0, 1], stored linearly as 8 bits."""
    data = (np.clip(rgba, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    h, w, _ = data.shape
    raw = b"".join(b"\x00" + data[y].tobytes() for y in range(h))

    def chunk(kind, payload):
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6))
    png += chunk(b"IEND", b"")
    with open(os.path.join(HERE, name), "wb") as out:
        out.write(png)
    log(f"Wrote {name}")


#######################################################################################################################
# Noise. Lattice value noise and cellular noise in 3D, from a hash of the lattice points.
#######################################################################################################################

def _hash(ix, iy, iz, seed):
    """Pseudo-random value in [0, 1) per lattice point (integer arrays)."""
    h = ix.astype(np.uint32) * np.uint32(0x8DA6B343)
    h ^= iy.astype(np.uint32) * np.uint32(0xD8163841)
    h ^= iz.astype(np.uint32) * np.uint32(0xCB1AB31F)
    h ^= np.uint32((seed * 0x9E3779B1) & 0xFFFFFFFF)
    h ^= h >> np.uint32(15)
    h *= np.uint32(0x2C1B3C6D)
    h ^= h >> np.uint32(12)
    h *= np.uint32(0x297A2D39)
    h ^= h >> np.uint32(15)
    return h.astype(np.float32) * np.float32(1.0 / 4294967296.0)


def noise(p, seed=0):
    """Smooth value noise in [0, 1] whose features are about one unit of p (n, 3)."""
    i = np.floor(p)
    f = (p - i).astype(np.float32)
    i = i.astype(np.int64)
    u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0)
    result = np.zeros(len(p), dtype=np.float32)
    for dx in (0, 1):
        wx = u[:, 0] if dx else 1.0 - u[:, 0]
        for dy in (0, 1):
            wy = wx * (u[:, 1] if dy else 1.0 - u[:, 1])
            for dz in (0, 1):
                w = wy * (u[:, 2] if dz else 1.0 - u[:, 2])
                result += w * _hash(i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz, seed)
    return result


def fbm(p, octaves, seed=0, gain=0.5):
    """Fractal sum of noise, about in [0, 1] around 0.5."""
    result = np.zeros(len(p), dtype=np.float32)
    amplitude, total = 1.0, 0.0
    for octave in range(octaves):
        result += amplitude * noise(p * (2.0 ** octave) + 17.31 * octave, seed + octave)
        total += amplitude
        amplitude *= gain
    return result / total


def signed_fbm(p, octaves, seed=0):
    """fbm in about [-1, 1], spread so that most of it is used."""
    return np.clip((fbm(p, octaves, seed) - 0.5) * 3.2, -1.0, 1.0)


def ridges(p, seed=0, sharpness=12.0):
    """Thin winding ridges where noise crosses its middle, 1 on them."""
    return (1.0 - np.abs(2.0 * noise(p, seed) - 1.0)) ** sharpness


def cells(p, seed=0):
    """Distances (in cells of p) to the nearest and the second nearest of one random point per cell (Worley)."""
    i = np.floor(p)
    f = (p - i).astype(np.float32)
    i = i.astype(np.int64)
    f1 = np.full(len(p), 9.0, dtype=np.float32)
    f2 = np.full(len(p), 9.0, dtype=np.float32)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                cx, cy, cz = i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz
                ox = dx + _hash(cx, cy, cz, seed) - f[:, 0]
                oy = dy + _hash(cx, cy, cz, seed + 1) - f[:, 1]
                oz = dz + _hash(cx, cy, cz, seed + 2) - f[:, 2]
                d = ox * ox + oy * oy + oz * oz
                f2 = np.where(d < f1, f1, np.minimum(f2, d))
                f1 = np.minimum(f1, d)
    return np.sqrt(f1), np.sqrt(f2)


#######################################################################################################################
# The body.
#######################################################################################################################

#: Parts of the body by the joints that move them (names without "DEF-" and the side).
GROUPS = {
    "head": ("spine.006",),
    "neck": ("spine.005", "spine.004"),
    "chest": ("spine.003", "breast"),
    "belly": ("spine.002", "spine.001"),
    "hips": ("spine", "pelvis"),
    "shoulder": ("shoulder",),
    "upperarm": ("upper_arm", "upper_arm.001"),
    "forearm": ("forearm", "forearm.001"),
    "hand": ("hand", "palm.01", "palm.02", "palm.03", "palm.04"),
    "finger": tuple(f"{f}.{k:02d}" for f in ("f_index", "f_middle", "f_ring", "f_pinky", "thumb") for k in (1, 2, 3)),
    "thigh": ("thigh", "thigh.001"),
    "shin": ("shin", "shin.001"),
    "foot": ("foot",),
    "toe": ("toe",),
}
FINGERS = ("thumb", "f_index", "f_middle", "f_ring", "f_pinky")
SIDES = {"L": 1.0, "R": -1.0}


def bone_name(joint):
    """'DEF-forearm.L.001' -> ('forearm.001', 'L'), 'DEF-spine.003' -> ('spine.003', None)."""
    name = joint[4:] if joint.startswith("DEF-") else joint
    parts = name.split(".")
    side = None
    for s in SIDES:
        if s in parts:
            side = s
            parts.remove(s)
    return ".".join(parts), side


class Body:
    """The body mesh, its skeleton and its landmarks."""

    def __init__(self, path):
        blob = open(path, "rb").read()
        json_length = struct.unpack("<I", blob[12:16])[0]
        self.gltf = json.loads(blob[20:20 + json_length])
        self.bin = blob[20 + json_length + 8:]

        meshes = {m["name"]: m for m in self.gltf["meshes"]}
        primitive = meshes[BODY_MESH]["primitives"][0]
        attributes = primitive["attributes"]
        self.positions = self.accessor(attributes["POSITION"]).astype(np.float64)
        self.normals = normalize(self.accessor(attributes["NORMAL"]).astype(np.float64))
        self.uvs = self.accessor(attributes["TEXCOORD_0"]).astype(np.float64)
        self.tangents = self.accessor(attributes["TANGENT"]).astype(np.float64)
        self.triangles = self.accessor(primitive["indices"]).astype(np.int64).reshape(-1, 3)
        joints = self.accessor(attributes["JOINTS_0"]).astype(np.int64)
        weights = self.accessor(attributes["WEIGHTS_0"]).astype(np.float64)
        self.eyes = [self.accessor(meshes[name]["primitives"][0]["attributes"]["POSITION"]).mean(axis=0) for name in EYE_MESHES]

        skin = self.gltf["skins"][0]
        names = [self.gltf["nodes"][j]["name"] for j in skin["joints"]]
        inverse_binds = self.accessor(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
        binds = np.linalg.inv(inverse_binds.astype(np.float64))
        #: (bone, side) -> (head, unit y axis): Where each joint is, and the direction of its bone.
        self.joints = {}
        for name, bind in zip(names, binds):
            self.joints[bone_name(name)] = (bind[:3, 3].copy(), normalize(bind[:3, 1].copy()))

        # Dense skinning weights per vertex and joint, to sum the parts.
        dense = np.zeros((len(self.positions), len(names)))
        np.add.at(dense, (np.repeat(np.arange(len(self.positions)), 4), joints.ravel()), weights.ravel())
        dense /= np.maximum(dense.sum(axis=1, keepdims=True), 1e-9)
        bones = [bone_name(n)[0] for n in names]
        #: Per vertex: Weights of the parts (GROUPS), of the last segments of the fingers, and the direction of the
        #: bones around it (along the limbs).
        self.vertex_features = {}
        for group, members in GROUPS.items():
            self.vertex_features[group] = dense[:, [k for k, b in enumerate(bones) if b in members]].sum(axis=1)
        self.vertex_features["distal"] = dense[:, [k for k, b in enumerate(bones) if b.endswith(".03")]].sum(axis=1)
        axes = np.array([self.joints[bone_name(n)][1] for n in names])
        self.vertex_axis = normalize(dense @ axes)

        self.find_landmarks()

    def accessor(self, index):
        accessor = self.gltf["accessors"][index]
        view = self.gltf["bufferViews"][accessor["bufferView"]]
        count = accessor["count"]
        components = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[accessor["type"]]
        dtype = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[accessor["componentType"]]
        offset = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        item = components * np.dtype(dtype).itemsize
        stride = view.get("byteStride", item)
        raw = np.frombuffer(self.bin, dtype=np.uint8, count=stride * (count - 1) + item, offset=offset)
        rows = np.lib.stride_tricks.as_strided(raw, shape=(count, item), strides=(stride, 1))
        return np.frombuffer(rows.copy().tobytes(), dtype=dtype).reshape(count, components)

    def joint(self, bone, side=None):
        return self.joints[(bone, side)]

    def find_landmarks(self):
        p = self.positions
        head = self.vertex_features["head"] > 0.5
        self.eye_y = float(np.mean([e[1] for e in self.eyes]))
        self.eye_x = float(np.mean([abs(e[0]) for e in self.eyes]))
        self.eye_z = float(np.mean([e[2] for e in self.eyes]))

        # The tip of the nose: The front-most point of the middle of the face below the eyes.
        middle = head & (np.abs(p[:, 0]) < 0.004) & (p[:, 1] < self.eye_y - 0.01) & (p[:, 1] > self.eye_y - 0.07)
        tip = p[middle][np.argmax(p[middle][:, 2])]
        self.nose_y, self.nose_z = float(tip[1]), float(tip[2])

        # The mouth: Where the profile of the middle of the face is deepest between the lips.
        middle = head & (np.abs(p[:, 0]) < 0.005) & (p[:, 2] > self.nose_z - 0.05)
        bins = np.arange(self.nose_y - 0.042, self.nose_y - 0.028, 0.002)
        front = []
        for y in bins:
            near = middle & (p[:, 1] >= y) & (p[:, 1] < y + 0.002)
            front.append(p[near][:, 2].max() if near.any() else np.inf)
        self.mouth_y = float(bins[int(np.argmin(front))] + 0.001)

        # The nipples: The front-most points of the chest on each side.
        self.nipples = {}
        chest = self.vertex_features["chest"] > 0.5
        for side, sign in SIDES.items():
            near = chest & (sign * p[:, 0] > 0.07) & (sign * p[:, 0] < 0.14) & (p[:, 1] > 1.22) & (p[:, 1] < 1.38)
            self.nipples[side] = p[near][np.argmax(p[near][:, 2])]

        # The hands: Their palms face along the main axis of their normals, towards which the fingers curl.
        self.hands = {}
        for side, sign in SIDES.items():
            wrist = self.joint("hand", side)[0]
            knuckles = np.mean([self.joint(f"{f}.01", side)[0] for f in FINGERS[1:]], axis=0)
            along = normalize(knuckles - wrist)
            mask = (self.vertex_features["hand"] > 0.5) & (np.sign(p[:, 0]) == sign)
            covariance = self.normals[mask].T @ self.normals[mask]
            palm = np.linalg.eigh(covariance)[1][:, -1]
            curl = np.mean([self.joint(f"{f}.03", side)[0] - self.joint(f"{f}.01", side)[0] for f in FINGERS[1:]], axis=0)
            if np.dot(palm, curl) < 0.0:
                palm = -palm
            palm = normalize(palm - np.dot(palm, along) * along)
            across = normalize(np.cross(palm, along))
            if np.dot(across, self.joint("f_index.01", side)[0] - self.joint("f_pinky.01", side)[0]) < 0.0:
                across = -across
            self.hands[side] = {"wrist": wrist, "along": along, "palm": palm, "across": across,
                                "center": float(np.dot(knuckles - wrist, across)), "knuckles": knuckles}

        # The fingers: Their joints and their tips.
        self.fingers = {}
        for side in SIDES:
            hand = self.hands[side]
            for finger in FINGERS:
                heads = [self.joint(f"{finger}.{k:02d}", side)[0] for k in (1, 2, 3)]
                bone = (finger + ".03")
                axis = self.joint(bone, side)[1]
                close = np.linalg.norm(p - heads[2], axis=1) < 0.04
                tip = heads[2] + axis * max(float(np.max(np.dot(p[close] - heads[2], axis))), 0.01)
                points = heads + [tip]
                if finger == "thumb":
                    # The pad of the thumb faces the index finger.
                    towards = self.joint("f_index.02", side)[0] - heads[1]
                    thumb_axis = normalize(tip - heads[1])
                    palm = normalize(towards - np.dot(towards, thumb_axis) * thumb_axis)
                else:
                    palm = hand["palm"]
                self.fingers[(finger, side)] = {"points": points, "palm": palm}

        log(f"Landmarks: eyes y={self.eye_y:.4f} x=+-{self.eye_x:.4f}, nose tip y={self.nose_y:.4f} z={self.nose_z:.4f}, "
            f"mouth y={self.mouth_y:.4f}, nipples {np.round(self.nipples['L'], 3)}")


class Points:
    """Points on the body: Their positions, normals, tangent frames and the features of the vertices around them."""

    def __init__(self, body, triangles, barycentrics):
        corners = body.triangles[triangles]

        def interpolate(values):
            return sum(barycentrics[:, k, None] * values[corners[:, k]] for k in range(3)) if values.ndim == 2 else \
                sum(barycentrics[:, k] * values[corners[:, k]] for k in range(3))

        self.p = interpolate(body.positions)
        self.n = normalize(interpolate(body.normals))
        tangent = interpolate(body.tangents[:, :3])
        tangent = normalize(tangent - dot(tangent, self.n)[:, None] * self.n)
        handedness = np.where(body.tangents[corners[:, 0], 3] < 0.0, -1.0, 1.0)
        self.t = tangent
        #: As the engine builds it: cross(n, t) times the handedness of the tangent.
        self.b = np.cross(self.n, tangent) * handedness[:, None]
        self.axis = normalize(interpolate(body.vertex_axis))
        self.features = {k: interpolate(v).astype(np.float32) for k, v in body.vertex_features.items()}
        self.side = np.where(self.p[:, 0] >= 0.0, "L", "R")
        self.sign = np.where(self.p[:, 0] >= 0.0, 1.0, -1.0)

    def __len__(self):
        return len(self.p)

    def __getitem__(self, key):
        return self.features[key]


def rasterize(body, size):
    """Every texel whose center is covered by a triangle: Its flat index, its triangle and its barycentrics."""
    uv = body.uvs * size - 0.5
    pixels, triangles, barycentrics = [], [], []
    for index, (a, b, c) in enumerate(uv[body.triangles]):
        x0, x1 = int(max(np.ceil(min(a[0], b[0], c[0])), 0)), int(min(np.floor(max(a[0], b[0], c[0])), size - 1))
        y0, y1 = int(max(np.ceil(min(a[1], b[1], c[1])), 0)), int(min(np.floor(max(a[1], b[1], c[1])), size - 1))
        if x1 < x0 or y1 < y0:
            continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1, dtype=np.float64), np.arange(y0, y1 + 1, dtype=np.float64))
        area = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(area) < 1e-12:
            continue
        w0 = ((b[1] - c[1]) * (xs - c[0]) + (c[0] - b[0]) * (ys - c[1])) / area
        w1 = ((c[1] - a[1]) * (xs - c[0]) + (a[0] - c[0]) * (ys - c[1])) / area
        w2 = 1.0 - w0 - w1
        inside = (w0 >= -1e-9) & (w1 >= -1e-9) & (w2 >= -1e-9)
        if not inside.any():
            continue
        pixels.append(ys[inside].astype(np.int64) * size + xs[inside].astype(np.int64))
        triangles.append(np.full(int(inside.sum()), index))
        barycentrics.append(np.stack([w0[inside], w1[inside], w2[inside]], axis=1))
    pixels = np.concatenate(pixels)
    pixels, first = np.unique(pixels, return_index=True)
    return pixels, np.concatenate(triangles)[first], np.concatenate(barycentrics)[first]


def sample_surface(body, count, rng):
    """Points spread uniformly across the surface of the body."""
    corners = body.positions[body.triangles]
    areas = 0.5 * np.linalg.norm(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]), axis=1)
    triangles = rng.choice(len(areas), size=count, p=areas / areas.sum())
    r1, r2 = rng.random(count), rng.random(count)
    s = np.sqrt(r1)
    barycentrics = np.stack([1.0 - s, s * (1.0 - r2), s * r2], axis=1)
    return Points(body, triangles, barycentrics), float(areas.sum())


#######################################################################################################################
# Regions. Soft masks in [0, 1] of the points.
#######################################################################################################################

class Regions:
    def __init__(self, body, pts):
        self.body, self.pts = body, pts
        p, n = pts.p, pts.n
        x, y, z = p[:, 0], p[:, 1], p[:, 2]
        ax = np.abs(x)
        b = body

        # The face is partly skinned to the neck: A part is where its joints weigh the most.
        head = smoothstep(0.3, 0.6, pts["head"])
        self.head = head
        # The front of the face, between the chin and the hairline.
        self.face = head * smoothstep(0.0, 0.35, n[:, 2]) * smoothstep(0.02, 0.05, z) \
            * smoothstep(b.mouth_y - 0.05, b.mouth_y - 0.035, y) * (1.0 - smoothstep(b.eye_y + 0.07, b.eye_y + 0.09, y))
        self.forehead = self.face * smoothstep(b.eye_y + 0.016, b.eye_y + 0.028, y) * (1.0 - smoothstep(0.045, 0.062, ax))
        self.ears = head * smoothstep(0.066, 0.075, ax) * smoothstep(b.eye_y - 0.05, b.eye_y - 0.035, y) \
            * (1.0 - smoothstep(b.eye_y + 0.025, b.eye_y + 0.04, y))
        self.scalp = head * (1.0 - self.face) * (1.0 - self.ears) * smoothstep(b.eye_y - 0.01, b.eye_y + 0.03, y)

        def blob(cx, cy, rx, ry):
            return np.exp(-((ax - cx) / rx) ** 2 - ((y - cy) / ry) ** 2)

        self.cheeks = self.face * blob(0.043, b.eye_y - 0.033, 0.019, 0.017)
        self.nose = self.face * (blob(0.0, b.nose_y, 0.012, 0.011) + blob(0.015, b.nose_y - 0.008, 0.007, 0.006)
                                 + 0.6 * blob(0.0, 0.5 * (b.nose_y + b.eye_y), 0.007, 0.02)).clip(0.0, 1.0)
        self.chin = self.face * blob(0.0, b.mouth_y - 0.028, 0.017, 0.013)
        # The vermilion of the lips: An upper lip with a bow, a fuller lower lip, both narrowing to the corners.
        half = 0.0245
        mx = np.clip(ax / half, 0.0, 1.0)
        upper = 0.0082 * (1.0 - mx ** 2) ** 0.7 + 0.0012 * np.exp(-((ax - 0.0045) / 0.003) ** 2)
        lower = 0.0095 * (1.0 - mx ** 2) ** 0.55
        dy = y - b.mouth_y
        extent = np.where(dy >= 0.0, dy / np.maximum(upper, 1e-4), -dy / np.maximum(lower, 1e-4))
        self.lips = head * smoothstep(1.12, 0.9, extent) * smoothstep(1.02, 0.88, ax / half) * smoothstep(0.08, 0.3, n[:, 2]) \
            * smoothstep(b.nose_z - 0.045, b.nose_z - 0.03, z)
        self.mouth = head * (ax < 0.03) * (np.abs(dy) < 0.012) * (z < b.nose_z - 0.035) * (z > 0.0) * (1.0 - self.lips)
        # Around the eyes: The lids (close to the eyeball) and the skin below them.
        eye_distance = np.min([np.linalg.norm(p - e, axis=1) for e in b.eyes], axis=0)
        self.lids = head * (1.0 - smoothstep(0.019, 0.025, eye_distance))
        self.under_eyes = self.face * blob(b.eye_x, b.eye_y - 0.017, 0.017, 0.007) * (1.0 - self.lids)
        self.temples = head * blob(0.062, b.eye_y + 0.012, 0.012, 0.016) * smoothstep(0.3, 0.7, self.pts.sign * n[:, 0])

        neck = smoothstep(0.3, 0.6, pts["neck"]) * (1.0 - head)
        self.neck = neck
        self.neck_front = neck * smoothstep(-0.1, 0.4, n[:, 2])
        self.trunk = pts["chest"] + pts["belly"] + pts["hips"] + pts["shoulder"]
        self.back = self.trunk * smoothstep(0.1, 0.5, -n[:, 2])
        self.upper_back = self.back * smoothstep(1.2, 1.38, y)
        self.chest_v = (pts["chest"] + pts["shoulder"] + neck) * smoothstep(0.2, 0.6, n[:, 2]) \
            * (1.0 - smoothstep(0.06, 0.11, ax)) * smoothstep(1.36, 1.44, y)
        self.shoulder_tops = (pts["shoulder"] + pts["chest"] + pts["upperarm"]) * smoothstep(0.25, 0.7, n[:, 1])
        self.areolas = np.zeros(len(pts))
        for side, nipple in b.nipples.items():
            d = np.linalg.norm(p - nipple, axis=1)
            self.areolas = np.maximum(self.areolas, (1.0 - smoothstep(0.009, 0.017, d)) * pts["chest"])
        self.nipple_distance = np.min([np.linalg.norm(p - nipple, axis=1) for nipple in b.nipples.values()], axis=0)

        # The palms and the pads of the fingers face the palm of their hand, the backs the other way.
        hands = pts["hand"] + pts["finger"]
        self.hands = hands
        palm_direction = np.where(pts.sign[:, None] > 0.0, b.hands["L"]["palm"], b.hands["R"]["palm"])
        facing = dot(n, palm_direction)
        # Fingers: The nearest bone of a finger, and how far along its last segment a point is.
        self.finger_info = self.find_fingers()
        facing = np.where(self.finger_info["near"], dot(n, self.finger_info["palm"]), facing)
        self.palmar = hands * smoothstep(-0.05, 0.4, facing)
        self.dorsal = hands * smoothstep(0.05, -0.4, facing)
        # The forearm: Its inside (where the veins show) faces like the palm.
        self.forearm = pts["forearm"]
        self.volar = self.forearm * smoothstep(-0.2, 0.5, facing)
        self.forearm_back = self.forearm * (1.0 - smoothstep(-0.2, 0.5, facing))
        self.upperarm = pts["upperarm"]
        self.inner_upperarm = self.upperarm * smoothstep(-0.2, 0.5, dot(n, -pts.sign[:, None] * np.array([1.0, 0.0, 0.0])))

        self.nails = self.find_nails()
        self.legs = pts["thigh"] + pts["shin"]
        feet = pts["foot"] + pts["toe"]
        self.feet = feet
        self.soles = feet * smoothstep(-0.3, -0.7, n[:, 1])
        self.foot_tops = feet * (1.0 - smoothstep(-0.3, -0.7, n[:, 1]))
        self.heels = pts["foot"] * smoothstep(0.2, 0.6, -n[:, 2]) * (y < 0.09)

        # Joints that bend: Knuckles (backs of the fingers at their joints), elbows, knees.
        self.knuckles = np.zeros(len(pts))
        for (finger, side), info in b.fingers.items():
            for k, joint in enumerate(info["points"][:3]):
                d = np.linalg.norm(p - joint, axis=1)
                self.knuckles = np.maximum(self.knuckles, (1.0 - smoothstep(0.006, 0.013 if k == 0 else 0.009, d)))
        self.knuckles *= self.dorsal
        self.elbows = np.zeros(len(pts))
        self.knees = np.zeros(len(pts))
        self.axillas = np.zeros(len(pts))
        for side in SIDES:
            elbow = b.joint("forearm", side)[0]
            d = np.linalg.norm(p - elbow, axis=1)
            self.elbows = np.maximum(self.elbows, (1.0 - smoothstep(0.025, 0.05, d)) * smoothstep(0.1, 0.6, -n[:, 2]))
            knee = b.joint("shin", side)[0]
            d = np.linalg.norm(p - knee, axis=1)
            self.knees = np.maximum(self.knees, (1.0 - smoothstep(0.03, 0.065, d)) * smoothstep(0.1, 0.6, n[:, 2]))
            shoulder = b.joint("upper_arm", side)[0]
            pit = shoulder + np.array([-SIDES[side] * 0.02, -0.075, 0.0])
            d = np.linalg.norm(p - pit, axis=1)
            self.axillas = np.maximum(self.axillas, 1.0 - smoothstep(0.02, 0.045, d))

        # How much sun a part gets, as someone does who wears a shirt and shorts outside.
        self.exposure = np.clip(np.maximum.reduce([
            self.face, 0.85 * self.scalp, 0.9 * self.ears, 0.75 * self.neck_front, 0.55 * neck,
            0.6 * self.shoulder_tops, 0.55 * self.chest_v, 0.85 * self.forearm_back, 0.6 * self.volar,
            self.dorsal, 0.35 * self.palmar, 0.4 * self.upperarm, 0.35 * pts["shin"], 0.2 * pts["thigh"],
            0.35 * self.foot_tops, 0.12 * self.trunk,
        ]), 0.0, 1.0)

    def __getitem__(self, key):
        return self.pts.features[key]

    def subset(self, idx):
        """The regions of some of the points (indices), with every per point array sliced. #parent is this."""
        view = Regions.__new__(Regions)
        n = len(self.pts.p)
        for k, v in self.__dict__.items():
            if isinstance(v, np.ndarray) and len(v) == n:
                setattr(view, k, v[idx])
            elif isinstance(v, dict) and k == "finger_info":
                setattr(view, k, {kk: (vv[idx] if isinstance(vv, np.ndarray) and len(vv) == n else vv) for kk, vv in v.items()})
            else:
                setattr(view, k, v)
        pts = Points.__new__(Points)
        for k, v in self.pts.__dict__.items():
            if isinstance(v, np.ndarray) and len(v) == n:
                setattr(pts, k, v[idx])
            elif k == "features":
                setattr(pts, k, {kk: vv[idx] for kk, vv in v.items()})
            else:
                setattr(pts, k, v)
        view.pts = pts
        view.parent = self
        return view

    def find_fingers(self):
        """Per point of a finger: Its palm direction, and its place on the last segment of the nearest finger."""
        p, b = self.pts.p, self.body
        n = len(p)
        best = np.full(n, np.inf)
        palm = np.zeros((n, 3))
        along = np.zeros(n)
        lateral = np.zeros(n)
        length = np.ones(n)
        finger_id = np.full(n, -1)
        origin = np.zeros((n, 3))
        axes = np.zeros((n, 3))
        sides = np.zeros((n, 3))
        candidates = np.where(self.pts["finger"] + self.pts["hand"] > 0.05)[0]
        q = p[candidates]
        for index, ((finger, side), info) in enumerate(b.fingers.items()):
            points = info["points"]
            d = np.full(len(q), np.inf)
            for k in range(3):
                dk, _ = segment_distance(q, points[k], points[k + 1])
                d = np.minimum(d, dk)
            closer = d < best[candidates]
            sel = candidates[closer]
            best[sel] = d[closer]
            palm[sel] = info["palm"]
            axis = normalize(points[3] - points[2])
            side_vector = normalize(np.cross(axis, info["palm"]))
            along[sel] = dot(q[closer] - points[2], axis)
            lateral[sel] = dot(q[closer] - points[2], side_vector)
            length[sel] = np.linalg.norm(points[3] - points[2])
            finger_id[sel] = index
            origin[sel] = points[2]
            axes[sel] = axis
            sides[sel] = side_vector
        near = (best < 0.02) & (self.pts["finger"] > 0.3)
        return {"near": near, "palm": palm, "along": along, "lateral": lateral, "length": length, "id": finger_id,
                "origin": origin, "axis": axes, "side": sides}

    def find_nails(self):
        """Where the nail plates can be: On the back of the last segment of each finger."""
        facing = dot(self.pts.n, self.finger_info["palm"])
        self.nail_backs = self.finger_info["near"] * (self.finger_info["along"] > -0.004) * smoothstep(-0.1, -0.45, facing)
        return self.nail_shape(self.pts.p)

    def nail_shape(self, q):
        """The nail plates at the positions q near the points: A rounded rectangle along the finger up to its tip."""
        info = self.finger_info
        thumb = np.array([f == "thumb" for (f, s) in self.body.fingers.keys()])[np.maximum(info["id"], 0)]
        half_width = np.where(thumb, 0.0072, 0.0058)
        length = info["length"]
        start = length - np.where(thumb, 0.0145, 0.0125)
        rel = q - info["origin"]
        u = dot(rel, info["axis"]) - start
        v = np.abs(dot(rel, info["side"]))
        span = length - start
        # The base is round (the cuticle reaches further back in the middle), the free edge straighter.
        u_round = u + 0.003 * (1.0 - np.clip(v / half_width, 0.0, 1.0) ** 2) ** 0.5
        inside_u = smoothstep(-0.0005, 0.0005, u_round) * smoothstep(span + 0.0004, span - 0.0008, u)
        inside_v = smoothstep(half_width + 0.0004, half_width - 0.0004, v)
        return self.nail_backs * inside_u * inside_v


#######################################################################################################################
# Maps.
#######################################################################################################################

def static_relief(r, q):
    """The height (m) of the relief that every skin has, at the positions q near the points of the regions r."""
    b, pts = r.body, r.pts
    h = np.zeros(len(q))

    # Only the hands and the forearms have creases of the hands.
    full_q, full_h = q, h
    idx = np.where((r.hands + r.forearm) > 0.01)[0]
    q, h = q[idx], np.zeros(len(idx))
    r = r.subset(idx)
    pts = r.pts

    # The creases of the palms: The life line around the ball of the thumb, the head line and the heart line, in
    # coordinates of the palm (along from the wrist, across towards the index finger).
    for side in SIDES:
        hand = b.hands[side]
        mask = r.palmar * (pts.side == side) * pts["hand"].clip(0.0, 1.0)
        if not mask.any():
            continue
        rel = q - hand["wrist"]
        u = dot(rel, hand["along"])
        v = dot(rel, hand["across"]) - hand["center"]
        uv = np.stack([u, v], axis=1)
        lines = np.zeros(len(q))
        # Life line: An arc around the ball of the thumb.
        centre = np.array([0.03, 0.04])
        radius = np.linalg.norm(uv - centre, axis=1)
        angle = np.arctan2(uv[:, 1] - centre[1], uv[:, 0] - centre[0])
        arc = groove(radius - 0.037, 0.0011) * smoothstep(-2.9, -2.5, angle) * smoothstep(0.45, 0.1, angle)
        lines = np.maximum(lines, arc)
        # Head line and heart line: Across the palm, the heart line closer to the fingers and curving towards them.
        for a, c, w in (((0.068, 0.034), (0.052, -0.03), 0.001), ((0.08, -0.038), (0.084, 0.022), 0.001)):
            d, t = segment_distance(uv, np.array(a), np.array(c))
            lines = np.maximum(lines, groove(d, w) * smoothstep(0.0, 0.12, t) * smoothstep(1.0, 0.85, t))
        # Many faint lines between them.
        fine = ridges(q * np.array([180.0, 180.0, 180.0]), seed=41, sharpness=18.0) * 0.25
        h -= mask * (0.00035 * lines + 0.00004 * fine)

    # The fingers bend at their joints: Creases across their pads, faint folds across their backs.
    info = r.finger_info
    for (finger, side), finger_info in b.fingers.items():
        points = finger_info["points"]
        for k in range(3):
            if k == 0 and finger == "thumb":
                continue
            axis = normalize(points[k + 1] - points[max(k - 1, 0)])
            # The creases at the base of a finger lie a little towards its tip from the knuckle.
            pad_joint = points[k] + axis * (0.012 if k == 0 else 0.0)
            close = (np.linalg.norm(q - points[k], axis=1) < 0.02) * (pts.side == side)
            if not close.any():
                continue
            along = dot(q - pad_joint, axis)
            pads = groove(along - 0.0012, 0.0006) + groove(along + 0.0012, 0.0006)
            along = dot(q - points[k], axis)
            backs = groove(along, 0.0007) + 0.6 * groove(along - 0.0022, 0.0006) + 0.6 * groove(along + 0.0022, 0.0006)
            h -= close * (r.palmar * (np.linalg.norm(q - pad_joint, axis=1) < 0.016) * 0.00035 * pads + r.dorsal * 0.00006 * backs)

    # The wrists: Two or three creases across their insides.
    for side in SIDES:
        wrist, axis = b.joint("hand", side)
        along = dot(q - wrist, axis)
        mask = (pts.side == side) * r.volar.clip(0.0, 1.0) * (np.linalg.norm(q - wrist, axis=1) < 0.05) + \
            (pts.side == side) * r.palmar * pts["hand"] * (np.linalg.norm(q - wrist, axis=1) < 0.05)
        creases = groove(along + 0.004, 0.0007) + 0.7 * groove(along + 0.011, 0.0006) + 0.4 * groove(along + 0.019, 0.0006)
        h -= mask.clip(0.0, 1.0) * 0.0003 * creases
    full_h[idx] = h
    q, h, r = full_q, full_h, r.parent
    pts = r.pts

    # Nails: A raised plate with a groove (the folds) around it, and fine ridges along it.
    plate = r.nail_shape(q)
    h += 0.00012 * plate
    edge = np.clip(4.0 * plate * (1.0 - plate), 0.0, 1.0)
    h -= 0.00015 * edge
    h += 0.000015 * plate * ridges(q * 500.0, seed=5, sharpness=4.0)

    # The lips: Fine lines across them. The upper lid: The fold above the eye.
    h -= r.lips * 0.00005 * ridges(q * np.array([650.0, 90.0, 300.0]), seed=7, sharpness=6.0)
    for eye in b.eyes:
        d = np.linalg.norm((q - eye)[:, :2] * np.array([1.0, 1.5]), axis=1)
        h -= r.lids * smoothstep(b.eye_y + 0.002, b.eye_y + 0.008, q[:, 1]) * 0.00015 * groove(d - 0.0215, 0.0012)

    # A faint fold from the nose to the corners of the mouth, even when young.
    h -= 0.4 * nasolabial(r, q)

    # The nipples stand out of the areolas.
    nipple_distance = np.min([np.linalg.norm(q - nipple, axis=1) for nipple in b.nipples.values()], axis=0)
    h += 0.0012 * (1.0 - smoothstep(0.0025, 0.0045, nipple_distance)) * pts["chest"]
    h += 0.00004 * r.areolas * ridges(q * 600.0, seed=9, sharpness=3.0)

    # A soft grain of a few millimeters everywhere, stronger on the backs of the hands and the knees. Anything finer
    # than a few texels would only alias (pores are left to the shader).
    grain = fbm(q * 260.0, 2, seed=11) - 0.5
    amount = 0.00003 + 0.00003 * (r.dorsal + r.knees + r.elbows).clip(0.0, 1.0)
    h += amount * grain
    return h


def nasolabial(r, q):
    """The fold from the wings of the nose to beside the corners of the mouth (m, negative), as deep as when old."""
    b = r.body
    h = np.zeros(len(q))
    for sign in (1.0, -1.0):
        top = np.array([sign * 0.019, b.nose_y - 0.006])
        bottom = np.array([sign * 0.031, b.mouth_y - 0.006])
        d, t = segment_distance(q[:, :2], top, bottom)
        # It bulges outward in its middle.
        bulge = sign * 0.004 * np.sin(np.pi * t)
        d2, _ = segment_distance(q[:, :2] - np.stack([bulge, np.zeros(len(q))], axis=1), top, bottom)
        h -= 0.0005 * groove(d2, 0.0018) * smoothstep(0.0, 0.15, t) * smoothstep(1.0, 0.8, t)
    return h * r.face * (1.0 - r.lips)


def age_relief(r, q):
    """The height (m) of the wrinkles and the crepey skin of old age, at the positions q near the points of r."""
    b, pts = r.body, r.pts
    x, y = q[:, 0], q[:, 1]
    ax = np.abs(x)
    h = np.zeros(len(q))

    # The forehead: Horizontal lines that rise towards the sides and break up.
    rows = y - b.eye_y + 0.004 * (noise(q * np.array([35.0, 20.0, 35.0]), seed=21) - 0.5) - 0.005 * (ax / 0.05) ** 2
    lines = np.zeros(len(q))
    for k, (row, depth) in enumerate(((0.034, 0.7), (0.0425, 1.0), (0.051, 0.9), (0.0595, 0.75), (0.068, 0.5))):
        breaks = smoothstep(0.32, 0.6, noise(q * np.array([55.0, 4.0, 55.0]) + 7.1 * k, seed=22))
        lines += depth * groove(rows - row, 0.0013) * breaks
    h -= r.forehead * (1.0 - smoothstep(0.035, 0.055, ax)) * 0.00026 * lines
    # Between the brows: Two short vertical lines.
    for sign in (1.0, -1.0):
        d, t = segment_distance(q[:, :2], np.array([sign * 0.006, b.eye_y + 0.006]), np.array([sign * 0.0075, b.eye_y + 0.027]))
        h -= r.face * 0.0004 * groove(d, 0.0008) * smoothstep(0.0, 0.2, t) * smoothstep(1.0, 0.7, t)

    # Around the eyes: Crow's feet fanning out of the outer corners, lines below the eyes.
    for eye in b.eyes:
        sign = np.sign(eye[0])
        corner = np.array([eye[0] + sign * 0.019, eye[1] - 0.002])
        rel = q[:, :2] - corner
        radius = np.linalg.norm(rel, axis=1)
        angle = np.arctan2(rel[:, 1], sign * rel[:, 0])
        fan = np.zeros(len(q))
        for a in (-0.65, -0.3, 0.02, 0.3, 0.6):
            a2 = a + 0.08 * (noise(q * 80.0, seed=23) - 0.5)
            fan += groove(radius * np.sin(angle - a2), 0.0006) * smoothstep(0.003, 0.007, radius) * smoothstep(0.026, 0.012, radius)
        h -= r.head * 0.00028 * fan * (np.cos(angle) > 0.0)
        # Below the eye: Arcs that follow the lower lid.
        d = np.linalg.norm((q - eye)[:, :2] * np.array([1.0, 1.25]), axis=1)
        below = smoothstep(eye[1] - 0.004, eye[1] - 0.012, y)
        h -= r.head * below * 0.00022 * (groove(d - 0.0215, 0.0008) + 0.6 * groove(d - 0.026, 0.0008)) \
            * smoothstep(0.034, 0.02, np.abs(q[:, 0] - eye[0]) + 0.0)

    # The folds from the nose to the mouth, and from the corners of the mouth down.
    h += nasolabial(r, q)
    for sign in (1.0, -1.0):
        d, t = segment_distance(q[:, :2], np.array([sign * 0.027, b.mouth_y - 0.002]), np.array([sign * 0.03, b.mouth_y - 0.016]))
        h -= r.face * 0.00025 * groove(d, 0.0015) * smoothstep(0.0, 0.2, t) * smoothstep(1.0, 0.5, t)
    # Above the upper lip: Short vertical lines.
    lip_lines = ridges(q * np.array([420.0, 40.0, 420.0]), seed=25, sharpness=10.0)
    above = smoothstep(b.mouth_y + 0.004, b.mouth_y + 0.009, y) * smoothstep(b.mouth_y + 0.017, b.mouth_y + 0.011, y)
    h -= r.face * above * (1.0 - smoothstep(0.016, 0.024, ax)) * 0.00012 * lip_lines
    h -= r.lips * 0.00008 * ridges(q * np.array([500.0, 60.0, 260.0]), seed=26, sharpness=5.0)

    # The neck: Rings around its front and its sides.
    rings = y + 0.003 * (noise(q * 30.0, seed=27) - 0.5) + 0.004 * (ax / 0.05) ** 2
    lines = sum(groove(rings - row, 0.0014) for row in (1.548, 1.563))
    h -= r.neck_front * (1.0 - r.face) * smoothstep(0.3, 0.8, r.pts.n[:, 2]) * 0.00018 * lines \
        * smoothstep(0.35, 0.6, noise(q * np.array([30.0, 5.0, 30.0]), seed=28))

    # The knuckles: Curved folds across the backs of the fingers at their middle and last joints.
    full_q, full_h = q, h
    idx = np.where(r.hands > 0.01)[0]
    q, h = q[idx], np.zeros(len(idx))
    r = r.subset(idx)
    pts = r.pts
    for (finger, side), info in b.fingers.items():
        points = info["points"]
        for k in (1, 2):
            joint = points[k]
            axis = normalize(points[k + 1] - points[k - 1])
            rel = q - joint
            along = dot(rel, axis)
            across = np.linalg.norm(rel - along[:, None] * axis, axis=1)
            mask = (np.linalg.norm(rel, axis=1) < 0.014) * (pts.side == side) * r.dorsal
            if not mask.any():
                continue
            bent = along + 40.0 * across ** 2 * 0.5
            folds = sum(groove(bent - o, 0.0005) for o in (-0.003, -0.0015, 0.0, 0.0015, 0.003))
            h -= mask * 0.00012 * folds * (1.0 - smoothstep(0.004, 0.006, np.abs(along)))
    full_h[idx] = h
    q, h, r = full_q, full_h, r.parent
    pts = r.pts
    # The elbows and the knees: Wrinkled skin that folds across the joint.
    for region, bone in ((r.elbows, "forearm"), (r.knees, "shin")):
        for side in SIDES:
            axis = b.joint(bone, side)[1]
            along = dot(q, axis) + 0.0015 * (noise(q * 90.0, seed=29) - 0.5)
            folds = ridges(np.stack([along * 350.0, along * 0.0, along * 0.0], axis=1) + q * 30.0, seed=30, sharpness=6.0)
            h -= region * (pts.side == side) * 0.00018 * folds

    # Crepey skin: A fine net of furrows where the skin is thin and sees the sun.
    thin = np.clip(r.dorsal + 0.8 * r.forearm + 0.9 * r.neck + 0.7 * r.chest_v + 0.6 * r.inner_upperarm
                   + r.lids + r.under_eyes + 0.6 * r.face + 0.5 * r.knees + 0.5 * r.elbows, 0.0, 1.0)
    where = np.where(thin > 0.01)[0]
    f1, f2 = cells(q[where] * 260.0, seed=31)
    h[where] -= thin[where] * 0.00005 * groove(f2 - f1, 0.22)
    return h


def bake_normals(r, height, epsilon=0.00025):
    """A tangent space normal map (and the height) of a height function on the body, from its slopes along t and b."""
    pts = r.pts
    h = height(r, pts.p)
    dt = (height(r, pts.p + epsilon * pts.t) - height(r, pts.p - epsilon * pts.t)) / (2.0 * epsilon)
    db = (height(r, pts.p + epsilon * pts.b) - height(r, pts.p - epsilon * pts.b)) / (2.0 * epsilon)
    normal = normalize(np.stack([-dt, -db, np.ones(len(h))], axis=1))
    return normal, h


def pigments(r):
    pts = r.pts
    q = pts.p
    melanin = (
        -0.65 * r.palmar - 0.6 * r.soles - 0.9 * r.nails
        + 0.4 * r.areolas + 0.15 * r.knuckles + 0.18 * (r.elbows + r.knees) + 0.14 * (r.lids + r.under_eyes)
        + 0.18 * r.axillas + 0.12 * r.exposure - 0.08 * r.inner_upperarm - 0.05 * r.volar
        + 0.07 * signed_fbm(q * 25.0, 3, seed=51)
    )
    # The free edge of a nail is white, the bed below the plate pink.
    tip = r.nails * smoothstep(-0.0025, -0.001, r.finger_info["along"] - r.finger_info["length"])
    blood = (
        1.0 * r.lips + 0.6 * r.mouth + 0.55 * r.nails - 0.9 * tip
        + 0.5 * r.cheeks + 0.42 * r.nose + 0.5 * r.ears + 0.2 * r.chin + 0.1 * r.forehead + 0.28 * r.lids
        + 0.35 * r.palmar + 0.3 * r.palmar * r["distal"] + 0.15 * r.knuckles + 0.25 * (r.elbows + r.knees)
        + 0.4 * r.soles + 0.25 * r.heels + 0.12 * r.chest_v + 0.15 * r.areolas
        + 0.08 * signed_fbm(q * 90.0, 3, seed=52)
    )
    melanin -= 0.3 * tip

    # Veins: Winding ridges that mostly run along the limbs, where the skin is thin enough to show them.
    axis = pts.axis
    along = dot(q, axis)[:, None] * axis
    stretched = (q - along) * 75.0 + along * 18.0
    veins = np.maximum(ridges(stretched, seed=53, sharpness=14.0), 0.6 * ridges(stretched * 1.8 + 3.0, seed=54, sharpness=18.0))
    veins = smoothstep(0.25, 0.85, veins)
    # Where they fade under the skin and where they come up.
    veins *= smoothstep(0.3, 0.6, noise(q * 12.0, seed=55))
    where = np.clip(
        1.0 * r.volar + 1.0 * r.dorsal * r["hand"] + 0.4 * r.dorsal * r["finger"] + 0.8 * r.foot_tops
        + 0.6 * r.inner_upperarm + 0.45 * r.temples * 2.0 + 0.4 * r.neck * (1.0 - r.neck_front * 0.5)
        + 0.3 * r.chest_v + 0.25 * r["shin"] + 0.3 * r.lids + 0.15 * r.trunk * smoothstep(0.2, 0.6, pts.n[:, 2]),
        0.0, 1.0)
    veins *= where * (1.0 - r.palmar) * (1.0 - r.nails)
    # Blotches of an uneven tone, a few centimeters large.
    blotches = signed_fbm(q * 45.0, 4, seed=56) * 0.7 + signed_fbm(q * 120.0, 2, seed=57) * 0.3
    blotches = np.where(blotches < 0.0, 0.5 * blotches, blotches)
    return melanin.clip(-1.0, 1.0), blood.clip(-1.0, 1.0), veins.clip(0.0, 1.0), blotches.clip(-1.0, 1.0)


def roughness_and_oil(r):
    rough = 0.8 + 0.15 * (r.elbows + r.knees + r.heels).clip(0.0, 1.0) + 0.1 * r.soles - 0.1 * (r.forehead + r.nose + r.chin) \
        - 0.25 * r.lips - 0.4 * r.nails + 0.05 * r.palmar
    oil = 0.35 + 0.5 * (r.forehead + r.nose + 0.7 * r.chin).clip(0.0, 1.0) + 0.25 * r.chest_v + 0.3 * r.upper_back \
        + 0.2 * r.face - 0.25 * (r.legs + r.forearm + r.dorsal + r.feet).clip(0.0, 1.0) + 0.3 * r.lips
    return rough.clip(0.0, 1.0), oil.clip(0.0, 1.0)


#######################################################################################################################
# Marks.
#######################################################################################################################

class TexelGrid:
    """The texels in cells of a 3D grid, to find the ones near a point."""

    def __init__(self, positions, cell):
        self.cell = cell
        self.positions = positions
        keys = self.key(np.floor(positions / cell).astype(np.int64))
        self.order = np.argsort(keys, kind="stable")
        self.sorted = keys[self.order]

    @staticmethod
    def key(c):
        return ((c[..., 0] + 4096) * 8192 + (c[..., 1] + 4096)) * 8192 + (c[..., 2] + 4096)

    def near(self, point, radius):
        lo = np.floor((point - radius) / self.cell).astype(np.int64)
        hi = np.floor((point + radius) / self.cell).astype(np.int64)
        found = []
        for cx in range(lo[0], hi[0] + 1):
            for cy in range(lo[1], hi[1] + 1):
                for cz in range(lo[2], hi[2] + 1):
                    k = self.key(np.array([cx, cy, cz]))
                    a, b = np.searchsorted(self.sorted, [k, k + 1])
                    if b > a:
                        found.append(self.order[a:b])
        return np.concatenate(found) if found else np.zeros(0, dtype=np.int64)


def place_marks(body, density, count, min_distance, rng, samples=400000):
    """Points spread over the body by a density (of Regions, in [0, 1]), at least min_distance (m, per point) apart."""
    pts, _ = sample_surface(body, samples, rng)
    regions = Regions(body, pts)
    d = np.clip(density(regions), 0.0, 1.0)
    keep = rng.random(len(pts)) < d
    candidates = np.where(keep)[0]
    rng.shuffle(candidates)
    spacing = min_distance(regions)
    accepted = []
    grid = {}
    cell = float(np.max(spacing[candidates])) if len(candidates) else 1.0
    for index in candidates:
        p = pts.p[index]
        c = tuple(np.floor(p / cell).astype(int))
        ok = True
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for other in grid.get((c[0] + dx, c[1] + dy, c[2] + dz), ()):
                        if np.sum((pts.p[other] - p) ** 2) < max(spacing[index], spacing[other]) ** 2:
                            ok = False
                            break
                    if not ok:
                        break
                if not ok:
                    break
            if not ok:
                break
        if ok:
            accepted.append(index)
            grid.setdefault(c, []).append(index)
            if len(accepted) >= count:
                break
    accepted = np.array(accepted, dtype=np.int64)
    return pts.p[accepted], pts.n[accepted], regions, accepted


def splat_marks(texels, grid, centers, normals, radii, bands, rng, irregularity, reach, seed):
    """
    The shape (1 at the middle of the nearest mark, 0 at reach radii from it) and the rank of the nearest mark per
    texel. The edge of a mark is warped by noise (irregularity: How much, relative to its radius). bands: Per mark, how
    early it appears (@see RANK_BANDS).
    """
    shape = np.zeros(len(texels.p), dtype=np.float32)
    rank = np.ones(len(texels.p), dtype=np.float32)
    nearest = np.full(len(texels.p), np.inf, dtype=np.float32)
    ranks = (np.clip(bands, 0, RANK_BANDS - 1) + rng.uniform(0.02, 0.98, len(centers))) / RANK_BANDS
    for k, (center, normal, radius) in enumerate(zip(centers, normals, radii)):
        candidates = grid.near(center, reach * radius * 1.3)
        if len(candidates) == 0:
            continue
        rel = texels.p[candidates] - center
        # Only on the surface the mark is on, not on one close to it (the other lip, the next finger).
        ok = (dot(texels.n[candidates], normal) > 0.25) & (np.abs(dot(rel, normal)) < 0.5 * reach * radius + 0.001)
        candidates, rel = candidates[ok], rel[ok]
        distance = np.linalg.norm(rel, axis=1)
        warp = 1.0 + irregularity * (noise(rel / (0.8 * radius) + 31.7 * k, seed=seed) - 0.5) * 2.0
        normalized = (distance / (radius * warp)).astype(np.float32)
        closer = (normalized < nearest[candidates]) & (normalized < reach)
        sel = candidates[closer]
        nearest[sel] = normalized[closer]
        rank[sel] = ranks[k]
    shape = np.clip(1.0 - nearest / reach, 0.0, 1.0)
    return shape, rank


#######################################################################################################################
# Output.
#######################################################################################################################

def padding_sources(pixels, size):
    """The texels around the islands (up to PADDING away) and the covered texels they copy."""
    source = np.full(size * size, -1, dtype=np.int64)
    source[pixels] = pixels
    source = source.reshape(size, size)
    for _ in range(PADDING):
        grown = source.copy()
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (-1, 1), (1, -1), (1, 1)):
            neighbor = np.roll(np.roll(source, dy, axis=0), dx, axis=1)
            take = (grown < 0) & (neighbor >= 0)
            grown[take] = neighbor[take]
        source = grown
    source = source.ravel()
    targets = np.where(source >= 0)[0]
    return targets, source[targets]


PADDED = None


def to_image(pixels, size, channels):
    """An image (size, size, 4) of per texel channels, with the islands padded by their nearest texels."""
    image = np.zeros((size * size, 4), dtype=np.float32)
    for k, channel in enumerate(channels):
        image[pixels, k] = channel
    targets, sources = PADDED
    image[targets] = image[sources]
    return image.reshape(size, size, 4)


def freckle_zone(g):
    """Where freckles are the most common: Across the nose and the cheeks, then the shoulders and the backs of the arms."""
    x, y = np.abs(g.pts.p[:, 0]), g.pts.p[:, 1]
    bridge = np.exp(-((x / 0.012) ** 2) - ((y - g.body.nose_y - 0.02) / 0.012) ** 2)
    cheeks = np.exp(-(((x - 0.036) / 0.022) ** 2) - ((y - g.body.nose_y - 0.006) / 0.016) ** 2)
    tip = np.exp(-((x / 0.012) ** 2) - ((y - g.body.nose_y) / 0.008) ** 2)
    butterfly = np.clip(bridge + cheeks + 0.5 * tip, 0.0, 1.0) * g.face
    return (butterfly + 0.6 * g.shoulder_tops + 0.5 * g.upper_back + 0.35 * g.forearm_back + 0.4 * g.dorsal).clip(0.0, 1.0)


def main():
    rng = np.random.default_rng(2026)
    body = Body(MESH)
    log(f"Body: {len(body.positions)} vertices, {len(body.triangles)} triangles")

    pixels, triangles, barycentrics = rasterize(body, SIZE)
    texels = Points(body, triangles, barycentrics)
    log(f"Rasterized {len(pixels)} texels of {SIZE}x{SIZE}")
    global PADDED
    PADDED = padding_sources(pixels, SIZE)
    r = Regions(body, texels)
    log("Regions")

    normal, height = bake_normals(r, static_relief)
    ao = 1.0 - np.clip(-height / 0.00035, 0.0, 1.0) * 0.45
    rough, oil = roughness_and_oil(r)
    write_png("Normal.png", to_image(pixels, SIZE, [normal[:, 0] * 0.5 + 0.5, normal[:, 1] * 0.5 + 0.5, normal[:, 2] * 0.5 + 0.5, np.ones(len(pixels))]))
    write_png("Arm.png", to_image(pixels, SIZE, [ao, rough, np.zeros(len(pixels)), oil]))

    melanin, blood, veins, blotches = pigments(r)
    write_png("Pigment.png", to_image(pixels, SIZE, [melanin * 0.5 + 0.5, blood * 0.5 + 0.5, veins, blotches * 0.5 + 0.5]))
    log("Pigments")

    age_normal, age_height = bake_normals(r, age_relief)
    cavity = np.clip(-age_height / 0.0004, 0.0, 1.0)
    write_png("Aging.png", to_image(pixels, SIZE, [age_normal[:, 0] * 0.5 + 0.5, age_normal[:, 1] * 0.5 + 0.5, cavity, r.exposure]))

    grid = TexelGrid(texels.p, 0.004)
    marks = {}
    # Freckles: Small, irregular and many where the sun shines, the most across the nose and the cheeks.
    centers, normals, regions, chosen = place_marks(
        body,
        lambda g: g.exposure ** 2 * (0.06 + 0.94 * freckle_zone(g)) * (1.0 - g.lips) * (1.0 - g.palmar) * (1.0 - g.nails) * (1.0 - g.lids),
        12000, lambda g: np.where(g.face > 0.5, 0.0031, 0.0045), rng, samples=900000)
    radii = rng.uniform(0.0006, 0.0012, len(centers)) * np.where(regions.face[chosen] > 0.5, 1.0, 1.4)
    bands = np.floor((1.0 - np.clip(freckle_zone(regions)[chosen] * 1.1, 0.0, 0.999)) * RANK_BANDS).astype(int)
    marks["freckles"] = splat_marks(texels, grid, centers, normals, radii, bands, rng, 0.28, 1.8, seed=61)
    log(f"Freckles: {len(centers)}")
    # Moles: Few, round, anywhere but the palms, the soles and the lips. More on the trunk and the face.
    centers, normals, regions, chosen = place_marks(
        body,
        lambda g: (0.35 + 0.5 * g.trunk.clip(0.0, 1.0) + 0.4 * g.face + 0.2 * (g.upperarm + g.forearm)) * (1.0 - g.palmar) * (1.0 - g.soles)
        * (1.0 - g.lips) * (1.0 - g.nails) * (1.0 - g.lids) * (1.0 - g.mouth),
        140, lambda g: np.full(len(g.pts.p), 0.03), rng)
    radii = rng.uniform(0.0009, 0.002, len(centers)) * np.where(rng.random(len(centers)) < 0.15, 1.6, 1.0)
    bands = rng.integers(0, RANK_BANDS, len(centers))
    marks["moles"] = splat_marks(texels, grid, centers, normals, radii, bands, rng, 0.12, 1.8, seed=62)
    log(f"Moles: {len(centers)}")
    # Age spots: Larger, irregular, where the sun shone for decades: The face, the scalp, the backs of the hands.
    centers, normals, regions, chosen = place_marks(
        body,
        lambda g: (g.exposure ** 2.5) * (1.0 - g.lips) * (1.0 - g.palmar) * (1.0 - g.nails) * (1.0 - g.lids),
        320, lambda g: np.full(len(g.pts.p), 0.014), rng)
    radii = rng.uniform(0.0025, 0.0065, len(centers)) * np.where(regions.face[chosen] > 0.5, 0.75, 1.0)
    bands = np.floor((1.0 - np.clip((regions.face + regions.dorsal * regions['hand'] + 0.6 * regions.temples + 0.5 * regions.forearm_back)[chosen], 0.0, 0.999)) * RANK_BANDS).astype(int)
    marks["age_spots"] = splat_marks(texels, grid, centers, normals, radii, bands, rng, 0.45, 1.6, seed=63)
    log(f"Age spots: {len(centers)}")
    # Blemishes: Red bumps on the face (its T-zone, the cheeks, the jaw), the chest and the upper back.
    centers, normals, regions, chosen = place_marks(
        body,
        lambda g: (g.face * (1.0 - smoothstep(g.body.eye_y + 0.055, g.body.eye_y + 0.07, g.pts.p[:, 1]))
                   * (0.6 + 0.4 * (g.forehead + g.chin + g.cheeks).clip(0.0, 1.0)) + 0.35 * g.chest_v + 0.5 * g.upper_back
                   + 0.25 * g.shoulder_tops + 0.3 * g.neck) * (1.0 - g.lips) * (1.0 - g.lids) * (1.0 - g.mouth),
        260, lambda g: np.where(g.face > 0.5, 0.006, 0.01), rng)
    radii = rng.uniform(0.0011, 0.002, len(centers))
    bands = np.floor((1.0 - np.clip((regions.face * (0.5 + 0.5 * (regions.forehead + regions.chin + regions.cheeks)))[chosen] + 0.3 * rng.random(len(centers)), 0.0, 0.999)) * RANK_BANDS).astype(int)
    marks["blemishes"] = splat_marks(texels, grid, centers, normals, radii, bands, rng, 0.15, 2.4, seed=64)
    log(f"Blemishes: {len(centers)}")

    write_png("Marks.png", to_image(pixels, SIZE, [*marks["freckles"], *marks["moles"]]))
    write_png("Spots.png", to_image(pixels, SIZE, [*marks["age_spots"], *marks["blemishes"]]))
    log("Done")


if __name__ == "__main__":
    if len(sys.argv) > 1:
        SIZE = int(sys.argv[1])
    main()
