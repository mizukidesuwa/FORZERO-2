#version 450
#ifdef EXTRA_LIGHTING
#extension GL_GOOGLE_include_directive : require
#include "../src/render/cloud_deck.h"
#endif

layout(location = 0) in vec2 vRay;
layout(location = 0) out vec4 outColor;

layout(set = 2, binding = 0) uniform sampler2D uCloudDensity;

layout(set = 3, binding = 0) uniform SkyUBO {
    vec4 uForward;     // xyz = camera forward, w = mirror (1 or 0)
    vec4 uRight;       // xyz = camera right
    vec4 uUp;          // xyz = camera up
    vec4 uSun;         // xyz = sun dir
    vec4 uSkyLow;      // rgb = horizon sky
    vec4 uSkyHigh;     // rgb = zenith sky
    vec4 uCloudColor;  // rgb = cloud deck / overcast color
    vec4 uSunGlow;     // rgb = solar aura
    vec4 uParams;      // x = tanHalfFovX, y = tanHalfFovY, z = storm, w = timeSec
    vec4 uParams2;     // x = cloudAlpha, y = noon, z = daylight, w = lamp level
    vec4 uCloudDomain; // xy = min, zw = span
#ifdef EXTRA_LIGHTING
    vec4 uDeck;
    vec4 uObserver;
#endif
};

// Directional coordinates keep the star positions fixed as the camera
// moves. The footprint limits the intensity of subpixel points.
vec3 starlight(vec3 ray, float altitude) {
    vec2 p = ray.xz * (88.0 / (1.0 + altitude));
    vec2 cell = floor(p);
    vec3 h = fract(cell.xyx * vec3(0.1031,0.11369,0.13787));
    h += dot(h, h.yzx + 19.19);
    h = fract((h.xxy+h.yzz)*h.zyx);
    vec2 q = fract(p)-0.2-0.6*h.xy;
    float radius = max(0.072, length(fwidth(p)) * 0.42);
    float light = exp2(-2.0*dot(q,q)/(radius*radius)) * (0.006/(radius*radius));
    return mix(vec3(0.62,0.81,1.0),vec3(1.0,0.85,0.62),h.x) *
        (light * smoothstep(0.917,1.0,h.z) * smoothstep(0.03,0.22,altitude));
}

