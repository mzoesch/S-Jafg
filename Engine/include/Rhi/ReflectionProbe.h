// Copyright mzoesch. All rights reserved.

#pragma once

#include "Rhi/RenderTarget.h"
#include "Rhi/Material.h"
#include "Rhi/Objects.h"
#include "Framework/EditorForward.h"

namespace Jafg
{

class LWorld;
class APersonaController;
struct LDrawList;

namespace PC
{

//# @see Content/Shaders/src/ReflectionProbe.Octahedral.slang
struct ReflectionProbeOctahedral final: rhi::pc_template<ReflectionProbeOctahedral, vk::ShaderStageFlagBits::eVertex, vk::ShaderStageFlagBits::eFragment>
{
    LMat4F FaceViewProj;
    LVec2F TileMin;
    LVec2F TileSize;
    LVec2F TargetExtent;
    f32 FaceBorder;
    f32 _pad0;
};
static_assert(rhi::pc<ReflectionProbeOctahedral>);
static_assert(sizeof(ReflectionProbeOctahedral) == 96, "Is the shader also modified?");

//# @see Content/Shaders/src/ReflectionProbe.Filter.slang
struct ReflectionProbeFilter final: rhi::pc_template<ReflectionProbeFilter, vk::ShaderStageFlagBits::eVertex, vk::ShaderStageFlagBits::eFragment>
{
    LVec2F TargetExtent;
    //# Perceptual. Negative for the diffuse light.
    f32 Roughness;
    u32 SampleCount;
};
static_assert(rhi::pc<ReflectionProbeFilter>);
static_assert(sizeof(ReflectionProbeFilter) == 16, "Is the shader also modified?");

} /* ~Namespace PC */

//#
//# What the surroundings of a place look like from it, for the reflections of the surfaces around it: A live probe that
//# renders the world into the six faces of a cube from the eye of a viewer, one face per frame, and then turns them into
//# octahedral maps that are sampled through the global bindless array:
//#
//# - The specular map: One mip per perceptual roughness (from 0 at mip 0 to 1 at the last one), each the light that a
//#   surface of that roughness reflects in a direction. @see #GetSpecularTexture
//# - The irradiance map: The light that a surface facing a direction diffuses. @see #GetIrradianceTexture
//# - The distance map: How far the probe sees in a direction (m), from a depth prepass of each face. Reflections follow
//#   their rays that far, so that they are where they would be seen from the surface (parallax). @see #GetDistanceTexture
//#
//# The color maps are 8 bits per channel (sRGB), like the scene: Light brighter than the white of the display is clamped.
//# The distance map is a 16-bit float. There are two of each. The maps that are made are never the ones that are sampled, so a whole set is replaced at once, once all
//# six faces are new. Directions are mapped with Content/Shaders/include/Jafg/Octahedral.slang.
//#
class ENGINE_API LReflectionProbe final
{
public:

    //# The size of a face of the cube in pixels by default. The octahedral maps are twice as large. @see #Initialize
    static constexpr u32 DefaultFaceExtent{ 128 };
    //# The size of the irradiance map in pixels.
    static constexpr u32 IrradianceExtent{ 32 };
    //# Of the specular map: From a mirror to the roughest surface.
    static constexpr u32 SpecularMips{ 6 };
    static constexpr u32 FaceCount{ 6 };

    LReflectionProbe() = default;
    PROHIBIT_REALLOC_OF_ANY_FORM(LReflectionProbe)
    //# Waits for the device if initialized.
    ~LReflectionProbe();

    //# @param InFaceExtent The size of a face of the cube in pixels, a power of two.
    void Initialize(LFrontend& Frontend, u32 InFaceExtent = DefaultFaceExtent);
    NODISCARD FORCEINLINE bool IsInitialized() const noexcept { return !!*this->Map.Image; }
    //# Frees the images (e.g., to initialize again with another size). Waits for the device.
    void Release();
    NODISCARD FORCEINLINE constexpr u32 GetFaceExtent() const noexcept { return this->FaceExtent; }

