// Copyright mzoesch. All rights reserved.

#include "Jgc/Framework/HumanoidAppearanceComponent.h"
#include "Framework/Actor.h"
#include "Framework/Frontend.h"
#include "Framework/MaterialSubsystem.h"
#include "Framework/MeshSubsystem.h"
#include "Engine/Engine.h"
#include "Framework/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Jgc/Framework/HumanoidHair.h"

namespace
{

//# The years of the youngest and the oldest age.
constexpr f32 YoungestAge{ 18.0f };
constexpr f32 OldestAge{ 90.0f };

constexpr Jgc::LHumanoidAppearanceParameter Parameters[]{
    {.Group = "Skin", .DisplayName = "Tone",      .Value = &Jgc::LHumanoidAppearance::SkinTone,      .Min = 0.0f, .Max = 1.0f},
    {.Group = "Skin", .DisplayName = "Undertone", .Value = &Jgc::LHumanoidAppearance::SkinUndertone, .Min = 0.0f, .Max = 1.0f},
    {.Group = "Skin", .DisplayName = "Flush",     .Value = &Jgc::LHumanoidAppearance::SkinFlush,     .Min = 0.0f, .Max = 1.0f},
    {.Group = "Skin", .DisplayName = "Shine",     .Value = &Jgc::LHumanoidAppearance::SkinShine,     .Min = 0.0f, .Max = 1.0f},
    {.Group = "Complexion", .DisplayName = "Age",        .Value = &Jgc::LHumanoidAppearance::Age,            .Min = 0.0f, .Max = 1.0f, .DisplayMin = YoungestAge, .DisplayMax = OldestAge},
    {.Group = "Complexion", .DisplayName = "Unevenness", .Value = &Jgc::LHumanoidAppearance::SkinUnevenness, .Min = 0.0f, .Max = 1.0f},
    {.Group = "Complexion", .DisplayName = "Veins",      .Value = &Jgc::LHumanoidAppearance::Veins,          .Min = 0.0f, .Max = 1.0f},
    {.Group = "Marks", .DisplayName = "Freckles",  .Value = &Jgc::LHumanoidAppearance::Freckles,    .Min = 0.0f, .Max = 1.0f},
    {.Group = "Marks", .DisplayName = "Moles",     .Value = &Jgc::LHumanoidAppearance::Moles,       .Min = 0.0f, .Max = 1.0f},
    {.Group = "Marks", .DisplayName = "Age spots", .Value = &Jgc::LHumanoidAppearance::AgeSpots,    .Min = 0.0f, .Max = 1.0f},
    {.Group = "Marks", .DisplayName = "Blemishes", .Value = &Jgc::LHumanoidAppearance::Blemishes,   .Min = 0.0f, .Max = 1.0f},
    {.Group = "Marks", .DisplayName = "Pattern",   .Value = &Jgc::LHumanoidAppearance::SkinPattern, .Min = 0.0f, .Max = 1.0f},
    {.Group = "Random", .DisplayName = "Factor", .Value = &Jgc::LHumanoidAppearance::HairRandomness, .Min = 0.0f, .Max = 1.0f},
};

//#
//# The albedo (linear) of skin from very fair to very deep, at even steps of the tone. Measured skin reflects about
//# twice as much red as blue; the more melanin, the less of everything and the more of the blue is absorbed.
//#
constexpr std::array<LVec3F, 6> SkinTones{
    LVec3F{0.80f, 0.60f, 0.50f},
    LVec3F{0.72f, 0.50f, 0.40f},
    LVec3F{0.58f, 0.38f, 0.26f},
    LVec3F{0.40f, 0.24f, 0.15f},
    LVec3F{0.20f, 0.11f, 0.07f},
    LVec3F{0.08f, 0.045f, 0.03f},
    };

NODISCARD FORCEINLINE f32 Luminance(LVec3F const& Color) noexcept
{
    return glm::dot(Color, LVec3F{0.2126f, 0.7152f, 0.0722f});
}

constexpr Jgc::LHumanoidColorPreset EyeColorPresets[]{
    {.Name = "Dark brown", .Hue = 0.06f, .Saturation = 0.75f, .Brightness = 0.28f},
    {.Name = "Brown",      .Hue = 0.07f, .Saturation = 0.70f, .Brightness = 0.45f},
    {.Name = "Amber",      .Hue = 0.10f, .Saturation = 0.85f, .Brightness = 0.70f},
    {.Name = "Hazel",      .Hue = 0.14f, .Saturation = 0.60f, .Brightness = 0.52f},
    {.Name = "Green",      .Hue = 0.25f, .Saturation = 0.55f, .Brightness = 0.55f},
    {.Name = "Gray",       .Hue = 0.56f, .Saturation = 0.12f, .Brightness = 0.62f},
    {.Name = "Blue",       .Hue = 0.58f, .Saturation = 0.55f, .Brightness = 0.72f},
    {.Name = "Ice",        .Hue = 0.54f, .Saturation = 0.22f, .Brightness = 0.92f},
    {.Name = "Violet",     .Hue = 0.77f, .Saturation = 0.55f, .Brightness = 0.62f},
    {.Name = "Red",        .Hue = 0.99f, .Saturation = 0.90f, .Brightness = 0.62f},
    {.Name = "Gold",       .Hue = 0.13f, .Saturation = 0.90f, .Brightness = 0.95f},
    {.Name = "White",      .Hue = 0.00f, .Saturation = 0.00f, .Brightness = 1.00f},
};

constexpr Jgc::LHumanoidColorPreset HairColorPresets[]{
    {.Name = "Black",       .Hue = 0.07f, .Saturation = 0.30f, .Brightness = 0.07f},
    {.Name = "Dark brown",  .Hue = 0.07f, .Saturation = 0.60f, .Brightness = 0.22f},
    {.Name = "Brown",       .Hue = 0.08f, .Saturation = 0.55f, .Brightness = 0.42f},
    {.Name = "Auburn",      .Hue = 0.04f, .Saturation = 0.72f, .Brightness = 0.42f},
    {.Name = "Ginger",      .Hue = 0.06f, .Saturation = 0.75f, .Brightness = 0.72f},
    {.Name = "Dark blond",  .Hue = 0.10f, .Saturation = 0.50f, .Brightness = 0.62f},
    {.Name = "Blond",       .Hue = 0.11f, .Saturation = 0.42f, .Brightness = 0.86f},
    {.Name = "Gray",        .Hue = 0.10f, .Saturation = 0.05f, .Brightness = 0.58f},
    {.Name = "White",       .Hue = 0.10f, .Saturation = 0.05f, .Brightness = 0.95f},
    {.Name = "Red",         .Hue = 0.99f, .Saturation = 0.88f, .Brightness = 0.75f},
    {.Name = "Pink",        .Hue = 0.92f, .Saturation = 0.55f, .Brightness = 0.95f},
    {.Name = "Violet",      .Hue = 0.77f, .Saturation = 0.65f, .Brightness = 0.70f},
    {.Name = "Blue",        .Hue = 0.60f, .Saturation = 0.80f, .Brightness = 0.85f},
    {.Name = "Teal",        .Hue = 0.49f, .Saturation = 0.75f, .Brightness = 0.75f},
    {.Name = "Green",       .Hue = 0.36f, .Saturation = 0.70f, .Brightness = 0.65f},
};

//# The color of a hue, a saturation and a value in [0,1] (HSV).
NODISCARD LVec3F HsvToRgb(f32 const Hue, f32 const Saturation, f32 const Value) noexcept
{
    LVec3F const Pure{glm::clamp(glm::abs(glm::mod(LVec3F{Hue * 6.0f} + LVec3F{0.0f, 4.0f, 2.0f}, 6.0f) - 3.0f) - 1.0f, 0.0f, 1.0f)};
    return Value * glm::mix(LVec3F{1.0f}, Pure, Saturation);
}

NODISCARD LVec3F SrgbToLinear(LVec3F const& Color) noexcept
{
    LVec3F Result;
    for (auto Idx{0}; Idx < 3; ++Idx)
    {
        f32 const C{maths::clamp(Color[Idx], 0.0f, 1.0f)};
        Result[Idx] = C <= 0.04045f ? C / 12.92f : std::pow((C + 0.055f) / 1.055f, 2.4f);
    }
    return Result;
}

NODISCARD Jgc::LHumanoidEye ClampEye(Jgc::LHumanoidEye Eye) noexcept
{
    Eye.Hue = maths::clamp(Eye.Hue, 0.0f, 1.0f);
    Eye.Saturation = maths::clamp(Eye.Saturation, 0.0f, 1.0f);
    Eye.Brightness = maths::clamp(Eye.Brightness, 0.0f, 1.0f);
    Eye.Glow = maths::clamp(Eye.Glow, 0.0f, 1.0f);
    return Eye;
}

NODISCARD LVec3F LinearToSrgb(LVec3F const& Color) noexcept
{
    LVec3F Result;
    for (auto Idx{0}; Idx < 3; ++Idx)
    {
        f32 const C{maths::clamp(Color[Idx], 0.0f, 1.0f)};
        Result[Idx] = C <= 0.0031308f ? C * 12.92f : 1.055f * std::pow(C, 1.0f / 2.4f) - 0.055f;
    }
    return Result;
}

NODISCARD Jgc::LHumanoidHairColor ClampHairColor(Jgc::LHumanoidHairColor Color)
{
    typedef Jgc::LHumanoidHairColor LHairColor;
    Color.Ramp.resize(std::clamp(Color.Ramp.size(), LHairColor::MinStops, LHairColor::MaxStops));
    for (Jgc::LHumanoidHairStop& Stop: Color.Ramp)
    {
        for (f32* const Value: {&Stop.Hue, &Stop.Saturation, &Stop.Brightness, &Stop.Position})
        {
            *Value = maths::clamp(*Value, 0.0f, 1.0f);
        }
    }
    for (f32* const Value: {&Color.Metalness, &Color.Roughness, &Color.Glow})
    {
        *Value = maths::clamp(*Value, 0.0f, 1.0f);
    }
    return Color;
}

//#
//# The stops of a ramp for the shader (@see Content/Shaders/src/Hair.slang): Their linear colors and positions, ordered
//# by position. Ramps with fewer stops repeat the last one.
//#
NODISCARD std::array<LVec4F, Jgc::LHumanoidHairColor::MaxStops> MakeShaderRamp(std::span<Jgc::LHumanoidHairStop const> const Ramp) noexcept
{
    check(!Ramp.empty() && Ramp.size() <= Jgc::LHumanoidHairColor::MaxStops)
    std::array<LVec4F, Jgc::LHumanoidHairColor::MaxStops> Result;
    for (auto Idx{0uz}; Idx < Result.size(); ++Idx)
    {
        Jgc::LHumanoidHairStop const& Stop{Ramp[std::min(Idx, Ramp.size() - 1)]};
        Result[Idx] = LVec4F{::SrgbToLinear(::HsvToRgb(Stop.Hue, Stop.Saturation, Stop.Brightness)), Stop.Position};
    }
    /* As Blender, stops that were moved past each other change their order. */
    auto const Last{Result.begin() + static_cast<std::ptrdiff_t>(Ramp.size())};
    std::stable_sort(Result.begin(), Last, [](LVec4F const& A, LVec4F const& B) { return A.w < B.w; });
    std::fill(Last, Result.end(), Result[Ramp.size() - 1]);
    return Result;
}

//# The luminance (nits) of a glow in [0,1], from faint to well above the white of the display (one nit at the default exposure).
NODISCARD FORCEINLINE f32 ToGlowLuminance(f32 const Glow) noexcept
{
    return 2.5f * Glow * Glow;
}

//# The first skeletal mesh in the hierarchy below #Comp. Depth-first, so the body comes before its hair.
NODISCARD Jafg::ASkeletalMeshComponent* FindBody(Jafg::ASceneComponent& Comp) noexcept
{
    if (auto* Body{Comp.As<Jafg::ASkeletalMeshComponent>()})
    {
        return Body;
    }
    for (auto const& Child: Comp.GetChildren())
    {
        if (auto* Body{::FindBody(*Child)})
        {
            return Body;
        }
    }
    return nullptr;
}

} /* ~Namespace <Anonymous> */

