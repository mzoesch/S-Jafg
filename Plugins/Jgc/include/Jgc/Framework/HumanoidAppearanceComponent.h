// Copyright mzoesch. All rights reserved.

#pragma once

#include "Framework/ActorComponent.h"
#include "Rhi/PhysicalRendering.h"
#include "Jgc/Framework/HumanoidHair.h"
#include "HumanoidAppearanceComponent.generated.h"

namespace Jafg
{

class ASkeletalMeshComponent;

} /* ~Namespace Jafg */

namespace Jgc
{

//# The eyes of a humanoid, as seen by itself: Its left eye is on the right of a viewer that faces it.
enum struct EHumanoidEye: u8
{
    Left,
    Right,
};
inline constexpr std::array HumanoidEyes{ EHumanoidEye::Left, EHumanoidEye::Right };
NODISCARD JGC_API LStringView GetHumanoidEyeName(EHumanoidEye Eye) noexcept;

//# The look of one eye. Every value is in [0,1].
struct LHumanoidEye final
{
    //#
    //# The color of the iris in HSV (of sRGB): Its hue around the color wheel (red at 0 and 1, green at 1/3, blue at
    //# 2/3), how saturated and how bright it is. Brown by default.
    //#
    f32 Hue{ 0.07f };
    f32 Saturation{ 0.7f };
    f32 Brightness{ 0.45f };
    //# How much the iris glows in its own color (at full brightness), from not at all (0) to brighter than white (1).
    f32 Glow{ 0.0f };

    NODISCARD bool operator==(LHumanoidEye const&) const = default;
};

//# A color to pick from. @see #GetHumanoidEyeColorPresets and #GetHumanoidHairColorPresets
struct LHumanoidColorPreset final
{
    LStringView Name;
    f32 Hue;
    f32 Saturation;
    f32 Brightness;
};
//# Natural colors of irises first (from dark brown to pale blue), then unnatural ones.
NODISCARD JGC_API std::span<LHumanoidColorPreset const> GetHumanoidEyeColorPresets() noexcept;

//# A stop of a color ramp of the hair: A color in HSV (of sRGB), as of #LHumanoidEye, at a place. Every value is in [0,1].
struct LHumanoidHairStop final
{
    f32 Hue{};
    f32 Saturation{};
    f32 Brightness{};
    //# Where along the strand, from its root (0) to its tip (1).
    f32 Position{};

    NODISCARD bool operator==(LHumanoidHairStop const&) const = default;
};
//# The colors that a hair can have at once. Every strand has one of them.
enum struct EHumanoidHairColor: u8
{
    //# Of all strands that do not have the random color.
    Main,
    //# Of random strands. How many is up to #LHumanoidAppearance::HairRandomness.
    Random,
};
inline constexpr std::array HumanoidHairColors{ EHumanoidHairColor::Main, EHumanoidHairColor::Random };
//# How the colors between the stops of a color ramp are interpolated, as by the color ramps of Blender.
enum struct EHumanoidHairRampMode: u8 /* Stable across slang. @see Content/Shaders/src/Hair.slang */
{
    Linear,
    //# Slower close to the stops.
    Ease,
    //# The color of the stop before, without any blending.
    Constant,
    //# Smooth through every stop.
    Cardinal,
    //# Smoother, but only near the stops instead of through them.
    BSpline,
};
inline constexpr std::array HumanoidHairRampModes{
    EHumanoidHairRampMode::Linear, EHumanoidHairRampMode::Ease, EHumanoidHairRampMode::Constant,
    EHumanoidHairRampMode::Cardinal, EHumanoidHairRampMode::BSpline,
    };
NODISCARD JGC_API LStringView GetHumanoidHairRampModeName(EHumanoidHairRampMode Mode) noexcept;
//# A color of the hair and how the strands that have it look. Every value is in [0,1].
struct LHumanoidHairColor final
{
    static constexpr std::size_t MinStops{ 2 };
    static constexpr std::size_t MaxStops{ 4 };