    //#
    //# Once per frame before any pass is recorded: Which face is rendered and which maps are sampled this frame. The
    //# maps that #Record finished in an earlier frame are sampled from now on.
    //#
    void BeginFrame() noexcept;

    struct LRecordInfo final
    {
        LWorld const& World;
        //# Of the viewer. The probe is at its translation.
        LWorldEye const& Eye;
        //# Its first-person body is drawn as the viewer sees it (e.g., without the head that the eye is in).
        APersonaController const* Viewer{};
        //# The draws of the frame. @see LWorld::DrawInfo::DrawList
        LDrawList const* DrawList{};
        //# The lights of the frame, already uploaded. @see LWorld::UploadPbrLights
        vk::DescriptorSet LightSet;
        EWorldRenderFlags Preferences{ EWorldRenderBits::All };
    };
    //# Renders the face of this frame and, once all faces are new, the maps. May run on a worker thread.
    void Record(LRenderInfo const& Info, LRecordInfo const& Record);

    //# Bindless indices of the maps of this frame, or #rhi::invalid_resource_index until the first ones are made.
    NODISCARD rhi::resource_index_t GetSpecularTexture() const noexcept;
    NODISCARD rhi::resource_index_t GetIrradianceTexture() const noexcept;
    NODISCARD rhi::resource_index_t GetDistanceTexture() const noexcept;
    //# Where the maps of this frame were made from.
    NODISCARD LWorldVec3 GetCenter() const noexcept;

private:

    struct LImage final
    {
        rhi::device_image Image;
        //# Of every mip, to sample.
        vk::raii::ImageView View{ nullptr };
        //# One per mip, to render into.
        TArray<vk::raii::ImageView> MipViews;
        u32 Mips{};
        vk::Extent2D Extent;
        rhi::resource_index_t BindlessIndex{ rhi::invalid_resource_index };
    };
    NODISCARD LImage MakeImage(u32 Width, u32 Height, u32 Mips, vk::ImageUsageFlags Usage, vk::Format Format) const;

    //# The eye of a face, at a translation.
    NODISCARD static LWorldEye GetFaceEye(u32 Face, LWorldEye const& Viewer) noexcept;
    //# The view and the projection of a face, as the world draws it, without the translation.
    NODISCARD static LMat4F GetFaceViewProj(u32 Face, LWorldEye const& Viewer) noexcept;

    void RecordFace(LRenderInfo const& Info, LRecordInfo const& Record, u32 Face);
    void RecordMaps(LRenderInfo const& Info, LRecordInfo const& Record, u32 Set);

    LFrontend* Frontend{};
    u32 FaceExtent{};
    u32 MapExtent{};

    LRenderTarget FaceTarget;
    //# The faces side by side, 3 x 2, and the linear view space depth of them.
    LImage Atlas;
    LImage DepthAtlas;
    bool bAtlasWritten{};
    //# The octahedral map of the faces with mips, which the filters sample.
    LImage Map;
    std::array<LImage, 2> Specular;
    std::array<LImage, 2> Irradiance;
    std::array<LImage, 2> Distance;
    std::array<LWorldVec3, 2> Centers{};

    LMaterialInstanceRef OctahedralInstance;
    //# Samples #Map, for both the specular and the irradiance maps.
    LMaterialInstanceRef FilterInstance;
    LMaterialInstanceRef DistanceInstance;
    //# Draws the depth of the faces.
    LMaterialInstanceRef DepthInstance;

    //# The data of the world of a face, per frame in flight.
    rhi::frame_array<rhi::mapped_device_buffer> WorldBuffers;
    rhi::frame_array<vk::raii::DescriptorSet> WorldSets JAFG_VK_FRAME_ARRAY_INIT(nullptr);

    //# The face of this frame.
    u32 Face{};
    //# The set of maps that is sampled, and whether the other one was made since.
    u32 Current{};
    bool bMadeOther{};
    bool bAnyMade{};
    //# The eye that the faces of this round were rendered from, so that they all fit together.
    std::optional<LWorldEye> RoundEye;
};

} /* ~Namespace Jafg */