LString Jgc::GetHumanoidHairDisplayName(LStringView const Hair)
{
    if (Hair.empty())
    {
        return "Bald";
    }
    /* What every hair starts with (the collections that are exported, see ExportHair.py). */
    constexpr LStringView Prefix{"Hair_"};
    if (Hair.size() > Prefix.size() && Hair.starts_with(Prefix))
    {
        return GetHumanoidHairDisplayName(Hair.substr(Prefix.size()));
    }
    /*
     * A word starts at every capital that follows a lower case letter, and at every number. Words after the first are
     * lower case.
     */
    LString Result;
    for (auto Idx{0uz}; Idx < Hair.size(); ++Idx)
    {
        char const C{Hair[Idx]};
        bool const bWord{Idx > 0
            && (   (std::isupper(static_cast<unsigned char>(C)) && std::islower(static_cast<unsigned char>(Hair[Idx - 1])))
                || (std::isdigit(static_cast<unsigned char>(C)) && std::isalpha(static_cast<unsigned char>(Hair[Idx - 1]))))};
        if (C == '_' || C == '-')
        {
            Result.push_back(' ');
            continue;
        }
        if (bWord)
        {
            Result.push_back(' ');
            Result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(C))));
            continue;
        }
        Result.push_back(C);
    }
    return Result;
}

