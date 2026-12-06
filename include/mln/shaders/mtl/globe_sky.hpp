#pragma once

#include <mln/shaders/globe_sky_ubo.hpp>
#include <mln/shaders/shader_source.hpp>
#include <mln/shaders/mtl/shader_program.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::GlobeSkyShader, gfx::Backend::Type::Metal> {
    static constexpr auto name = "GlobeSkyShader";
    static constexpr auto vertexMainFunction = "vertexMain";
    static constexpr auto fragmentMainFunction = "fragmentMain";

    static const std::array<AttributeInfo, 1> attributes;
    static constexpr std::array<AttributeInfo, 0> instanceAttributes{};
    static const std::array<TextureInfo, 6> textures;

    static constexpr auto prelude = R"(

enum {
    idGlobeSkyDrawableUBO = drawableReservedUBOCount,
    globeSkyUBOCount
};

struct alignas(16) GlobeSkyDrawableUBO {
    /*   0 */ float4x4 inverse;
    /*  64 */ float4x4 galactic;
    /* 128 */ float4 sun;
    /* 144 */ float4 moon;
    /* 160 */ float4 night;
    /* 176 */ float4 blends;
    /* 192 */ float4 params;
    /* 208 */ float4 exposure;
    /* 224 */
};
static_assert(sizeof(GlobeSkyDrawableUBO) == 14 * 16, "wrong size");

)";

    // The web's globe-sky.ts fragment shader with its atmosphere, clouds, ocean and moon chunks, line for line.
    static constexpr auto source = R"(

struct VertexStage {
    short2 pos [[attribute(0)]];
};

struct FragmentStage {
    float4 position [[position, invariant]];
    float3 near_point;
    float3 far_point;
};

FragmentStage vertex vertexMain(thread const VertexStage vertx [[stage_in]],
                                device const GlobeSkyDrawableUBO& sky [[buffer(idGlobeSkyDrawableUBO)]]) {
    const float2 p = float2(vertx.pos);
    const float4 a = sky.inverse * float4(p, -1.0, 1.0);
    const float4 b = sky.inverse * float4(p, 0.0, 1.0);
    return {
        .position = float4(p, 0.0, 1.0),
        .near_point = a.xyz / a.w,
        .far_point = b.xyz / b.w,
    };
}

constant float ATM_TOP = 1.0156961231;
constant float3 ATM_RAYLEIGH = float3(36.9645420000, 86.3780180000, 210.8801000000);
constant float ATM_MIE_SCATTERING = 25.4585160000;
constant float ATM_MIE_EXTINCTION = 28.2872400000;
constant float3 ATM_OZONE = float3(4.1411500000, 11.9838510000, 0.5415350000);
constant float ATM_NODES[8] = {-0.9602898565, -0.7966664774, -0.5255324099, -0.1834346425, 0.1834346425, 0.5255324099, 0.7966664774, 0.9602898565};
constant float ATM_WEIGHTS[8] = {0.1012285363, 0.2223810345, 0.3137066459, 0.3626837834, 0.3626837834, 0.3137066459, 0.2223810345, 0.1012285363};
constant float CLOUD_RADIUS = 1.0011;
constant float MOON_RADIUS = 0.27270444200282534;

struct Atmosphere {
    float3 radiance;
    float3 transmission;
};

float3 atmosphereDensity(float h) {
    return float3(exp(-h / 0.0012556898), exp(-h / 0.0001883535), max(0.0, 1.0 - abs(h - 0.0039240308) / 0.0023544185));
}

float3 sunlightTransmission(float3 point, float3 sun, texture2d<float, access::sample> transmittance, sampler transmittanceSampler) {
    const float radius = length(point);
    const float mu = clamp(dot(point, sun) / radius, -1.0, 1.0);
    float2 uv = float2(0.5 + 0.5 * sign(mu) * sqrt(abs(mu)), sqrt(clamp((radius - 1.0) / (ATM_TOP - 1.0), 0.0, 1.0)));
    uv = (uv * float2(255.0, 63.0) + 0.5) / float2(256.0, 64.0);
    return transmittance.sample(transmittanceSampler, uv).rgb;
}

