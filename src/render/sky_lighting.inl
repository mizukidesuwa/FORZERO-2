// The deck, its mirror and direct-light occlusion all sample one projection.
// Translate the texture towards the upwind side to move features downwind.
// Keep the existing high-altitude drift on completely still days.
void advect_clouds(lighting::Atmosphere& atmosphere, const SkySample& s, double seconds) {
    auto& p=atmosphere.projection;
    if (s.cloud_wind.x==0. && s.cloud_wind.z==0.) return;
    p[2]=float(.50-std::fmod(seconds*s.cloud_wind.x*p[0],2.));
    p[3]=float(.49-std::fmod(seconds*s.cloud_wind.z*p[1],2.));
}

// Blend in linear light. Keep the direction of a single shadow caster,
// including when the evening sky transitions to moonlight.
WeatherPalette blend_palette(WeatherPalette a, const WeatherPalette& b, float t) {
    auto tint = [t](float (&x)[3], const float (&y)[3]) {
        for (int i=0;i<3;++i) x[i] = std::lerp(x[i], y[i], t);
    };
    tint(a.sun,b.sun);
    tint(a.sun_color,b.sun_color);
    tint(a.fill_low,b.fill_low);
    tint(a.fill_high,b.fill_high);
    tint(a.fog,b.fog);
    tint(a.sun_scatter,b.sun_scatter);
    tint(a.sky_low,b.sky_low);
    tint(a.sky_high,b.sky_high);
    tint(a.cloud_color,b.cloud_color);
    tint(a.sun_glow,b.sun_glow);
    auto fade = [t](float& x,float y) { x=std::lerp(x,y,t); };
    fade(a.fog_density,b.fog_density);
    fade(a.fog_height,b.fog_height);
    fade(a.cloud_alpha,b.cloud_alpha);
    fade(a.cloud_shadow,b.cloud_shadow);
    fade(a.exposure,b.exposure);
    fade(a.ao_strength,b.ao_strength);
    fade(a.headlight,b.headlight);
    fade(a.noon,b.noon);
    fade(a.lamp_level,b.lamp_level);
    fade(a.bloom_strength,b.bloom_strength);
    normalize3(a.sun);
    return a;
}

WeatherPalette ride_palette(const SkySample& s) {
    static const auto night = get_weather_palette(WeatherKind::Night);
    static const auto dusk = get_weather_palette(WeatherKind::Sunset);
    static const auto day = get_weather_palette(WeatherKind::Day);
    static const auto rain = get_weather_palette(WeatherKind::Rain);
    const float hour = float(s.minute / 60.);
    auto smooth = [hour](float start,float end) {
        const float t=std::clamp((hour-start)/(end-start),0.f,1.f);
        return t*t*(3-2*t);
    };
    const float light = smooth(4.5f,6.f) - smooth(18.f,20.f);
    const float noon = smooth(6.f,12.f) - smooth(12.f,18.f);
    auto horizon = dusk;
    if (hour < 12) horizon.sun[0] = -horizon.sun[0];
    auto p = blend_palette(night,blend_palette(horizon,day,noon),light);
    const auto sun = std::to_array(p.sun);
    // Overcast at midnight must not brighten the world to daytime.
    const auto storm = blend_palette(night,rain,light*(.35f+.65f*noon));
    p = blend_palette(p,storm,s.cloud);
    std::copy(sun.begin(),sun.end(),p.sun);
    // A single continuous daylight weight drives air, surface colour, far
    // focus and foliage. Thresholds here used to repaint the map at 09:00.
    const float cover=std::clamp((s.cloud-.23f)/.54f,0.f,1.f);
    p.daylight=noon*(1.f-cover*cover*(3.f-2.f*cover));
    p.wetness = s.wet;
    p.rain = s.wet >= .32f;
    p.storm = s.cloud*s.cloud;
    p.fog_density += .008f*s.mist;
    p.fog_height += .05f*s.mist;
    p.headlight = std::max(p.headlight,.55f*s.mist);
    return p;
}