LStringView Jgc::GetHumanoidEyeName(EHumanoidEye Eye) noexcept
{
    switch (Eye)
    {
    case EHumanoidEye::Left:  return "Left eye";
    case EHumanoidEye::Right: return "Right eye";
    }
    return "Unknown eye";
}

std::span<Jgc::LHumanoidColorPreset const> Jgc::GetHumanoidEyeColorPresets() noexcept
{
    return ::EyeColorPresets;
}

std::span<Jgc::LHumanoidColorPreset const> Jgc::GetHumanoidHairColorPresets() noexcept
{
    return ::HairColorPresets;
}

std::span<Jgc::LHumanoidAppearanceParameter const> Jgc::GetHumanoidAppearanceParameters() noexcept
{
    return ::Parameters;
}

f32 Jgc::GetHumanoidAgeInYears(f32 const Age) noexcept
{
    return glm::mix(::YoungestAge, ::OldestAge, maths::clamp(Age, 0.0f, 1.0f));
}

bool Jgc::IsHumanoidSkinGroup(LStringView const Group) noexcept
{
    return Group != "Random";
}

bool Jgc::HasSameHumanoidSkin(LHumanoidAppearance const& A, LHumanoidAppearance const& B) noexcept
{
    return algo::all_of(::Parameters, [&A, &B](LHumanoidAppearanceParameter const& Parameter)
    {
        return !IsHumanoidSkinGroup(Parameter.Group) || A.*Parameter.Value == B.*Parameter.Value;
    });
}