Atmosphere scatterAtmosphere(float3 origin, float3 ray, float3 sun, float groundDistance,
                             texture2d<float, access::sample> transmittance, sampler transmittanceSampler) {
    Atmosphere result = {float3(0.0), float3(1.0)};
    const float along = dot(origin, ray);
    const float discriminant = along * along - dot(origin, origin) + ATM_TOP * ATM_TOP;
    if (discriminant <= 0.0) return result;
    const float root = sqrt(discriminant);
    const float entry = max(0.0, -along - root);
    const float exit = min(-along + root, groundDistance);
    if (exit <= entry) return result;
    const float halfLength = (exit - entry) * 0.5;
    const float middle = (entry + exit) * 0.5;
    const float mu = clamp(dot(ray, sun), -1.0, 1.0);
    const float rayleighPhase = 3.0 * (1.0 + mu * mu) / (16.0 * 3.14159265359);
    const float miePhase = 0.36 / (4.0 * 3.14159265359 * pow(1.64 - 1.6 * mu, 1.5));
    float3 depth = float3(0.0);
    for (int i = 0; i < 8; i++) {
        const float3 point = origin + ray * (middle + halfLength * ATM_NODES[i]);
        const float3 density = atmosphereDensity(max(0.0, length(point) - 1.0));
        const float3 delta = density * halfLength * ATM_WEIGHTS[i];
        const float3 opticalDepth = ATM_RAYLEIGH * delta.x + ATM_MIE_EXTINCTION * delta.y + ATM_OZONE * delta.z;
        const float3 attenuation = exp(-ATM_RAYLEIGH * depth.x - ATM_MIE_EXTINCTION * depth.y - ATM_OZONE * depth.z);
        const float3 segmentTransmission = (1.0 - exp(-opticalDepth)) / max(opticalDepth, float3(0.000001));
        const float3 source = ATM_RAYLEIGH * delta.x * rayleighPhase + float3(ATM_MIE_SCATTERING * delta.y * miePhase);
        result.radiance += attenuation * sunlightTransmission(point, sun, transmittance, transmittanceSampler) * source * segmentTransmission;
        depth += delta;
    }
    result.transmission = exp(-ATM_RAYLEIGH * depth.x - ATM_MIE_EXTINCTION * depth.y - ATM_OZONE * depth.z);
    result.radiance += (1.0 - result.transmission) * float3(0.002, 0.004, 0.009);
    return result;
}

float2 earthUv(float3 point) {
    return float2(atan2(point.x, point.z) / 6.28318530718 + 0.5, 0.5 - asin(clamp(point.y, -1.0, 1.0)) / 3.14159265359);
}

float cloudDensity(float3 point, texture2d<float, access::sample> clouds, sampler cloudsSampler) {
    return pow(smoothstep(0.08, 0.98, clouds.sample(cloudsSampler, earthUv(point)).r), 1.15);
}

float cloudShadow(float3 surface, float sunHeight, device const GlobeSkyDrawableUBO& sky,
                  texture2d<float, access::sample> clouds, sampler cloudsSampler) {
    const float3 sun = sky.sun.xyz;
    const float lighting = sky.sun.w;
    const float cloudBlend = sky.blends.w;
    if (cloudBlend == 0.0 || lighting == 0.0) return 0.0;
    const float distance = -sunHeight + sqrt(sunHeight * sunHeight + CLOUD_RADIUS * CLOUD_RADIUS - 1.0);
    const float3 point = normalize(surface + sun * distance);
    return cloudDensity(point, clouds, cloudsSampler) * smoothstep(0.0, 0.16, sunHeight) * lighting * cloudBlend * 0.18;
}