    //#
    //# The color from the root to the tip, like a color ramp in Blender: Interpolated between its stops (#RampMode). From
    //# #MinStops to #MaxStops stops. The first one is the color of the root and the last one that of the tip, but they
    //# need not be ordered by their position.
    //#
    TArray<LHumanoidHairStop> Ramp{ {.Position = 0.0f}, {.Position = 1.0f} };
    EHumanoidHairRampMode RampMode{ EHumanoidHairRampMode::Linear };
    //# From hair (0) to metal wires (1).
    f32 Metalness{ 0.0f };
    //# From wet, shiny (0) to dull (1).
    f32 Roughness{ 0.5f };
    //# How much these strands glow in their own color (at full brightness), from not at all (0) to brighter than white (1).
    f32 Glow{ 0.0f };

    NODISCARD bool operator==(LHumanoidHairColor const&) const = default;
};
//# The color of the ramp (@see #LHumanoidHairColor::Ramp) at a position in sRGB (each channel in [0,1]), e.g., to show it.
NODISCARD JGC_API LVec3F GetHumanoidHairRampDisplayColor(LHumanoidHairColor const& Color, f32 Position) noexcept;
//#
//# Adds a stop before the last one, in the middle between both, with the color that the ramp has there. So a linear
//# ramp looks the same until the stop is changed. Noop if it already has #LHumanoidHairColor::MaxStops.
//#
JGC_API void AddHumanoidHairStop(LHumanoidHairColor& Color);
//# Natural colors of hair first (from black to white), then dyed ones.
NODISCARD JGC_API std::span<LHumanoidColorPreset const> GetHumanoidHairColorPresets() noexcept;

//#
//# How a humanoid looks apart from its proportions (@see #LHumanoidShape): Its skin, its hair and its eyes. Every value
//# but the hair is in [0,1] unless noted.
//#
struct LHumanoidAppearance final
{
    //# From very fair (0) to very deep (1): How much melanin the skin has.
    f32 SkinTone{ 0.2f };
    //# From cool, pink (0) over neutral (0.5) to warm, golden (1).
    f32 SkinUndertone{ 0.5f };
    //# How much the blood shows through: The red of the light that scatters below the surface.
    f32 SkinFlush{ 0.5f };
    //# From matte (0) to oily (1): The thin layer of sebum on top.
    f32 SkinShine{ 1.0f / 3.0f };

    //#
    //# How old the skin looks, from about 18 (0) to about 90 years (1, @see #GetHumanoidAgeInYears): Wrinkles that
    //# deepen, crepey skin, a tone that gets uneven and a little sallow, veins that show more, drier skin.
    //#
    f32 Age{ 0.17f };
    //# How blotchy the tone is: Patches of more and less melanin and blood, a few centimeters large.
    f32 SkinUnevenness{ 0.3f };
    //# How much the veins show through where the skin is thin (the wrists, the backs of the hands, ...).
    f32 Veins{ 0.4f };
    //# How many freckles: Across the nose and the cheeks first, then the shoulders, the arms and the rest.
    f32 Freckles{ 0.0f };
    //# How many moles, anywhere but the palms and the soles.
    f32 Moles{ 0.35f };
    //# How many age spots (sun spots): On the face, the scalp and the backs of the hands first.
    f32 AgeSpots{ 0.0f };
    //# How many blemishes (red bumps): On the face first, then the chest and the back.
    f32 Blemishes{ 0.05f };
    //#
    //# Which of the freckles, moles, age spots and blemishes that a body can have this one has. Two humanoids with as
    //# many marks look alike only with the same pattern.
    //#
    f32 SkinPattern{ 0.0f };

    //#
    //# The name of a hair of the hair file (a node of it, @see #AHumanoidAppearanceComponent::HairFile). Empty is bald,
    //# as is a name that the file does not have.
    //#
    LString Hair{ "Hair_Style1" };
    //#
    //# The main and the random color, with looks of their own (@see #EHumanoidHairColor). By default those of the
    //# material HairCard1 of Rigged/Human/Hair.blend (its "Color A" and "Color B").
    //#
    std::array<LHumanoidHairColor, HumanoidHairColors.size()> HairColors{
        LHumanoidHairColor{
            .Ramp = {{.Hue = 0.0512f, .Saturation = 0.88f, .Brightness = 0.0861f, .Position = 0.0f},
                     {.Hue = 0.0988f, .Saturation = 0.7917f, .Brightness = 0.5152f, .Position = 0.083f}},
            .Metalness = 0.09f, .Roughness = 0.59f,
            },
        LHumanoidHairColor{
            .Ramp = {{.Hue = 0.6693f, .Saturation = 1.0f, .Brightness = 0.2478f, .Position = 0.125f},
                     {.Hue = 0.6633f, .Saturation = 1.0f, .Brightness = 0.6422f, .Position = 0.267f}},
            .Metalness = 0.09f, .Roughness = 0.59f,
            },
        };
    NODISCARD FORCEINLINE LHumanoidHairColor& GetHairColor(EHumanoidHairColor Color) noexcept { return this->HairColors[std::to_underlying(Color)]; }
    NODISCARD FORCEINLINE LHumanoidHairColor const& GetHairColor(EHumanoidHairColor Color) const noexcept { return this->HairColors[std::to_underlying(Color)]; }
    //# The random factor: The share of the strands that have the random color, from none (0) over about half of them (0.5) to all (1).
    f32 HairRandomness{ 0.0f };