bool Jgc::HasSameHumanoidHairLook(LHumanoidAppearance const& A, LHumanoidAppearance const& B) noexcept
{
    return A.HairColors == B.HairColors
        && algo::all_of(::Parameters, [&A, &B](LHumanoidAppearanceParameter const& Parameter)
    {
        return IsHumanoidSkinGroup(Parameter.Group) || A.*Parameter.Value == B.*Parameter.Value;
    });
}

Jgc::LHumanoidAppearance Jgc::ClampHumanoidAppearance(LHumanoidAppearance Appearance) noexcept
{
    for (LHumanoidAppearanceParameter const& Parameter: ::Parameters)
    {
        Appearance.*Parameter.Value = maths::clamp(Appearance.*Parameter.Value, Parameter.Min, Parameter.Max);
    }
    for (LHumanoidHairColor& Color: Appearance.HairColors)
    {
        Color = ::ClampHairColor(std::move(Color));
    }
    for (LHumanoidEye& Eye: Appearance.Eyes)
    {
        Eye = ::ClampEye(Eye);
    }
    return Appearance;
}

Jafg::LPbrMaterialParameters Jgc::MakeSkinParameters(Jafg::LPbrMaterialParameters Template, LHumanoidAppearance const& Appearance) noexcept
{
    LHumanoidAppearance const A{ClampHumanoidAppearance(Appearance)};

    /* The tone between its neighbors. */
    f32 const Scaled{A.SkinTone * static_cast<f32>(SkinTones.size() - 1)};
    std::size_t const Low{std::min(static_cast<std::size_t>(Scaled), SkinTones.size() - 2)};
    LVec3F Base{glm::mix(SkinTones[Low], SkinTones[Low + 1], Scaled - static_cast<f32>(Low))};

    /* Warm shifts from blue to green (golden, olive), cool the other way (pink). The brightness stays. */
    f32 const Warm{A.SkinUndertone - 0.5f};
    f32 const Brightness{::Luminance(Base)};
    Base *= LVec3F{1.0f - 0.05f * Warm, 1.0f + 0.12f * Warm, 1.0f - 0.45f * Warm};
    Base *= Brightness / maths::max(::Luminance(Base), 1.0e-6f);

    /*
     * The blood below the surface reddens the scattered light. Dark skin hides more of it: Its melanin absorbs what
     * comes back up. A flush also shows on the surface a little.
     */
    f32 const Blood{A.SkinFlush * (1.0f - 0.6f * A.SkinTone)};
    Base *= LVec3F{1.0f + 0.12f * (Blood - 0.4f), 1.0f - 0.06f * (Blood - 0.4f), 1.0f - 0.06f * (Blood - 0.4f)};
    LVec3F const Subsurface{glm::clamp(Base * LVec3F{1.0f + 0.5f * Blood, 1.0f + 0.25f * Blood, 1.0f + 0.12f * Blood}, 0.0f, 1.0f)};

    Template.BaseColor = glm::clamp(Base, 0.0f, 1.0f);
    Template.SubsurfaceColor = Subsurface;

    /* Oilier skin has a stronger and sharper sheen on top, and its own surface is a little smoother. */
    Template.CoatWeight = glm::mix(0.0f, 0.45f, A.SkinShine);
    Template.CoatRoughness = glm::mix(0.4f, 0.1f, A.SkinShine);
    Template.SpecularRoughness = glm::mix(0.55f, 0.25f, A.SkinShine);

    /* Everything that changes from place to place on the body is up to the shader (see Content/Shaders/src/Skin.slang). */
    Template.ShaderParameters = {
        A.Age, A.Freckles, A.Moles, A.AgeSpots,
        A.Blemishes, A.Veins, A.SkinUnevenness, A.SkinPattern,
        A.SkinFlush, 0.0f, 0.0f, 0.0f,
        };
    return Template;
}