float4 cloudLayer(float3 origin, float3 ray, float along, float distanceToCenter, device const GlobeSkyDrawableUBO& sky,
                  texture2d<float, access::sample> clouds, sampler cloudsSampler) {
    const float3 sun = sky.sun.xyz;
    const float lighting = sky.sun.w;
    const float cloudBlend = sky.blends.w;
    if (cloudBlend == 0.0) return float4(0.0);
    const float discriminant = CLOUD_RADIUS * CLOUD_RADIUS - distanceToCenter * distanceToCenter;
    if (discriminant <= 0.0) return float4(0.0);
    const float3 point = normalize(origin + ray * (along - sqrt(discriminant)));
    const float density = cloudDensity(point, clouds, cloudsSampler) * cloudBlend;
    const float sunHeight = dot(point, sun);
    const float daylight = smoothstep(-0.08, 0.14, sunHeight);
    const float brightness = mix(1.0, 0.025 + daylight * (0.50 + 0.475 * pow(max(sunHeight, 0.0), 0.45)), lighting);
    const float twilight = exp(-pow(sunHeight / 0.10, 2.0)) * lighting;
    const float3 tint = mix(float3(0.93, 0.97, 1.0), float3(1.0, 0.63, 0.36), twilight * 0.65);
    const float3 color = tint * min(1.0, brightness * sqrt(sky.exposure.x));
    return float4(color, density * 0.88);
}

float4 oceanSurface(float3 normal, float3 ray, float daylight, device const GlobeSkyDrawableUBO& sky,
                    texture2d<float, access::sample> ocean, sampler oceanSampler) {
    const float3 sun = sky.sun.xyz;
    const float lighting = sky.sun.w;
    const float oceanBlend = sky.params.x;
    if (oceanBlend == 0.0) return float4(0.0);
    const float water = smoothstep(0.75, 0.98, ocean.sample(oceanSampler, earthUv(normal)).r);
    const float ice = 1.0 - smoothstep(0.94, 0.99, abs(normal.y));
    const float strength = water * ice * oceanBlend;
    const float sunHeight = dot(normal, sun);
    const float light = mix(1.0, daylight, lighting);
    const float viewCosine = max(0.0, dot(normal, -ray));
    const float fresnel = 0.02 + 0.98 * pow(1.0 - viewCosine, 5.0);
    const float reflectedSun = max(0.0, dot(reflect(ray, normal), sun));
    const float reflection = (pow(reflectedSun, 28.0) * 0.16 + pow(reflectedSun, 120.0) * 0.28)
        * (0.6 + fresnel * 2.0) * smoothstep(0.0, 0.12, sunHeight) * lighting;
    const float coverage = strength * light * 0.42;
    float3 color = float3(0.065, 0.17, 0.39) * coverage;
    color += float3(1.0, 0.96, 0.84) * reflection * strength;
    return float4(color, coverage);
}

float4 moonSurface(float3 origin, float3 ray, device const GlobeSkyDrawableUBO& sky,
                   texture2d<float, access::sample> moonTexture, sampler moonSampler) {
    const float3 moonCentre = sky.moon.xyz;
    if (sky.moon.w == 0.0) return float4(0.0);
    const float3 relative = origin - moonCentre;
    const float along = -dot(relative, ray);
    const float3 closest = relative + ray * along;
    const float radius = MOON_RADIUS;
    const float distance = length(closest);
    const float pixel = max(fwidth(distance), 0.00001);
    const float coverage = 1.0 - smoothstep(radius - pixel, radius + pixel, distance);
    if (along <= 0.0 || coverage <= 0.0) return float4(0.0);
    const float3 normal = normalize(closest - ray * sqrt(max(0.0, radius * radius - distance * distance)));
    const float3 front = -normalize(moonCentre);
    const float3 east = normalize(cross(float3(0.0, 1.0, 0.0), front));
    const float3 north = cross(front, east);
    const float2 uv = float2(0.5 + atan2(dot(normal, east), dot(normal, front)) / 6.28318530718,
        0.5 - asin(clamp(dot(normal, north), -1.0, 1.0)) / 3.14159265359);
    const float3 albedo = mix(float3(0.65), moonTexture.sample(moonSampler, uv).rgb, sky.params.y);
    const float sunlight = max(dot(normal, sky.sun.xyz), 0.0);
    const float3 color = albedo * (0.004 + 0.996 * pow(sunlight, 0.55));
    return float4(color, coverage);
}