void main() {
    vec3 ray = normalize(uForward.xyz + uRight.xyz * vRay.x * uParams.x + uUp.xyz * vRay.y * uParams.y);
    if (uForward.w > 0.5) ray.y = -ray.y;
    float above = max(ray.y, 0.0);
    vec3 sunDir = normalize(uSun.xyz);
    float sun = clamp(dot(ray, sunDir), 0.0, 1.0);
    float storm = uParams.z;
    float time = uParams.w;
    float noon = uParams2.y;
    float night = smoothstep(0.63,1.0,uParams2.w) * (1.0-storm);
    float edge = 1.0-sun;
    float broad = exp2(-edge*10.1);
    float crown = exp2(-edge*81.0);
    vec3 sky = mix(uSkyLow.rgb,uSkyHigh.rgb,
        mix(pow(above,0.385),1.0-exp2(-above*12.4),noon));
    // Low-altitude forward scattering and a compact overexposed core.
    vec3 aura = uSunGlow.rgb * (mix(0.91,0.48,noon)*broad + mix(0.69,1.18,noon)*crown);
    float core = 1.0-smoothstep(0.00019,0.00031,edge);
    sky += aura + uSunGlow.rgb*(2.2*exp2(-edge*610.0)+core*8.0);
    if (night>0.001) {
        sky += night * (starlight(ray,above) + vec3(0.87,0.94,1.0)*core*1.5);
    }

    // Sample the single cached density field at deck height, one step toward
    // the light and on a higher, thinner layer. No marching or temporal buffer.
    vec2 p = ray.xz / (above+0.115);
    vec2 drift = vec2(0.83*sin(time*0.014),0.68*sin(time*0.009));
    vec2 uv = (p * vec2(1.61,2.24) + vec2(8.9,3.1) + drift - uCloudDomain.xy)/uCloudDomain.zw;
#ifdef EXTRA_LIGHTING
    if (uDeck.x>0.) uv=cloudDeckUv(uObserver.xyz,ray,uDeck);
#endif
    float d = textureLod(uCloudDensity, uv, 0.0).r;
    float toward = textureLod(uCloudDensity, uv + sunDir.xz * (0.16 / uCloudDomain.zw), 0.0).r;
    vec2 highUv = vec2(.51,.47) + mat2(.042,.018,-.023,.043)*p + .037*drift.yx;
    float high = textureLod(uCloudDensity, highUv, 0.0).r;
    float deckDensity=d;
    d += (high-.5)*.12;
    float height = smoothstep(.018,.13,above);
    float threshold = .533+.031*noon-.235*storm;
#ifdef EXTRA_LIGHTING
    if (uDeck.x>0.) threshold=uObserver.w;
    // High wisps colour the sky but do not move the rim of the main deck
    // away from the shadow projected onto hills and water.
    float mask = cloudDeckMask(uDeck.x>0. ? deckDensity : d,threshold) * height;
#else
    float mask = smoothstep(threshold,threshold+.127,d) * height;
#endif
    float silver = clamp(.44 + 5.6*(d-toward),0.0,1.0);
    float wisp = smoothstep(.54,.8,high)*.24*height;
    float lit = smoothstep(.08,.92,silver);
    float shadeBand = mask * (1.0 - lit);
    vec3 top = uCloudColor.rgb * mix(0.95, 1.18, lit);
    vec3 coolShadow = mix(uSkyLow.rgb * .56, uSkyHigh.rgb * .62, .35 * (1.0 - storm));
    vec3 under = mix(coolShadow, uCloudColor.rgb * .52, .22 + .52 * storm);
    float topMix = clamp(.28 + .78 * lit - .24 * shadeBand + .08 * (high - .5), 0.0, 1.0);
    vec3 cloud = mix(under, top, topMix);
    cloud += uSunGlow.rgb * (broad * (.14 + .62 * lit * lit) + crown * (1.0 - mask) * 1.5);
#ifdef EXTRA_LIGHTING
    if (uDeck.x>0.) {
        float lowSun=(1.-smoothstep(.35,.78,sunDir.y))*(1.-night)*(1.-storm);
        float rim=4.*mask*(1.-mask);
        vec3 shade=mix(uSkyHigh.rgb,uCloudColor.rgb,.31);
        cloud=mix(cloud,shade,.24*lowSun*(1.-lit));
        cloud+=uSunGlow.rgb*(.36*lowSun*rim*(.23+broad));
        // Retain a cooler band above the near-horizon sunlight.
        sky=mix(sky,uSkyHigh.rgb,.16*lowSun*smoothstep(.07,.56,above)*(1.-broad));
    }
#endif
    float opacity = uParams2.x * mix(.91,.56,noon);
    sky = mix(sky,cloud,clamp((mask+wisp)*opacity,0.0,1.0));

    if (storm>0.001) {
        float deck = above + .014*sin(time*.033) + .053*ray.x-.031*ray.z;
        vec3 horizon = mix(uSkyLow.rgb,uCloudColor.rgb,smoothstep(0.0,.112,above));
        vec3 ceiling = mix(uCloudColor.rgb*.71,uSkyHigh.rgb,smoothstep(.045,.46,above));
        vec3 overcast = mix(horizon,ceiling,smoothstep(.035,.162,deck));
        overcast *= 1.0 + (.56-d)*.52*height;
        overcast += uSunGlow.rgb * (.35*broad+.12*exp2(-abs(deck-.06)*25.0));
        sky = mix(sky,overcast,storm);
    }
    outColor = vec4(sky,1.0);
}