Jafg::LPbrMaterialParameters Jgc::MakeHairParameters(Jafg::LPbrMaterialParameters Template, LHumanoidAppearance const& Appearance) noexcept
{
    LHumanoidAppearance const A{ClampHumanoidAppearance(Appearance)};

    LHumanoidHairColor const& Main{A.GetHairColor(EHumanoidHairColor::Main)};
    LHumanoidHairColor const& Random{A.GetHairColor(EHumanoidHairColor::Random)};
    Template.BaseMetalness = Main.Metalness;
    Template.SpecularRoughness = Main.Roughness;
    /* The shader gives the glow the colors of the hair. */
    Template.EmissionColor = LVec3F{1.0f};
    Template.EmissionLuminance = ::ToGlowLuminance(Main.Glow);

    Template.ShaderParameters = {A.HairRandomness, Random.Metalness, Random.Roughness, ::ToGlowLuminance(Random.Glow)};
    auto Out{Template.ShaderParameters.begin() + 4};
    for (LHumanoidHairColor const* const Color: {&Main, &Random})
    {
        for (LVec4F const& Stop: ::MakeShaderRamp(Color->Ramp))
        {
            Out = std::copy_n(&Stop.x, 4, Out);
        }
    }
    Out = std::copy_n(std::array{
        static_cast<f32>(std::to_underlying(Main.RampMode)), static_cast<f32>(std::to_underlying(Random.RampMode)),
        static_cast<f32>(Main.Ramp.size()), static_cast<f32>(Random.Ramp.size()),
        }.begin(), 4, Out);
    check(Out == Template.ShaderParameters.end())
    return Template;
}

LStringView Jgc::GetHumanoidHairRampModeName(EHumanoidHairRampMode const Mode) noexcept
{
    switch (Mode)
    {
    case EHumanoidHairRampMode::Linear:   return "Linear";
    case EHumanoidHairRampMode::Ease:     return "Ease";
    case EHumanoidHairRampMode::Constant: return "Constant";
    case EHumanoidHairRampMode::Cardinal: return "Cardinal";
    case EHumanoidHairRampMode::BSpline:  return "B-Spline";
    }
    return "Unknown";
}

