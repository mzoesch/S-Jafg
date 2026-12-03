// Copyright mzoesch. All rights reserved.

///
/// A pbr material for eyeballs: A wet sphere whose front is a clear cornea, through which an iris is seen deeper
/// inside. Opaque and single sided (Materials/Eye).
///
/// The eyeball is a sphere with smooth normals that looks along +z of its mesh. Its center and its radius come from
/// the vertices (the position, the normal and the curvature), so the texture coordinates of the mesh are not used and
/// any sphere works without being unwrapped. Seen through the cornea, the iris is a disc in a plane a little below the
/// surface: The view refracts into the eye at the surface and hits that plane where the iris is looked up. So the iris
/// keeps its depth from every angle, as do real ones.
///
/// The parameters of the material mean:
/// - base_color:          The color of the iris. Its structure (fibers, crypts, the collarette, the dark limbal ring)
///                        is procedural around it.
/// - subsurface_color:    The color of the sclera (the white of the eye), which is also its base color.
/// - subsurface_weight:   How much the sclera scatters light below its surface. The iris and the pupil do not.
/// - emission_color:      The color the iris glows with, times emission_luminance. The pupil does not glow. Some of the
///                        glow scatters into the sclera around the cornea.
/// - coat_*:              The cornea and the film of tears on top of everything, which give the sharp highlights.
/// - specular_roughness:  Of the sclera below the tears. The iris is rough.
/// - Everything else as in Pbr.slang. Textures are not used.
///

#include "Jafg.slang"
#include "Jafg/StaticMeshVertex.slang"
#include "Jafg/Pbr.slang"

/// Index of refraction of the cornea and the aqueous humor behind it, through which the iris is seen.
static const float EYE_REFRACTIVE_INDEX = 1.336;
/// Where the plane of the iris is: Its distance from the center of the eye along the view of the eye, in radii.
static const float IRIS_PLANE = 0.88;
/// The radius of the iris in that plane, in radii of the eye. About 12 mm across on an eye of 30 mm.
static const float IRIS_RADIUS = 0.4;
/// The radius of the pupil, in radii of the iris.
static const float PUPIL_RADIUS = 0.34;

struct FRInput
{
    float4 pos: SV_POSITION;
    float3 translation: TRANSLATION;
    float3 normal: NORMAL;
    float2 uv: TEXCOORD0;
    float4 tangent: TANGENT;
    float curvature: CURVATURE;

    /// The center of the eyeball and its radius in the world.
    nointerpolation float4 eye_sphere: EYESPHERE;
    /// Where the eye looks (z of the mesh) and its x, in the world. Not normalized.
    nointerpolation float3 eye_forward: EYEFORWARD;
    nointerpolation float3 eye_right: EYERIGHT;
};

[[shader("vertex")]]
FRInput vertMain(Jafg::StaticMeshVertex input)
{
    float4 world_pos = mul(request.model, float4(input.pos, 1.0));

    FRInput result;

    result.pos = mul(world_data.proj, mul(world_data.view, world_pos));
    result.translation = world_pos.xyz;
    float3x3 model = (float3x3)request.model;
    result.normal = normalize(mul(model, input.normal));
    result.uv = input.uv;
    result.tangent = float4(mul(model, input.tangent.xyz), determinant(model) < 0.0 ? -input.tangent.w : input.tangent.w);
    result.curvature = Jafg::static_mesh_world_curvature(model, input.normal, input.curvature);

    // The normal of a sphere points away from its center, which is one radius (the inverse of the curvature) behind
    // every vertex. Every vertex finds the same center.
    float radius = 1.0 / max(input.curvature, 1e-3);
    float3 center = input.pos - normalize(input.normal) * radius;
    float scale = pow(abs(determinant(model)), 1.0 / 3.0);
    result.eye_sphere = float4(mul(request.model, float4(center, 1.0)).xyz, radius * scale);
    result.eye_forward = mul(model, float3(0.0, 0.0, 1.0));
    result.eye_right = mul(model, float3(1.0, 0.0, 0.0));

    return result;
}

