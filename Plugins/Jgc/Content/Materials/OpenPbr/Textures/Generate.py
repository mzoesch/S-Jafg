#!/usr/bin/env python3
# Copyright mzoesch. All rights reserved.
#
# Writes the procedural textures of the OpenPBR example materials into this directory.
# Usage: python3 Generate.py
# Requires numpy. Every texture is an 8 bit RGBA png. Texture coordinates: u to the right, v downwards in the image.
# Colors are stored in sRGB (the engine reads base color, emission, specular and subsurface textures as sRGB), data
# (directions, thicknesses, normals, arm) linearly.

import os
import struct
import zlib

import numpy as np

SIZE = 512
HERE = os.path.dirname(os.path.abspath(__file__))


def linear_to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def write_png(name, rgba, srgb=False):
    """rgba: float array (h, w, 4) in [0, 1], linear. Colors (srgb) are stored in sRGB, as the engine reads them."""
    rgba = np.array(rgba, dtype=float)
    if srgb:
        rgba[..., :3] = linear_to_srgb(rgba[..., :3])
    data = (np.clip(rgba, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    h, w, _ = data.shape
    raw = b"".join(b"\x00" + data[y].tobytes() for y in range(h))

    def chunk(kind, payload):
        return struct.pack(">I", len(payload)) + kind + payload + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(os.path.join(HERE, name), "wb") as out:
        out.write(png)


def grid():
    """Texture coordinates of the texel centers. u, v in [0, 1]."""
    c = (np.arange(SIZE) + 0.5) / SIZE
    return np.meshgrid(c, c)


def value_noise(u, v, frequency, seed):
    """Smooth tileable value noise in [0, 1]."""
    rng = np.random.default_rng(seed)
    lattice = rng.random((frequency, frequency))
    x = u * frequency
    y = v * frequency
    x0 = np.floor(x).astype(int)
    y0 = np.floor(y).astype(int)
    fx = x - x0
    fy = y - y0
    fx = fx * fx * (3.0 - 2.0 * fx)
    fy = fy * fy * (3.0 - 2.0 * fy)
    x0 %= frequency
    y0 %= frequency
    x1 = (x0 + 1) % frequency
    y1 = (y0 + 1) % frequency
    a = lattice[y0, x0] * (1 - fx) + lattice[y0, x1] * fx
    b = lattice[y1, x0] * (1 - fx) + lattice[y1, x1] * fx
    return a * (1 - fy) + b * fy


def fbm(u, v, frequency, octaves, seed):
    result = np.zeros_like(u)
    amplitude = 0.5
    total = 0.0
    for octave in range(octaves):
        result += amplitude * value_noise(u, v, frequency * 2 ** octave, seed + octave)
        total += amplitude
        amplitude *= 0.5
    return result / total


def stack(*channels):
    return np.stack(channels, axis=-1)


def normal_from_height(height, strength):
    """Tangent space normal map (OpenGl: green points up in the image) from a height map."""
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5 * SIZE
    dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5 * SIZE
    # Image rows grow downwards, the bitangent (green) points upwards.
    n = stack(-dx * strength, dy * strength, np.ones_like(height))
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


def anisotropy_radial():
    # Circular brushing around the center: The direction is perpendicular to the radius. In tangent space x is +u
    # and y is -v (upwards in the image).
    u, v = grid()
    du, dv = u - 0.5, v - 0.5
    tx, ty = dv, du
    length = np.maximum(np.hypot(tx, ty), 1e-6)
    tx, ty = tx / length, ty / length
    return stack(tx * 0.5 + 0.5, ty * 0.5 + 0.5, np.ones_like(u), np.ones_like(u))


def anisotropy_weave():
    # Carbon fiber: Tiles that alternate between fibers along u and along v, with a little strength variation.
    u, v = grid()
    tiles = 16
    tu, tv = np.floor(u * tiles).astype(int), np.floor(v * tiles).astype(int)
    along_u = ((tu + tv) % 2) == 0
    tx = np.where(along_u, 1.0, 0.0)
    ty = np.where(along_u, 0.0, 1.0)
    fu, fv = (u * tiles) % 1.0, (v * tiles) % 1.0
    edge = np.minimum(np.minimum(fu, 1 - fu), np.minimum(fv, 1 - fv))
    strength = 0.6 + 0.4 * np.clip(edge * 8.0, 0.0, 1.0)
    return stack(tx * 0.5 + 0.5, ty * 0.5 + 0.5, strength, np.ones_like(u))


def carbon_fiber_albedo():
    u, v = grid()
    tiles = 16
    fu, fv = (u * tiles) % 1.0, (v * tiles) % 1.0
    tu, tv = np.floor(u * tiles).astype(int), np.floor(v * tiles).astype(int)
    along_u = ((tu + tv) % 2) == 0
    threads = np.where(along_u, np.abs(np.sin(fv * np.pi * 6.0)), np.abs(np.sin(fu * np.pi * 6.0)))
    c = 0.02 + 0.03 * threads
    return stack(c, c, c * 1.1, np.ones_like(u))


def thin_film_thickness():
    # r: weight (everywhere), g: thickness, swirling like oil on water.
    u, v = grid()
    warp = fbm(u, v, 4, 4, 11)
    t = 0.5 + 0.5 * np.sin((fbm(u + warp * 0.35, v + warp * 0.35, 3, 5, 23) * 6.0) * np.pi)
    thickness = 0.25 + 0.75 * t
    return stack(np.ones_like(u), thickness, np.zeros_like(u), np.ones_like(u))


def specular_mask():
    # Glossy tiles (weight 1) and matte tiles (weight 0) with tinted reflections on every second glossy one.
    u, v = grid()
    tiles = 6
    tu, tv = np.floor(u * tiles).astype(int), np.floor(v * tiles).astype(int)
    glossy = ((tu + tv) % 2) == 0
    tinted = glossy & (((tu // 2 + tv) % 2) == 0)
    r = np.where(tinted, 1.0, 1.0)
    g = np.where(tinted, 0.75, 1.0)
    b = np.where(tinted, 0.3, 1.0)
    return stack(r, g, b, np.where(glossy, 1.0, 0.0))


def subsurface_mask():
    # Stripes of subsurface (weight 1, reddish) between plain diffuse (weight 0).
    u, v = grid()
    stripes = 0.5 + 0.5 * np.sin(u * np.pi * 2.0 * 5.0)
    weight = np.clip((stripes - 0.35) * 4.0, 0.0, 1.0)
    return stack(np.full_like(u, 1.0), np.full_like(u, 0.55), np.full_like(u, 0.4), weight)


def alpha_holes():
    # Orange with round holes (alpha 0) in a grid.
    u, v = grid()
    tiles = 5
    fu, fv = (u * tiles) % 1.0 - 0.5, (v * tiles) % 1.0 - 0.5
    hole = np.hypot(fu, fv) < 0.3
    return stack(np.full_like(u, 1.0), np.full_like(u, 0.45), np.full_like(u, 0.1), np.where(hole, 0.0, 1.0))


def alpha_gradient():
    # Blue that fades out from the bottom to the top of the image.
    u, v = grid()
    return stack(np.full_like(u, 0.15), np.full_like(u, 0.45), np.full_like(u, 1.0), v)


def coat_bumps():
    # Round drops for the coat normal map.
    u, v = grid()
    tiles = 8
    fu, fv = (u * tiles) % 1.0 - 0.5, (v * tiles) % 1.0 - 0.5
    r = np.hypot(fu, fv) / 0.42
    height = np.where(r < 1.0, np.sqrt(np.maximum(1.0 - r * r, 0.0)), 0.0) * (0.42 / tiles)
    n = normal_from_height(height, 1.0)
    return stack(n[..., 0], n[..., 1], n[..., 2], np.ones_like(u))


def leaf():
    # A leaf shape (alpha mask) with veins in its color.
    u, v = grid()
    x = (u - 0.5) * 2.0
    y = (v - 0.5) * 2.0
    # Pointed ellipse along v.
    width = 0.55 * np.sqrt(np.maximum(1.0 - y * y, 0.0)) * (1.0 - 0.25 * y)
    inside = (np.abs(x) < width) & (np.abs(y) < 0.95)
    stem = (np.abs(x) < 0.02) & (y > 0.6)
    vein = np.abs(x) < 0.015 + 0.0 * y
    side = np.abs(np.sin((y + np.abs(x) * 1.2) * np.pi * 7.0)) < 0.08
    shade = 0.8 + 0.2 * fbm(u, v, 8, 3, 5)
    r = 0.18 * shade
    g = 0.45 * shade
    b = 0.08 * shade
    veins = (vein | side) & inside
    r = np.where(veins, 0.35, r)
    g = np.where(veins, 0.6, g)
    b = np.where(veins, 0.15, b)
    alpha = np.where(inside | stem, 1.0, 0.0)
    return stack(r, g, b, alpha)


def lava():
    # Glowing cracks between dark rock. Emission (rgb) and base color.
    u, v = grid()
    cells = fbm(u, v, 6, 4, 41)
    cracks = np.clip(1.0 - np.abs(cells - 0.5) * 14.0, 0.0, 1.0) ** 2
    glow = cracks * (0.6 + 0.4 * fbm(u, v, 12, 3, 43))
    emission = stack(glow, glow ** 2 * 0.45, glow ** 4 * 0.08, np.ones_like(u))
    rock = 0.05 + 0.06 * fbm(u, v, 16, 4, 47)
    albedo = stack(rock * (1.0 - cracks) + 0.3 * cracks, rock * (1.0 - cracks) + 0.1 * cracks, rock * (1.0 - cracks), np.ones_like(u))
    return emission, albedo


def wood():
    # Rings of a log seen from the side, with some noise in them.
    u, v = grid()
    noise = fbm(u, v * 0.25, 8, 4, 61)
    rings = 0.5 + 0.5 * np.sin((u * 18.0 + noise * 3.0) * np.pi * 2.0)
    rings = rings ** 3
    r = 0.42 + 0.15 * rings
    g = 0.22 + 0.08 * rings
    b = 0.09 + 0.03 * rings
    grain = 0.9 + 0.1 * fbm(u * 4.0, v * 0.5, 32, 2, 67)
    return stack(r * grain, g * grain, b * grain, np.ones_like(u))


def chipped_paint():
    # Red paint over steel with chips. base color and arm (r: occlusion, g: roughness, b: metalness).
    u, v = grid()
    chips = fbm(u, v, 8, 5, 71) > 0.6
    color = np.where(chips[..., None], np.array([0.62, 0.62, 0.64]), np.array([0.55, 0.05, 0.04]))
    albedo = np.concatenate([color, np.ones_like(u)[..., None]], axis=-1)
    arm = stack(np.ones_like(u), np.where(chips, 0.3, 0.55), np.where(chips, 1.0, 0.0), np.ones_like(u))
    return albedo, arm


def pixels():
    # The pixels of a display: Rows of red, green and blue subpixels showing a gradient.
    u, v = grid()
    columns = 64
    fu = (u * columns) % 1.0
    picture = stack(0.5 + 0.5 * np.sin(u * 6.0), 0.5 + 0.5 * np.sin(v * 5.0 + 1.0), 0.5 + 0.5 * np.cos(u * 4.0 + v * 3.0))
    sub = np.floor(fu * 3.0).astype(int)
    mask = np.stack([sub == 0, sub == 1, sub == 2], axis=-1).astype(float)
    gap = ((v * columns) % 1.0) > 0.85
    emission = picture * mask * np.where(gap, 0.0, 1.0)[..., None]
    return np.concatenate([emission, np.ones_like(u)[..., None]], axis=-1)


if __name__ == "__main__":
    write_png("AnisotropyRadial.png", anisotropy_radial())
    write_png("AnisotropyWeave.png", anisotropy_weave())
    write_png("CarbonFiber.png", carbon_fiber_albedo(), srgb=True)
    write_png("ThinFilmThickness.png", thin_film_thickness())
    write_png("SpecularMask.png", specular_mask(), srgb=True)
    write_png("SubsurfaceMask.png", subsurface_mask(), srgb=True)
    write_png("AlphaHoles.png", alpha_holes(), srgb=True)
    write_png("AlphaGradient.png", alpha_gradient(), srgb=True)
    write_png("CoatBumps.png", coat_bumps())
    write_png("Leaf.png", leaf(), srgb=True)
    lava_emission, lava_albedo = lava()
    write_png("LavaEmission.png", lava_emission, srgb=True)
    write_png("LavaAlbedo.png", lava_albedo, srgb=True)
    write_png("Wood.png", wood(), srgb=True)
    paint_albedo, paint_arm = chipped_paint()
    write_png("ChippedPaintAlbedo.png", paint_albedo, srgb=True)
    write_png("ChippedPaintArm.png", paint_arm)
    write_png("Pixels.png", pixels(), srgb=True)