LVec3F Jgc::GetHumanoidHairRampDisplayColor(LHumanoidHairColor const& Color, f32 const Position) noexcept
{
    /* As _ramp of Content/Shaders/src/Hair.slang. */
    auto const Stops{::MakeShaderRamp(Color.Ramp)};
    std::size_t const Count{Color.Ramp.size()};
    std::size_t const Next{static_cast<std::size_t>(std::count_if(Stops.begin(), Stops.begin() + static_cast<std::ptrdiff_t>(Count)
        , [Position](LVec4F const& Stop) { return Stop.w <= Position; }))};
    LVec4F const& Left{Stops[std::max(Next, 1uz) - 1]};
    LVec4F const& Right{Stops[std::min(Next, Count - 1)]};
    if (Color.RampMode == EHumanoidHairRampMode::Constant)
    {
        return ::LinearToSrgb(LVec3F{Left});
    }

    f32 const LeftPosition{Next == 0 ? 0.0f : Left.w};
    f32 const RightPosition{Next == Count ? 1.0f : Right.w};
    f32 T{Next == Count ? 1.0f : 0.0f};
    if (RightPosition > LeftPosition)
    {
        T = maths::clamp((RightPosition - Position) / (RightPosition - LeftPosition), 0.0f, 1.0f);
    }
    f32 const T2{T * T};
    f32 const T3{T2 * T};
    if (Color.RampMode == EHumanoidHairRampMode::Cardinal || Color.RampMode == EHumanoidHairRampMode::BSpline)
    {
        LVec3F const Before{Stops[std::max(Next, 2uz) - 2]};
        LVec3F const After{Stops[std::min(Next + 1, Count - 1)]};
        constexpr f32 C{0.71f};
        LVec4F const W{Color.RampMode == EHumanoidHairRampMode::Cardinal
            ? LVec4F{-C * T3 + 2.0f * C * T2 - C * T, (2.0f - C) * T3 + (C - 3.0f) * T2 + 1.0f
                , (C - 2.0f) * T3 + (3.0f - 2.0f * C) * T2 + C * T, C * T3 - C * T2}
            : LVec4F{-T3 + 3.0f * T2 - 3.0f * T + 1.0f, 3.0f * T3 - 6.0f * T2 + 4.0f
                , -3.0f * T3 + 3.0f * T2 + 3.0f * T + 1.0f, T3} / 6.0f};
        return ::LinearToSrgb(W.x * After + W.y * LVec3F{Right} + W.z * LVec3F{Left} + W.w * Before);
    }
    if (Color.RampMode == EHumanoidHairRampMode::Ease)
    {
        T = T2 * (3.0f - 2.0f * T);
    }
    return ::LinearToSrgb(glm::mix(LVec3F{Right}, LVec3F{Left}, T));
}

void Jgc::AddHumanoidHairStop(LHumanoidHairColor& Color)
{
    if (Color.Ramp.size() < LHumanoidHairColor::MinStops || Color.Ramp.size() >= LHumanoidHairColor::MaxStops)
    {
        return;
    }
    LHumanoidHairStop Stop{.Position = 0.5f * (Color.Ramp[Color.Ramp.size() - 2].Position + Color.Ramp.back().Position)};
    LVec3F const Rgb{GetHumanoidHairRampDisplayColor(Color, Stop.Position)};
    /* To HSV. */
    f32 const Max{maths::max(Rgb.x, maths::max(Rgb.y, Rgb.z))};
    f32 const Range{Max - maths::min(Rgb.x, maths::min(Rgb.y, Rgb.z))};
    Stop.Brightness = Max;
    Stop.Saturation = Max > 0.0f ? Range / Max : 0.0f;
    if (Range > 1.0e-5f)
    {
        f32 const Sixths{Max == Rgb.x ? (Rgb.y - Rgb.z) / Range : Max == Rgb.y ? 2.0f + (Rgb.z - Rgb.x) / Range : 4.0f + (Rgb.x - Rgb.y) / Range};
        Stop.Hue = glm::fract(Sixths / 6.0f);
    }
    Color.Ramp.insert(Color.Ramp.end() - 1, Stop);
}

LVec3F Jgc::GetHumanoidDisplayColor(f32 const Hue, f32 const Saturation, f32 const Brightness) noexcept
{
    return ::HsvToRgb(maths::clamp(Hue, 0.0f, 1.0f), maths::clamp(Saturation, 0.0f, 1.0f), maths::clamp(Brightness, 0.0f, 1.0f));
}