    //# One per eye (@see #EHumanoidEye), so that they can differ.
    std::array<LHumanoidEye, HumanoidEyes.size()> Eyes{};
    NODISCARD FORCEINLINE constexpr LHumanoidEye& GetEye(EHumanoidEye Eye) noexcept { return this->Eyes[std::to_underlying(Eye)]; }
    NODISCARD FORCEINLINE constexpr LHumanoidEye const& GetEye(EHumanoidEye Eye) const noexcept { return this->Eyes[std::to_underlying(Eye)]; }

    NODISCARD bool operator==(LHumanoidAppearance const&) const = default;
};

//# One continuous value of #LHumanoidAppearance, e.g., to show it as a slider.
struct LHumanoidAppearanceParameter final
{
    //# "Skin", "Complexion", "Marks" (all of the skin) or "Random" (the hair). Parameters of the same group follow each other.
    LStringView Group;
    LStringView DisplayName;
    f32 LHumanoidAppearance::* Value;
    f32 Min;
    f32 Max;
    //# What a slider shows at Min and at Max, in whole steps (percent by default, years for the age).
    f32 DisplayMin{ 0.0f };
    f32 DisplayMax{ 100.0f };
};

//# The years that an age (@see #LHumanoidAppearance::Age) looks like.
NODISCARD JGC_API f32 GetHumanoidAgeInYears(f32 Age) noexcept;
//# Whether a group of #LHumanoidAppearanceParameter is about the skin (else about the hair).
NODISCARD JGC_API bool IsHumanoidSkinGroup(LStringView Group) noexcept;
//# Whether two appearances have the same skin (every value of its groups, @see #IsHumanoidSkinGroup).
NODISCARD JGC_API bool HasSameHumanoidSkin(LHumanoidAppearance const& A, LHumanoidAppearance const& B) noexcept;
//# Whether the hairs of two appearances have the same colors, glow, ... (everything but the hair itself).
NODISCARD JGC_API bool HasSameHumanoidHairLook(LHumanoidAppearance const& A, LHumanoidAppearance const& B) noexcept;

//# The continuous values of the skin and the hair of #LHumanoidAppearance (all but the hair itself and the colors of the hair and the eyes), the skin first.
NODISCARD JGC_API std::span<LHumanoidAppearanceParameter const> GetHumanoidAppearanceParameters() noexcept;
//# Clamps every value into its range (@see #GetHumanoidAppearanceParameters).
NODISCARD JGC_API LHumanoidAppearance ClampHumanoidAppearance(LHumanoidAppearance Appearance) noexcept;

//#
//# The skin parameters of a material for an appearance: Base and subsurface colors (linear), the shine (coat and
//# specular roughness), and the shader parameters of Materials/Skin of Jafg (its age, its marks, ..., @see
//# Content/Shaders/src/Skin.slang). Everything else is kept from #Template. The default appearance is close to
//# Materials/HumanSkin.
//#
NODISCARD JGC_API Jafg::LPbrMaterialParameters MakeSkinParameters(Jafg::LPbrMaterialParameters Template, LHumanoidAppearance const& Appearance) noexcept;
//#
//# The parameters of a material for the hair of an appearance (Materials/Hair, @see Content/Shaders/src/Hair.slang): Its
//# colors (linear) with their looks, and the random factor. Everything else is kept from #Template. The default appearance is
//# Materials/Hair.
//#
NODISCARD JGC_API Jafg::LPbrMaterialParameters MakeHairParameters(Jafg::LPbrMaterialParameters Template, LHumanoidAppearance const& Appearance) noexcept;
//# A hair (@see #LHumanoidAppearance::Hair) as people read it: "Bald" if empty, words for the words of its name (e.g., "Curtain fringe" for "Hair_CurtainFringe").
NODISCARD JGC_API LString GetHumanoidHairDisplayName(LStringView Hair);

//# The color of a hue, a saturation and a brightness (@see #LHumanoidEye) in sRGB (each channel in [0,1]), e.g., to show it.
NODISCARD JGC_API LVec3F GetHumanoidDisplayColor(f32 Hue, f32 Saturation, f32 Brightness) noexcept;
//#
//# The parameters of a material for an eye (Materials/Eye, @see Content/Shaders/src/Eye.slang): The color of its iris
//# (the base color, linear) and its glow (the emission). Everything else is kept from #Template. The default eye is
//# Materials/Eye.
//#
NODISCARD JGC_API Jafg::LPbrMaterialParameters MakeEyeParameters(Jafg::LPbrMaterialParameters Template, LHumanoidEye const& Eye) noexcept;

//#
//# The skin, the hair and the eyes of a humanoid character (@see #EquipHumanoidBody). The skin is the material of the
//# body, the hair a skeletal mesh below the body that follows its pose, made of cards (#HairFile, @see
//# #BuildHumanoidHair), and each eye a primitive of the body with a material of its own (@see #Jafg::ASkeletalMeshComponent::SetPrimitivePbrMaterialInstance).
//# Changed at once.
//#
//# Characters share the materials as long as they look as authored. A character gets its own skin, hair or eye
//# material only once it differs.
//#
//# Like the shape, the appearance is not saved. It lives as long as the actor.
//#
DECLARE_JAFG_CLASS()
class JGC_API AHumanoidAppearanceComponent : public Jafg::AActorComponent
{
    GENERATED_CLASS_BODY()

protected:

