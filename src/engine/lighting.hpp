#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace forzero::lighting {

// Linear-light response factors, independent of any palette, clock or renderer.
inline constexpr std::uint32_t version=1;
enum class Status { Missing, Unsupported, Invalid, Ready };
struct Sky {
    std::uint32_t format=version;
    float sun_height=1; // normalised vertical direction
    float daylight=1, cloud=0, precipitation=0;
    float visibility_m=3000;
    double seconds=0;
};
struct Atmosphere {
    Status status=Status::Missing;
    float direct=1, diffuse=1, extinction=0, horizon=0;
    // Density texture projection at cloud height. XY maps world metres to
    // normalised texture coordinates, ZW translates the same deck for both passes.
    std::array<float,4> projection{};
    float threshold=0, shadow=0;
};

inline Atmosphere evaluate(const Sky* s) {
    if (!s) return {};
    if (s->format!=version) return {Status::Unsupported};
    auto unit=[](float x){return x>=0 && x<=1;};
    if (!unit(s->daylight) || !unit(s->cloud) || !unit(s->precipitation) ||
        !unit(std::abs(s->sun_height)) || !(s->visibility_m>=1) ||
        !std::isfinite(s->visibility_m) || !std::isfinite(s->seconds)) return {Status::Invalid};
    const float haze=std::clamp(800.f/s->visibility_m,0.f,1.f);
    const float grazing=1-std::max(0.f,s->sun_height);
    const float cover=s->cloud;
    Atmosphere a{Status::Ready};
    a.direct=1-s->daylight*(.11f*cover+.15f*haze*grazing+.09f*s->precipitation);
    a.diffuse=1+s->daylight*(.13f*cover-.05f*haze);
    a.extinction=3.912f/s->visibility_m;
    a.horizon=.10f+.24f*haze+.16f*cover+.12f*grazing*s->daylight;
    // Mirrored repeat has period 2. Wrap in double precision for long sessions.
    a.projection={1.61f/(26.f*200.f),2.24f/(35.f*200.f),
                  float(.5+std::fmod(s->seconds*.00082,2.)),
                  float(.49+std::fmod(s->seconds*.00035,2.))};
    a.threshold=.565f-.201f*cover;
    a.shadow=s->daylight*(.15f+.35f*cover)*(1-.7f*cover*cover)*(1-.7f*s->precipitation);
    return a;
}

enum class Material { None, Road, Masonry, Foliage, Vehicle, Water };
struct Surface {
    float roughness=0, reflectance=0, diffuse=1, coat=0;
};
static_assert(sizeof(Surface)==4*sizeof(float));
inline Surface response(Material kind,float wetness) {
    if (!std::isfinite(wetness)) return {};
    const float wet=std::clamp(wetness,0.f,1.f);
    auto surface=[&](float dry,float damp,float reflectance,float darken,float coat) {
        return Surface{std::lerp(dry,damp,wet),reflectance,1-wet*darken,coat};
    };
    switch(kind) {
    case Material::Road: return surface(.76f,.29f,.035f,.07f,.34f);
    case Material::Masonry: return surface(.71f,.49f,.043f,.08f,.18f);
    case Material::Foliage: return surface(.69f,.42f,.027f,.03f,.22f);
    case Material::Vehicle: return surface(.37f,.24f,.056f,.025f,.53f);
    case Material::Water: return surface(.12f,.24f,.020f,.02f,.62f);
    default: return {};
    }
}

inline float wheel_shadow(bool supported, double lift, double gap) {
    if (!supported || !std::isfinite(lift) || !std::isfinite(gap)) return 0;
    return float(std::clamp(1.-std::max(lift,gap)/.12,0.,1.));
}

} // namespace forzero::lighting