Jafg::LPbrMaterialParameters Jgc::MakeEyeParameters(Jafg::LPbrMaterialParameters Template, LHumanoidEye const& Eye) noexcept
{
    LHumanoidEye const E{::ClampEye(Eye)};

    /* Irises are dark: Even a pale blue one reflects less than the sclera around it. */
    Template.BaseColor = ::SrgbToLinear(::HsvToRgb(E.Hue, E.Saturation, E.Brightness)) * 0.85f;

    /*
     * It glows in the hue of the iris at full brightness, from faint to well above the white of the display (one
     * nit at the default exposure). Even at its darkest, an iris is visible in its glow.
     */
    Template.EmissionColor = ::SrgbToLinear(::HsvToRgb(E.Hue, E.Saturation, 1.0f));
    Template.EmissionLuminance = 2.5f * E.Glow * E.Glow;
    return Template;
}

void Jgc::AHumanoidAppearanceComponent::OnAttach(Jafg::AActor& InOwner)
{
    Super::OnAttach(InOwner);
    this->ApplySkin();
    this->ApplyHairLook();
    this->ApplyHair();
    for (EHumanoidEye const Eye: HumanoidEyes)
    {
        this->ApplyEye(Eye);
    }
}

void Jgc::AHumanoidAppearanceComponent::OnGarbage(Jafg::EJxxRecordTearDownReason Reason)
{
    /* The hair is a child of the body. It goes with the actor. */
    this->Hair = nullptr;
    this->Hairs.reset();
    this->SkinInstance.reset();
    this->HairInstance.reset();
    for (Jafg::LPbrMaterialInstanceRef& Instance: this->EyeInstances)
    {
        Instance.reset();
    }
    Super::OnGarbage(Reason);
}

void Jgc::AHumanoidAppearanceComponent::SetAppearance(LHumanoidAppearance const& NewAppearance)
{
    LHumanoidAppearance const Clamped{ClampHumanoidAppearance(NewAppearance)};
    LHumanoidAppearance const Old{std::exchange(this->Appearance, Clamped)};

    if (!HasSameHumanoidSkin(Clamped, Old))
    {
        this->ApplySkin();
    }
    if (!HasSameHumanoidHairLook(Clamped, Old))
    {
        this->ApplyHairLook();
    }
    if (Clamped.Hair != Old.Hair)
    {
        this->ApplyHair();
    }
    for (EHumanoidEye const Eye: HumanoidEyes)
    {
        if (Clamped.GetEye(Eye) != Old.GetEye(Eye))
        {
            this->ApplyEye(Eye);
        }
    }
}

Jafg::ASkeletalMeshComponent* Jgc::AHumanoidAppearanceComponent::GetBody() const noexcept
{
    if (!this->IsOwningActorValid() || !this->GetOwningActor().HasRootComponent())
    {
        return nullptr;
    }
    return ::FindBody(const_cast<Jafg::ASceneComponent&>(this->GetOwningActor().GetRootComponent()));
}

void Jgc::AHumanoidAppearanceComponent::ApplySkin()
{
    Jafg::ASkeletalMeshComponent* const Body{this->GetBody()};
    if (!Body)
    {
        return;
    }

    bool const bDefault{HasSameHumanoidSkin(this->Appearance, LHumanoidAppearance{})};
    auto& Materials{*this->GetWorld().GetMutableFrontend().GetSubsystemChecked<Jafg::JMaterialSubsystem>()};

    /* As authored: The shared material, until it was changed once. */
    if (bDefault && !this->SkinInstance)
    {
        return;
    }
    if (!this->SkinInstance)
    {
        this->SkinInstance = Materials.CreateUniquePbrInstance(JgcInfo, this->SkinMaterial);
    }
    ::Jgc::MakeSkinParameters(this->SkinInstance->Template, this->Appearance).ToDevice(this->SkinInstance->MakeDirty());
    Body->SetPbrMaterialInstance(this->SkinInstance);
}