    DEFAULT_WORLD_CONSTRUCTORS(AHumanoidAppearanceComponent)

public:

    virtual void OnAttach(Jafg::AActor& InOwner) override;
    virtual void OnGarbage(Jafg::EJxxRecordTearDownReason Reason) override;

    NODISCARD FORCEINLINE constexpr LHumanoidAppearance const& GetAppearance() const noexcept { return this->Appearance; }
    //# Changes the look at once. Values are clamped (@see #ClampHumanoidAppearance).
    void SetAppearance(LHumanoidAppearance const& NewAppearance);

    //# The first skeletal mesh below the root. Null if the character has no body.
    NODISCARD Jafg::ASkeletalMeshComponent* GetBody() const noexcept;
    //# The hair below the body. Null while bald or without a body.
    NODISCARD FORCEINLINE Jafg::ASkeletalMeshComponent* GetHair() const noexcept { return this->Hair; }
    //# The hairs to choose from (#HairFile, loaded on the first call). Null if it cannot be loaded (logged).
    NODISCARD LHumanoidHairsRef GetHairs() const;

    //# The pbr materials of the skin, the hair and the eyes, relative to the content dir of Jgc.
    LString SkinMaterial{ "Materials/HumanSkin" };
    LString HairMaterial{ "Materials/Hair" };
    LString EyeMaterial{ "Materials/Eye" };
    //# The primitives of the eyes of the body (@see #Jafg::LSkeletalMesh::FindPrimitive), per #EHumanoidEye.
    std::array<LString, HumanoidEyes.size()> EyePrimitives{ "MaleLowEyesL", "MaleLowEyesR" };
    //#
    //# The file with every hair (@see #LHumanoidHairs), relative to the content dir of Jgc. Each of its nodes with a
    //# mesh is a hair (@see #LHumanoidAppearance::Hair).
    //#
    LString HairFile{ "Rigged/Human/HairCards.glb" };

private:

    void ApplySkin();
    void ApplyHairLook();
    void ApplyHair();
    void ApplyEye(EHumanoidEye Eye);

    LHumanoidAppearance Appearance;

    //# The own instances, once they differ from the shared ones.
    Jafg::LPbrMaterialInstanceRef SkinInstance;
    Jafg::LPbrMaterialInstanceRef HairInstance;
    std::array<Jafg::LPbrMaterialInstanceRef, HumanoidEyes.size()> EyeInstances;
    Jafg::ASkeletalMeshComponent* Hair{};
    //# Keeps what #GetHairs loaded.
    mutable LHumanoidHairsRef Hairs;
};

} /* ~Namespace Jgc */