//////////////////////////////////////////////////////////////////////////
// Noise.
//////////////////////////////////////////////////////////////////////////

/// Pseudo-random value in [0,1) for a lattice point. [Hoskins 2014, "Hash without Sine"]
float _hash(float3 p)
{
    p = frac(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return frac((p.x + p.y) * p.z);
}

/// Smooth value noise in [0,1].
float _noise(float3 p)
{
    float3 i = floor(p);
    float3 f = frac(p);
    float3 u = f * f * (3.0 - 2.0 * f);
    return lerp(
        lerp(lerp(_hash(i + float3(0, 0, 0)), _hash(i + float3(1, 0, 0)), u.x),
             lerp(_hash(i + float3(0, 1, 0)), _hash(i + float3(1, 1, 0)), u.x), u.y),
        lerp(lerp(_hash(i + float3(0, 0, 1)), _hash(i + float3(1, 0, 1)), u.x),
             lerp(_hash(i + float3(0, 1, 1)), _hash(i + float3(1, 1, 1)), u.x), u.y), u.z);
}

///
/// Noise whose features are about one unit of p, faded to its mean (0.5) where they get smaller than about a pixel
/// (footprint: the units of p per pixel). Keeps the fine structure from flickering at a distance.
///
float _filtered_noise(float3 p, float footprint)
{
    return lerp(_noise(p), 0.5, saturate(footprint * 1.5 - 0.5));
}

//////////////////////////////////////////////////////////////////////////
// Parts of the eye.
//////////////////////////////////////////////////////////////////////////

float _luminance(float3 color)
{
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

///
/// The albedo of the iris (and the pupil) at q, in radii of the iris (the pupil is around zero, the limbus at one).
/// glow: How much of the emission of the iris is there. pixel: Radii of the iris per pixel.
///
float3 _iris(float2 q, float3 color, float pixel, out float glow)
{
    float rho = length(q);
    float angle = atan2(q.y, q.x);
    float2 ring = float2(cos(angle), sin(angle));

    // Stroma: Fibers that run from the pupil to the limbus, a little wavy. Noise on circles around the pupil is
    // stretched along the radius, which makes streaks. Its features shrink with the radius of their circle.
    float warp = 0.06 * (_noise(float3(q * 5.0, 3.1)) - 0.5);
    float2 wavy = float2(cos(angle + warp), sin(angle + warp));
    float coarse = _filtered_noise(float3(wavy * 9.0, rho * 2.5), pixel * 9.0);
    float fine = _filtered_noise(float3(wavy * 26.0, rho * 4.0 + 7.3), pixel * 26.0);
    float finest = _filtered_noise(float3(wavy * 60.0, rho * 6.0 + 1.7), pixel * 60.0);
    float fibers = saturate(0.45 * coarse + 0.35 * fine + 0.2 * finest);
    fibers = smoothstep(0.25, 0.8, fibers);

    // The collarette: A wavy ridge about halfway out that splits the pupillary zone from the ciliary zone.
    float collarette_radius = 0.56 + 0.05 * (_noise(float3(ring * 3.0, 11.0)) - 0.5) + 0.03 * (_noise(float3(ring * 9.0, 5.0)) - 0.5);
    float collarette = exp(-pow((rho - collarette_radius) / 0.035, 2.0));
    float pupillary = 1.0 - smoothstep(collarette_radius - 0.02, collarette_radius + 0.02, rho);

    // Crypts: Small dark pits of the stroma just outside of the collarette, longer along the radius than across.
    float crypt = _filtered_noise(float3(ring * 18.0, rho * 7.0 + 2.0), pixel * 18.0);
    crypt = smoothstep(0.68, 0.82, crypt) * smoothstep(collarette_radius, collarette_radius + 0.05, rho) * (1.0 - smoothstep(0.75, 0.88, rho));

    // Contraction furrows: Faint rings in the outer part.
    float furrows = 0.5 + 0.5 * cos(rho * 70.0 + 4.0 * _noise(float3(ring * 4.0, 1.0)));
    furrows = lerp(furrows, 0.5, saturate(pixel * 12.0)) * smoothstep(0.7, 0.85, rho);

    // The fibers are lighter and less saturated than the stroma between them. The pupillary zone is darker and warmer,
    // as many irises are around their pupil (central heterochromia).
    float3 gray = _luminance(color).xxx;
    float3 light = lerp(color, gray, 0.3) * 1.45 + 0.02;
    float3 dark = color * 0.55;
    float3 albedo = lerp(dark, light, fibers);
    albedo = lerp(albedo, albedo * float3(1.1, 0.85, 0.6) * 0.8, pupillary * 0.55);
    albedo *= 1.0 + 0.35 * collarette;
    albedo *= 1.0 - 0.4 * crypt;
    albedo *= 1.0 - 0.15 * furrows;

    // The limbal ring: The iris darkens towards its edge.
    float limbal = smoothstep(0.78, 1.0, rho);
    albedo *= 1.0 - 0.75 * limbal;

    // The pupil and its dark frill (the pupillary ruff).
    float edge = max(pixel, 0.012);
    float pupil = 1.0 - smoothstep(PUPIL_RADIUS - edge, PUPIL_RADIUS + edge, rho);
    float ruff = exp(-pow((rho - PUPIL_RADIUS - 0.03) / 0.025, 2.0)) * (0.6 + 0.4 * _filtered_noise(float3(ring * 30.0, 4.0), pixel * 30.0));
    albedo = lerp(albedo, albedo * 0.3, ruff);
    albedo = lerp(albedo, float3(0.006, 0.006, 0.006), pupil);

    // The glow keeps the structure: The fibers glow more than the stroma between them, most of all around the pupil.
    float inner = exp(-pow((rho - PUPIL_RADIUS - 0.12) / 0.12, 2.0));
    glow = (1.0 - pupil) * (0.25 + 0.75 * fibers * fibers + 0.5 * inner) * (1.0 - 0.7 * limbal) * (1.0 - 0.5 * crypt) * (1.0 - 0.6 * ruff);
    return clamp(albedo, 0.0, 0.9);
}

///
/// The albedo of the sclera at the direction d from the center of the eye (in the frame of the eye, z where it
/// looks): The color of the material with veins and a pink tint towards the back, where the conjunctiva carries blood.
/// pixel: Radii of the eye per pixel.
///
float3 _sclera(float3 d, float3 color, float pixel)
{
    float back = 1.0 - smoothstep(0.1, 0.75, d.z);

    // Veins: They run from the back towards the cornea, wind a little and fork. Ridges of noise that is stretched
    // along the angle from the view of the eye, so they mostly run along it. They thin out before the cornea.
    float theta = acos(clamp(d.z, -1.0, 1.0));
    float2 ring = d.xy * rsqrt(max(dot(d.xy, d.xy), 1e-8));
    float3 warp = float3(_noise(d * 4.0 + 3.0), _noise(d * 4.0 + 9.0), _noise(d * 4.0 + 17.0)) - 0.5;
    float3 p = float3(ring * 9.0, theta * 2.5) + warp * 1.2;
    // One unit of p is about a tenth of a radius along the ring.
    float footprint = pixel * 12.0;
    float vein = pow(1.0 - abs(2.0 * _filtered_noise(p, footprint) - 1.0), 18.0);
    float branch = pow(1.0 - abs(2.0 * _filtered_noise(p * 2.1 + 5.0, footprint * 2.1) - 1.0), 26.0);
    vein = max(vein, 0.6 * branch) * smoothstep(0.5, 1.1, theta);
    // Thinner than a pixel, they would only flicker.
    vein *= saturate(1.5 - pixel * 30.0);

    float3 albedo = lerp(color, color * float3(1.0, 0.86, 0.84), back);
    return lerp(albedo, float3(0.5, 0.1, 0.08), vein * (0.25 + 0.55 * back));
}

[[shader("fragment")]]
float4 fragMain(FRInput input): SV_TARGET
{
    Jafg::PbrMaterial material = materials[request.material];
    SamplerState sampler = samplers[NonUniformResourceIndex(material.sampler)];

    float3 cam_pos = float3(world_data.cam_pos_x, world_data.cam_pos_y, world_data.cam_pos_z);
    float3 center = input.eye_sphere.xyz;
    float radius = max(input.eye_sphere.w, 1e-5);
    float3 forward = normalize(input.eye_forward);
    float3 right = normalize(input.eye_right - forward * dot(input.eye_right, forward));
    float3 up = cross(forward, right);

    // On the sphere instead of on the flat triangles: Smooth highlights, whatever the tessellation.
    float3 n = normalize(input.normal);
    float3 surface_pos = center + n * radius;
    float3 v = normalize(cam_pos - surface_pos);
    float3 d = float3(dot(n, right), dot(n, up), dot(n, forward));

    // Through the cornea onto the plane of the iris.
    float3 t = refract(-v, n, 1.0 / EYE_REFRACTIVE_INDEX);
    float along = min(dot(t, forward), -1e-3);
    float depth = max(d.z - IRIS_PLANE, 0.0) * radius;
    float3 hit = surface_pos + t * (depth / -along);
    float3 from_center = hit - center;
    float2 q = float2(dot(from_center, right), dot(from_center, up)) / (radius * IRIS_RADIUS);

    // Derivatives in uniform control flow: How much of the iris and of the eye a pixel covers.
    float iris_pixel = max(length(fwidth(q)), 1e-4);
    float eye_pixel = max(length(fwidth(d)), 1e-4);

    // The cornea ends where the plane of the iris meets the sphere. The sclera overlaps its edge a little.
    float cornea_radius = sqrt(1.0 - IRIS_PLANE * IRIS_PLANE);
    float surface_radius = length(d.xy);
    float sclera_weight = d.z < 0.0 ? 1.0 : smoothstep(cornea_radius - 0.06, cornea_radius + 0.01, surface_radius);
    // Behind the cornea, outside of the iris: The dark angle where the iris meets the sclera.
    float iris_weight = 1.0 - smoothstep(0.97, 1.06, length(q));

    float glow;
    float3 iris = _iris(q, saturate(material.base_color), iris_pixel, glow);
    float3 chamber = saturate(material.base_color) * 0.05;
    float3 inside = lerp(chamber, iris, iris_weight);
    float3 sclera = _sclera(d, saturate(material.subsurface_color), eye_pixel);

    Jafg::PbrSurface surface = Jafg::evaluate_pbr_surface(material, sampler, Jafg::pbr_material_uv(material, input.uv));
    surface.base_color = lerp(inside, sclera, sclera_weight);
    surface.subsurface_color = sclera;
    surface.subsurface_weight = saturate(material.subsurface_weight) * sclera_weight;
    surface.specular_roughness = lerp(0.7, surface.specular_roughness, sclera_weight);
    // The glow of the iris, and what scatters out of it into the sclera around the cornea.
    float halo = d.z > 0.0 ? 0.2 * exp(-max(surface_radius - cornea_radius, 0.0) / 0.1) : 0.0;
    surface.emission *= glow * iris_weight * (1.0 - sclera_weight) + halo * sclera_weight;
    // The iris is lit as the flat (slightly domed) disc it is, below the curved cornea.
    float3 iris_normal = forward + 0.25 * (right * q.x + up * q.y) * saturate(1.0 - length(q));
    surface.base_normal = lerp(iris_normal, n, sclera_weight);

    Jafg::PbrGeometry geometry;
    geometry.world_pos = surface_pos;
    geometry.normal = n;
    geometry.uv = input.uv;
    geometry.tangent = input.tangent;
    geometry.frag_coord = input.pos;
    geometry.front_facing = true;
    geometry.curvature = input.curvature;

    Jafg::PbrResult result = Jafg::evaluate_pbr_lighting(material, geometry, surface, false);
    return float4(result.radiance, 1.0);
}