void Jgc::AHumanoidAppearanceComponent::ApplyHairLook()
{
    bool const bDefault{HasSameHumanoidHairLook(this->Appearance, LHumanoidAppearance{})};
    auto& Materials{*this->GetWorld().GetMutableFrontend().GetSubsystemChecked<Jafg::JMaterialSubsystem>()};

    /* As authored: The shared material, until it was changed once. */
    if (bDefault && !this->HairInstance)
    {
        if (this->Hair)
        {
            this->Hair->SetPbrMaterialInstance(Materials.GetPbrInstance(JgcInfo, this->HairMaterial));
        }
        return;
    }
    if (!this->HairInstance)
    {
        this->HairInstance = Materials.CreateUniquePbrInstance(JgcInfo, this->HairMaterial);
    }
    ::Jgc::MakeHairParameters(this->HairInstance->Template, this->Appearance).ToDevice(this->HairInstance->MakeDirty());
    if (this->Hair)
    {
        this->Hair->SetPbrMaterialInstance(this->HairInstance);
    }
}

Jgc::LHumanoidHairsRef Jgc::AHumanoidAppearanceComponent::GetHairs() const
{
    if (!this->Hairs || this->Hairs->Path != this->HairFile)
    {
        this->Hairs = LoadHumanoidHairs(*this->GetEngine().GetSubsystemChecked<Jafg::JMeshSubsystem>(), this->HairFile);
    }
    return this->Hairs;
}

void Jgc::AHumanoidAppearanceComponent::ApplyHair()
{
    Jafg::ASkeletalMeshComponent* const Body{this->GetBody()};
    if (!Body || !Body->GetMesh())
    {
        return;
    }

    Jafg::LSkeletalMeshRef Mesh;
    if (!this->Appearance.Hair.empty())
    {
        if (LHumanoidHairsRef const Loaded{this->GetHairs()})
        {
            Mesh = BuildHumanoidHair(Body->GetMesh(), Loaded, this->Appearance.Hair);
        }
    }
    if (!Mesh)
    {
        if (this->Hair)
        {
            this->Hair->SetMesh(nullptr);
        }
        return;
    }

    if (!this->Hair)
    {
        this->Hair = &this->GetOwningActor().EmplaceSceneComponentTo<Jafg::ASkeletalMeshComponent>(*Body, [](Jafg::ASkeletalMeshComponent& Comp)
        {
            Comp.EditorName = "Hair";
            /* The head of a first-person viewer is inside of it. */
            Comp.FirstPersonBody = Jafg::EFirstPersonBody::Hidden;
        });
        this->Hair->SetFollowParentPose(true);
        this->ApplyHairLook();
    }
    this->Hair->SetMesh(std::move(Mesh));
    /* Its own pose is in the rest pose until the body has one (see #Jafg::ASkeletalMeshComponent::GetPoseLeader). */
    this->Hair->SetFollowParentPose(true);
}

void Jgc::AHumanoidAppearanceComponent::ApplyEye(EHumanoidEye const Eye)
{
    Jafg::ASkeletalMeshComponent* const Body{this->GetBody()};
    if (!Body || !Body->GetMesh())
    {
        return;
    }

    auto const Idx{std::to_underlying(Eye)};
    std::optional<u32> const Primitive{Body->GetMesh()->FindPrimitive(this->EyePrimitives[Idx])};
    if (!Primitive)
    {
        LOG_WARNING(LogJgc, "[{}]: The body [{}] has no primitive [{}] for its [{}]. It looks like the body."
            , this->GetOwningActor().GetNameAsString(), Body->GetMesh()->Path, this->EyePrimitives[Idx], GetHumanoidEyeName(Eye))
        return;
    }

    auto& Materials{*this->GetWorld().GetMutableFrontend().GetSubsystemChecked<Jafg::JMaterialSubsystem>()};
    Jafg::LPbrMaterialInstanceRef& Instance{this->EyeInstances[Idx]};
    /* As authored: The shared material, until it was changed once. */
    if (this->Appearance.GetEye(Eye) == LHumanoidEye{} && !Instance)
    {
        Body->SetPrimitivePbrMaterialInstance(*Primitive, Materials.GetPbrInstance(JgcInfo, this->EyeMaterial));
        return;
    }
    if (!Instance)
    {
        Instance = Materials.CreateUniquePbrInstance(JgcInfo, this->EyeMaterial);
    }
    ::Jgc::MakeEyeParameters(Instance->Template, this->Appearance.GetEye(Eye)).ToDevice(Instance->MakeDirty());
    Body->SetPrimitivePbrMaterialInstance(*Primitive, Instance);
}