float3 hash(float2 p) {
    float3 q = fract(float3(p.xyx) * float3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yxz + 33.33);
    return fract((q.xxy + q.yzz) * q.zyx);
}

float stars(float3 ray, float pixelRatio) {
    // Cube faces keep the star density even at the celestial poles.
    const float3 a = abs(ray);
    float2 uv;
    float face;
    if (a.x > a.y && a.x > a.z) { uv = ray.yz / a.x; face = sign(ray.x); }
    else if (a.y > a.z) { uv = ray.xz / a.y; face = 3.0 * sign(ray.y); }
    else { uv = ray.xy / a.z; face = 5.0 * sign(ray.z); }
    const float2 grid = (uv + 1.0) * 180.0;
    const float2 cell = floor(grid);
    const float2 dx = dfdx(grid);
    const float2 dy = dfdy(grid);
    const float determinant = dx.x * dy.y - dx.y * dy.x;
    // Zoomed in, neighbouring rays round to the same value; the NaN would survive mix() into the globe.
    if (abs(determinant) < 1e-12) return 0.0;
    float light = 0.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            const float2 neighbor = cell + float2(x, y);
            const float3 seed = hash(neighbor + face * 731.0);
            if (seed.x < 0.986) continue;
            const float2 offset = grid - neighbor - (0.2 + seed.xy * 0.6);
            const float2 delta = float2(dy.y * offset.x - dy.x * offset.y, dx.x * offset.y - dx.y * offset.x)
                / (determinant * pixelRatio);
            const float radius = mix(0.35, 0.9, pow(seed.z, 14.0));
            const float core = exp(-dot(delta, delta) / (radius * radius));
            const float glow = exp(-dot(delta, delta) / 3.0) * 0.07 * pow(seed.z, 12.0);
            light += (core + glow) * (0.2 + 0.65 * pow(seed.z, 5.0));
        }
    }
    return light;
}

float3 sunGlow(float3 ray, float3 sun) {
    const float angle = acos(clamp(dot(ray, sun), -1.0, 1.0));
    const float antialias = max(fwidth(angle), 0.0001);
    const float disc = 1.0 - smoothstep(0.00465 - antialias, 0.00465 + antialias, angle);
    const float corona = exp(-angle / 0.014) * 0.7;
    const float bloom = exp(-pow(angle / 0.065, 1.4)) * 0.16;
    const float haze = exp(-pow(angle / 0.28, 2.0)) * 0.02;
    return float3(1.0, 0.96, 0.82) * disc
        + float3(1.0, 0.76, 0.45) * corona
        + float3(1.0, 0.56, 0.23) * bloom
        + float3(1.0, 0.80, 0.55) * haze;
}

float bell(float x, float width) {
    return exp(-(x / width) * (x / width));
}

half4 fragment fragmentMain(FragmentStage in [[stage_in]],
                            device const GlobeSkyDrawableUBO& sky [[buffer(idGlobeSkyDrawableUBO)]],
                            texture2d<float, access::sample> nightLights [[texture(0)]],
                            texture2d<float, access::sample> milkyWay [[texture(1)]],
                            texture2d<float, access::sample> transmittance [[texture(2)]],
                            texture2d<float, access::sample> clouds [[texture(3)]],
                            texture2d<float, access::sample> ocean [[texture(4)]],
                            texture2d<float, access::sample> moonTexture [[texture(5)]],
                            sampler nightLightsSampler [[sampler(0)]],
                            sampler milkyWaySampler [[sampler(1)]],
                            sampler transmittanceSampler [[sampler(2)]],
                            sampler cloudsSampler [[sampler(3)]],
                            sampler oceanSampler [[sampler(4)]],
                            sampler moonSampler [[sampler(5)]]) {
#if defined(OVERDRAW_INSPECTOR)
    return half4(1.0);
#endif
    const float3 u_sun = sky.sun.xyz;
    const float u_lighting = sky.sun.w;
    const float3 u_night_color = sky.night.xyz;
    const float u_night_brightness = sky.night.w;
    const float u_lights_blend = sky.blends.x;
    const float u_galaxy_blend = sky.blends.y;
    const float u_atmosphere_blend = sky.blends.z;
    const float u_opacity = sky.params.z;
    const float u_pixel_ratio = sky.params.w;
    const float u_exposure = sky.exposure.x;
    const float3x3 u_galactic = float3x3(sky.galactic[0].xyz, sky.galactic[1].xyz, sky.galactic[2].xyz);
    const float3 v_near = in.near_point;
    const float3 v_far = in.far_point;

    const float3 ray = normalize(v_far - v_near);
    const float along = max(0.0, -dot(v_near, ray));
    const float distanceToCenter = length(v_near + ray * along);
    const float edge = distanceToCenter - 1.0;
    const float pixel = max(fwidth(distanceToCenter), 0.00001);
    const float outside = smoothstep(-pixel, pixel, edge);
    const float3 tangent = normalize(v_near + ray * along);
    const float3 surface = normalize(v_near + ray * (along - sqrt(max(0.0, 1.0 - distanceToCenter * distanceToCenter))));
    const float sunHeight = dot(surface, u_sun);
    const float daylight = smoothstep(-0.12, 0.16, sunHeight);
    const float direct = pow(max(sunHeight, 0.0), 0.45);
    const float brightness = u_night_brightness + (1.0 - u_night_brightness) * daylight * (0.42 + 0.58 * direct);
    float shadow = (1.0 - min(1.0, brightness * u_exposure)) * u_lighting;
    shadow += cloudShadow(surface, sunHeight, sky, clouds, cloudsSampler) * (1.0 - shadow);
    const float limbSun = dot(tangent, u_sun);
    const float scatter = mix(1.0, 0.12 + 0.88 * smoothstep(-0.22, 0.25, limbSun), u_lighting);
    const float outerHaze = exp(-max(edge, 0.0) / 0.035) * 0.65;
    const float outerRim = exp(-max(edge, 0.0) / 0.005) * 0.35;
    const float innerHaze = exp(-sqrt(max(0.0, 1.0 - distanceToCenter * distanceToCenter)) * 5.0) * 0.6;
    const float3 blue = float3(0.30, 0.59, 1.0);
    const float3 rim = float3(0.70, 0.85, 1.0);
    const float sunset = exp(-pow(limbSun / 0.13, 2.0)) * u_lighting;
    const float3 atmosphereColor = mix(blue, float3(0.95, 0.40, 0.16), sunset * 0.5);
    const float atmosphereExposure = sqrt(u_exposure);
    const float3 galactic = u_galactic * ray;
    const float2 skyUv = float2(0.5 - atan2(galactic.y, galactic.x) / 6.28318530718, 0.5 - asin(clamp(galactic.z, -1.0, 1.0)) / 3.14159265359);
    const float3 galaxy = pow(max(milkyWay.sample(milkyWaySampler, skyUv).rgb - float3(0.04), float3(0.0)), float3(1.35));
    float3 spaceColor = (atmosphereColor * outerHaze + rim * outerRim) * scatter * atmosphereExposure;
    // Twilight along the limb: gold where the sun has just set, deepening to red further into night.
    const float ember = bell(limbSun + 0.1, 0.17) * u_lighting;
    const float height = max(edge, 0.0);
    const float3 emberColor = mix(float3(1.0, 0.66, 0.30), float3(0.85, 0.22, 0.10), smoothstep(-0.02, -0.25, limbSun));
    spaceColor += emberColor * ember * (exp(-height / 0.02) * 0.33 + exp(-height / 0.06) * 0.08) * atmosphereExposure;
    // Airglow: a faint green band about 100 km up, visible only above the night side.
    const float airglow = bell(height - 0.016, 0.004) * (1.0 - smoothstep(-0.3, -0.05, limbSun)) * u_lighting;
    spaceColor += float3(0.30, 0.85, 0.45) * airglow * 0.07 * atmosphereExposure;
    spaceColor += galaxy * u_galaxy_blend * (0.06 + 0.045 * (u_exposure - 1.0));
    spaceColor += sunGlow(ray, u_sun);
    spaceColor += float3(0.86, 0.91, 1.0) * stars(galactic, u_pixel_ratio) * (1.0 - min(1.0, outerHaze * scatter)) * mix(1.0, 0.6, u_galaxy_blend) * atmosphereExposure;
    const float4 moon = moonSurface(v_near, ray, sky, moonTexture, moonSampler);
    spaceColor = mix(spaceColor, moon.rgb, moon.a);
    float hazeAlpha = min(0.8, innerHaze * scatter * atmosphereExposure * 0.55);
    float3 surfaceColor = atmosphereColor * innerHaze * scatter * atmosphereExposure + u_night_color * shadow;
    float3 transmission = float3(1.0);
    const float daylightHaze = mix(1.0, smoothstep(-0.02, 0.12, sunHeight), u_lighting) * u_atmosphere_blend;
    if (distanceToCenter < 1.0 && daylightHaze > 0.0) {
        const float groundDistance = along - sqrt(max(0.0, 1.0 - distanceToCenter * distanceToCenter));
        const float3 atmosphereSun = normalize(mix(-ray, u_sun, u_lighting));
        const Atmosphere atmosphere = scatterAtmosphere(v_near, ray, atmosphereSun, groundDistance, transmittance, transmittanceSampler);
        transmission = mix(float3(1.0), atmosphere.transmission, daylightHaze);
        const float3 daylightColor = pow(1.0 - exp(-atmosphere.radiance * 8.0 * atmosphereExposure), float3(1.0 / 2.2));
        surfaceColor = mix(surfaceColor, daylightColor * 0.35 + u_night_color * shadow, daylightHaze);
        hazeAlpha = mix(hazeAlpha, 1.0 - dot(atmosphere.transmission, float3(0.2126, 0.7152, 0.0722)), daylightHaze);
    }
    const float2 lightsUv = earthUv(surface);
    const float radiance = nightLights.sample(nightLightsSampler, lightsUv).r;
    const float lights = pow(max(0.0, radiance - 0.025), 1.25);
    const float night = (1.0 - smoothstep(-0.16, 0.02, sunHeight)) * u_lighting * u_lights_blend;
    const float3 cityColor = mix(float3(1.0, 0.46, 0.12), float3(1.0, 0.90, 0.62), smoothstep(0.25, 0.8, lights));
    surfaceColor += (float3(1.0) - exp(-cityColor * lights * night * 1.8 * atmosphereExposure)) * transmission;
    float3 color = mix(surfaceColor, spaceColor, outside);
    float alpha = mix(shadow + hazeAlpha * (1.0 - shadow), 1.0, outside);
    float4 oceanColor = oceanSurface(surface, ray, daylight, sky, ocean, oceanSampler);
    oceanColor *= 1.0 - outside;
    color = color * (1.0 - oceanColor.a) + oceanColor.rgb;
    alpha = oceanColor.a + alpha * (1.0 - oceanColor.a);
    float4 cloud = cloudLayer(v_near, ray, along, distanceToCenter, sky, clouds, cloudsSampler);
    cloud.rgb = mix(cloud.rgb, atmosphereColor, innerHaze * scatter * 0.28);
    color = mix(color, cloud.rgb, cloud.a);
    alpha = cloud.a + alpha * (1.0 - cloud.a);
    alpha *= u_opacity;
    return half4(float4(color * u_opacity, alpha));
}
)";
};

} // namespace shaders
} // namespace mln
