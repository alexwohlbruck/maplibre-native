// Generated code, do not modify this file!
#pragma once
#include <mln/shaders/shader_source.hpp>

namespace mln {
namespace shaders {

template <>
struct ShaderSource<BuiltIn::GlobeSkyShader, gfx::Backend::Type::OpenGL> {
    static constexpr const char* name = "GlobeSkyShader";
    static constexpr const char* vertex = R"(layout (std140) uniform GlobeSkyDrawableUBO {
    highp mat4 sky_inverse;
    highp mat4 sky_galactic;
    highp vec4 sky_sun;
    highp vec4 sky_moon;
    highp vec4 sky_night;
    highp vec4 sky_blends;
    highp vec4 sky_params;
    highp vec4 sky_exposure;
};

layout (location = 0) in vec2 a_pos;

out highp vec3 v_near;
out highp vec3 v_far;

// One triangle over the whole view; each fragment's ray runs from the near plane to clip depth 0.
void main() {
    vec2 p = a_pos;
    vec4 a = sky_inverse * vec4(p, -1.0, 1.0);
    vec4 b = sky_inverse * vec4(p, 0.0, 1.0);
    v_near = a.xyz / a.w;
    v_far = b.xyz / b.w;
    gl_Position = vec4(p, 0.0, 1.0);
}
)";
    static constexpr const char* fragment = R"(#ifdef GL_ES
precision highp float;
#endif

layout (std140) uniform GlobeSkyDrawableUBO {
    highp mat4 sky_inverse;
    highp mat4 sky_galactic;
    highp vec4 sky_sun;
    highp vec4 sky_moon;
    highp vec4 sky_night;
    highp vec4 sky_blends;
    highp vec4 sky_params;
    highp vec4 sky_exposure;
};

#define u_inverse sky_inverse
#define u_galactic mat3(sky_galactic)
#define u_sun sky_sun.xyz
#define u_lighting sky_sun.w
#define u_moon sky_moon.xyz
#define u_moon_visible sky_moon.w
#define u_night_color sky_night.xyz
#define u_night_brightness sky_night.w
#define u_lights_blend sky_blends.x
#define u_galaxy_blend sky_blends.y
#define u_atmosphere_blend sky_blends.z
#define u_cloud_blend sky_blends.w
#define u_ocean_blend sky_params.x
#define u_moon_blend sky_params.y
#define u_opacity sky_params.z
#define u_pixel_ratio sky_params.w
#define u_exposure sky_exposure.x

in highp vec3 v_near;
in highp vec3 v_far;

uniform sampler2D u_night_lights;
uniform sampler2D u_milky_way;
uniform sampler2D u_transmittance;
uniform sampler2D u_clouds;
uniform sampler2D u_ocean;

const float ATM_TOP = 1.0156961231;
const vec3 ATM_RAYLEIGH = vec3(36.9645420000, 86.3780180000, 210.8801000000);
const float ATM_MIE_SCATTERING = 25.4585160000;
const float ATM_MIE_EXTINCTION = 28.2872400000;
const vec3 ATM_OZONE = vec3(4.1411500000, 11.9838510000, 0.5415350000);
const float ATM_NODES[8] = float[8](-0.9602898565, -0.7966664774, -0.5255324099, -0.1834346425, 0.1834346425, 0.5255324099, 0.7966664774, 0.9602898565);
const float ATM_WEIGHTS[8] = float[8](0.1012285363, 0.2223810345, 0.3137066459, 0.3626837834, 0.3626837834, 0.3137066459, 0.2223810345, 0.1012285363);
struct Atmosphere {
    vec3 radiance;
    vec3 transmission;
};
vec3 atmosphereDensity(float h) {
    return vec3(exp(-h / 0.0012556898), exp(-h / 0.0001883535), max(0.0, 1.0 - abs(h - 0.0039240308) / 0.0023544185));
}
vec3 sunlightTransmission(vec3 point, vec3 sun) {
    float radius = length(point);
    float mu = clamp(dot(point, sun) / radius, -1.0, 1.0);
    vec2 uv = vec2(0.5 + 0.5 * sign(mu) * sqrt(abs(mu)), sqrt(clamp((radius - 1.0) / (ATM_TOP - 1.0), 0.0, 1.0)));
    uv = (uv * vec2(255.0, 63.0) + 0.5) / vec2(256.0, 64.0);
    return texture(u_transmittance, uv).rgb;
}
Atmosphere scatterAtmosphere(vec3 origin, vec3 ray, vec3 sun, float groundDistance) {
    Atmosphere result = Atmosphere(vec3(0.0), vec3(1.0));
    float along = dot(origin, ray);
    float discriminant = along * along - dot(origin, origin) + ATM_TOP * ATM_TOP;
    if (discriminant <= 0.0) return result;
    float root = sqrt(discriminant);
    float entry = max(0.0, -along - root);
    float exit = min(-along + root, groundDistance);
    if (exit <= entry) return result;
    float halfLength = (exit - entry) * 0.5;
    float middle = (entry + exit) * 0.5;
    float mu = clamp(dot(ray, sun), -1.0, 1.0);
    float rayleighPhase = 3.0 * (1.0 + mu * mu) / (16.0 * 3.14159265359);
    float miePhase = 0.36 / (4.0 * 3.14159265359 * pow(1.64 - 1.6 * mu, 1.5));
    vec3 depth = vec3(0.0);
    for (int i = 0; i < 8; i++) {
        vec3 point = origin + ray * (middle + halfLength * ATM_NODES[i]);
        vec3 density = atmosphereDensity(max(0.0, length(point) - 1.0));
        vec3 delta = density * halfLength * ATM_WEIGHTS[i];
        vec3 opticalDepth = ATM_RAYLEIGH * delta.x + ATM_MIE_EXTINCTION * delta.y + ATM_OZONE * delta.z;
        vec3 attenuation = exp(-ATM_RAYLEIGH * depth.x - ATM_MIE_EXTINCTION * depth.y - ATM_OZONE * depth.z);
        vec3 segmentTransmission = (1.0 - exp(-opticalDepth)) / max(opticalDepth, vec3(0.000001));
        vec3 source = ATM_RAYLEIGH * delta.x * rayleighPhase + vec3(ATM_MIE_SCATTERING * delta.y * miePhase);
        result.radiance += attenuation * sunlightTransmission(point, sun) * source * segmentTransmission;
        depth += delta;
    }
    result.transmission = exp(-ATM_RAYLEIGH * depth.x - ATM_MIE_EXTINCTION * depth.y - ATM_OZONE * depth.z);
    result.radiance += (1.0 - result.transmission) * vec3(0.002, 0.004, 0.009);
    return result;
}


const float CLOUD_RADIUS = 1.0011;
vec2 earthUv(vec3 point) {
    return vec2(atan(point.x, point.z) / 6.28318530718 + 0.5, 0.5 - asin(clamp(point.y, -1.0, 1.0)) / 3.14159265359);
}
float cloudDensity(vec3 point) {
    return pow(smoothstep(0.08, 0.98, texture(u_clouds, earthUv(point)).r), 1.15);
}
float cloudShadow(vec3 surface, float sunHeight) {
    if (u_cloud_blend == 0.0 || u_lighting == 0.0) return 0.0;
    float distance = -sunHeight + sqrt(sunHeight * sunHeight + CLOUD_RADIUS * CLOUD_RADIUS - 1.0);
    vec3 point = normalize(surface + u_sun * distance);
    return cloudDensity(point) * smoothstep(0.0, 0.16, sunHeight) * u_lighting * u_cloud_blend * 0.18;
}
vec4 cloudLayer(vec3 origin, vec3 ray, float along, float distanceToCenter) {
    if (u_cloud_blend == 0.0) return vec4(0.0);
    float discriminant = CLOUD_RADIUS * CLOUD_RADIUS - distanceToCenter * distanceToCenter;
    if (discriminant <= 0.0) return vec4(0.0);
    vec3 point = normalize(origin + ray * (along - sqrt(discriminant)));
    float density = cloudDensity(point) * u_cloud_blend;
    float sunHeight = dot(point, u_sun);
    float daylight = smoothstep(-0.08, 0.14, sunHeight);
    float brightness = mix(1.0, 0.025 + daylight * (0.50 + 0.475 * pow(max(sunHeight, 0.0), 0.45)), u_lighting);
    float twilight = exp(-pow(sunHeight / 0.10, 2.0)) * u_lighting;
    vec3 tint = mix(vec3(0.93, 0.97, 1.0), vec3(1.0, 0.63, 0.36), twilight * 0.65);
    vec3 color = tint * min(1.0, brightness * sqrt(u_exposure));
    return vec4(color, density * 0.88);
}


vec4 oceanSurface(vec3 normal, vec3 ray, float daylight) {
    if (u_ocean_blend == 0.0) return vec4(0.0);
    float water = smoothstep(0.75, 0.98, texture(u_ocean, earthUv(normal)).r);
    float ice = 1.0 - smoothstep(0.94, 0.99, abs(normal.y));
    float strength = water * ice * u_ocean_blend;
    float sunHeight = dot(normal, u_sun);
    float light = mix(1.0, daylight, u_lighting);
    float viewCosine = max(0.0, dot(normal, -ray));
    float fresnel = 0.02 + 0.98 * pow(1.0 - viewCosine, 5.0);
    float reflectedSun = max(0.0, dot(reflect(ray, normal), u_sun));
    float reflection = (pow(reflectedSun, 28.0) * 0.16 + pow(reflectedSun, 120.0) * 0.28)
        * (0.6 + fresnel * 2.0) * smoothstep(0.0, 0.12, sunHeight) * u_lighting;
    float coverage = strength * light * 0.42;
    vec3 color = vec3(0.065, 0.17, 0.39) * coverage;
    color += vec3(1.0, 0.96, 0.84) * reflection * strength;
    return vec4(color, coverage);
}


uniform sampler2D u_moon_texture;
vec4 moonSurface(vec3 origin, vec3 ray) {
    if (u_moon_visible == 0.0) return vec4(0.0);
    vec3 relative = origin - u_moon;
    float along = -dot(relative, ray);
    vec3 closest = relative + ray * along;
    float radius = 0.27270444200282534;
    float distance = length(closest);
    float pixel = max(fwidth(distance), 0.00001);
    float coverage = 1.0 - smoothstep(radius - pixel, radius + pixel, distance);
    if (along <= 0.0 || coverage <= 0.0) return vec4(0.0);
    vec3 normal = normalize(closest - ray * sqrt(max(0.0, radius * radius - distance * distance)));
    vec3 front = -normalize(u_moon);
    vec3 east = normalize(cross(vec3(0.0, 1.0, 0.0), front));
    vec3 north = cross(front, east);
    vec2 uv = vec2(0.5 + atan(dot(normal, east), dot(normal, front)) / 6.28318530718,
        0.5 - asin(clamp(dot(normal, north), -1.0, 1.0)) / 3.14159265359);
    vec3 albedo = mix(vec3(0.65), texture(u_moon_texture, uv).rgb, u_moon_blend);
    float sunlight = max(dot(normal, u_sun), 0.0);
    vec3 color = albedo * (0.004 + 0.996 * pow(sunlight, 0.55));
    return vec4(color, coverage);
}

vec3 hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    q += dot(q, q.yxz + 33.33);
    return fract((q.xxy + q.yzz) * q.zyx);
}
float stars(vec3 ray) {
    // Cube faces keep the star density even at the celestial poles.
    vec3 a = abs(ray);
    vec2 uv;
    float face;
    if (a.x > a.y && a.x > a.z) { uv = ray.yz / a.x; face = sign(ray.x); }
    else if (a.y > a.z) { uv = ray.xz / a.y; face = 3.0 * sign(ray.y); }
    else { uv = ray.xy / a.z; face = 5.0 * sign(ray.z); }
    vec2 grid = (uv + 1.0) * 180.0;
    vec2 cell = floor(grid);
    vec2 dx = dFdx(grid);
    vec2 dy = dFdy(grid);
    float determinant = dx.x * dy.y - dx.y * dy.x;
    // Zoomed in, neighbouring rays round to the same value; the NaN would survive mix() into the globe.
    if (abs(determinant) < 1e-12) return 0.0;
    float light = 0.0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            vec2 neighbor = cell + vec2(x, y);
            vec3 seed = hash(neighbor + face * 731.0);
            if (seed.x < 0.986) continue;
            vec2 offset = grid - neighbor - (0.2 + seed.xy * 0.6);
            vec2 delta = vec2(dy.y * offset.x - dy.x * offset.y, dx.x * offset.y - dx.y * offset.x)
                / (determinant * u_pixel_ratio);
            float radius = mix(0.35, 0.9, pow(seed.z, 14.0));
            float core = exp(-dot(delta, delta) / (radius * radius));
            float glow = exp(-dot(delta, delta) / 3.0) * 0.07 * pow(seed.z, 12.0);
            light += (core + glow) * (0.2 + 0.65 * pow(seed.z, 5.0));
        }
    }
    return light;
}
vec3 sunGlow(vec3 ray) {
    float angle = acos(clamp(dot(ray, u_sun), -1.0, 1.0));
    float antialias = max(fwidth(angle), 0.0001);
    float disc = 1.0 - smoothstep(0.00465 - antialias, 0.00465 + antialias, angle);
    float corona = exp(-angle / 0.014) * 0.7;
    float bloom = exp(-pow(angle / 0.065, 1.4)) * 0.16;
    float haze = exp(-pow(angle / 0.28, 2.0)) * 0.02;
    return vec3(1.0, 0.96, 0.82) * disc
        + vec3(1.0, 0.76, 0.45) * corona
        + vec3(1.0, 0.56, 0.23) * bloom
        + vec3(1.0, 0.80, 0.55) * haze;
}
float bell(float x, float width) {
    return exp(-(x / width) * (x / width));
}

void main() {
    vec3 ray = normalize(v_far - v_near);
    float along = max(0.0, -dot(v_near, ray));
    float distanceToCenter = length(v_near + ray * along);
    float edge = distanceToCenter - 1.0;
    float pixel = max(fwidth(distanceToCenter), 0.00001);
    float outside = smoothstep(-pixel, pixel, edge);
    vec3 tangent = normalize(v_near + ray * along);
    vec3 surface = normalize(v_near + ray * (along - sqrt(max(0.0, 1.0 - distanceToCenter * distanceToCenter))));
    float sunHeight = dot(surface, u_sun);
    float daylight = smoothstep(-0.12, 0.16, sunHeight);
    float direct = pow(max(sunHeight, 0.0), 0.45);
    float brightness = u_night_brightness + (1.0 - u_night_brightness) * daylight * (0.42 + 0.58 * direct);
    float shadow = (1.0 - min(1.0, brightness * u_exposure)) * u_lighting;
    shadow += cloudShadow(surface, sunHeight) * (1.0 - shadow);
    float limbSun = dot(tangent, u_sun);
    float scatter = mix(1.0, 0.12 + 0.88 * smoothstep(-0.22, 0.25, limbSun), u_lighting);
    float outerHaze = exp(-max(edge, 0.0) / 0.035) * 0.65;
    float outerRim = exp(-max(edge, 0.0) / 0.005) * 0.35;
    float innerHaze = exp(-sqrt(max(0.0, 1.0 - distanceToCenter * distanceToCenter)) * 5.0) * 0.6;
    vec3 blue = vec3(0.30, 0.59, 1.0);
    vec3 rim = vec3(0.70, 0.85, 1.0);
    float sunset = exp(-pow(limbSun / 0.13, 2.0)) * u_lighting;
    vec3 atmosphereColor = mix(blue, vec3(0.95, 0.40, 0.16), sunset * 0.5);
    float atmosphereExposure = sqrt(u_exposure);
    vec3 galactic = u_galactic * ray;
    vec2 skyUv = vec2(0.5 - atan(galactic.y, galactic.x) / 6.28318530718, 0.5 - asin(clamp(galactic.z, -1.0, 1.0)) / 3.14159265359);
    vec3 galaxy = pow(max(texture(u_milky_way, skyUv).rgb - vec3(0.04), vec3(0.0)), vec3(1.35));
    vec3 spaceColor = (atmosphereColor * outerHaze + rim * outerRim) * scatter * atmosphereExposure;
    // Twilight along the limb: gold where the sun has just set, deepening to red further into night.
    float ember = bell(limbSun + 0.1, 0.17) * u_lighting;
    float height = max(edge, 0.0);
    vec3 emberColor = mix(vec3(1.0, 0.66, 0.30), vec3(0.85, 0.22, 0.10), smoothstep(-0.02, -0.25, limbSun));
    spaceColor += emberColor * ember * (exp(-height / 0.02) * 0.33 + exp(-height / 0.06) * 0.08) * atmosphereExposure;
    // Airglow: a faint green band about 100 km up, visible only above the night side.
    float airglow = bell(height - 0.016, 0.004) * (1.0 - smoothstep(-0.3, -0.05, limbSun)) * u_lighting;
    spaceColor += vec3(0.30, 0.85, 0.45) * airglow * 0.07 * atmosphereExposure;
    spaceColor += galaxy * u_galaxy_blend * (0.06 + 0.045 * (u_exposure - 1.0));
    spaceColor += sunGlow(ray);
    spaceColor += vec3(0.86, 0.91, 1.0) * stars(galactic) * (1.0 - min(1.0, outerHaze * scatter)) * mix(1.0, 0.6, u_galaxy_blend) * atmosphereExposure;
    vec4 moon = moonSurface(v_near, ray);
    spaceColor = mix(spaceColor, moon.rgb, moon.a);
    float hazeAlpha = min(0.8, innerHaze * scatter * atmosphereExposure * 0.55);
    vec3 surfaceColor = atmosphereColor * innerHaze * scatter * atmosphereExposure + u_night_color * shadow;
    vec3 transmission = vec3(1.0);
    float daylightHaze = mix(1.0, smoothstep(-0.02, 0.12, sunHeight), u_lighting) * u_atmosphere_blend;
    if (distanceToCenter < 1.0 && daylightHaze > 0.0) {
        float groundDistance = along - sqrt(max(0.0, 1.0 - distanceToCenter * distanceToCenter));
        vec3 atmosphereSun = normalize(mix(-ray, u_sun, u_lighting));
        Atmosphere atmosphere = scatterAtmosphere(v_near, ray, atmosphereSun, groundDistance);
        transmission = mix(vec3(1.0), atmosphere.transmission, daylightHaze);
        vec3 daylightColor = pow(1.0 - exp(-atmosphere.radiance * 8.0 * atmosphereExposure), vec3(1.0 / 2.2));
        surfaceColor = mix(surfaceColor, daylightColor * 0.35 + u_night_color * shadow, daylightHaze);
        hazeAlpha = mix(hazeAlpha, 1.0 - dot(atmosphere.transmission, vec3(0.2126, 0.7152, 0.0722)), daylightHaze);
    }
    vec2 lightsUv = earthUv(surface);
    float radiance = texture(u_night_lights, lightsUv).r;
    float lights = pow(max(0.0, radiance - 0.025), 1.25);
    float night = (1.0 - smoothstep(-0.16, 0.02, sunHeight)) * u_lighting * u_lights_blend;
    vec3 cityColor = mix(vec3(1.0, 0.46, 0.12), vec3(1.0, 0.90, 0.62), smoothstep(0.25, 0.8, lights));
    surfaceColor += (vec3(1.0) - exp(-cityColor * lights * night * 1.8 * atmosphereExposure)) * transmission;
    vec3 color = mix(surfaceColor, spaceColor, outside);
    float alpha = mix(shadow + hazeAlpha * (1.0 - shadow), 1.0, outside);
    vec4 ocean = oceanSurface(surface, ray, daylight);
    ocean *= 1.0 - outside;
    color = color * (1.0 - ocean.a) + ocean.rgb;
    alpha = ocean.a + alpha * (1.0 - ocean.a);
    vec4 cloud = cloudLayer(v_near, ray, along, distanceToCenter);
    cloud.rgb = mix(cloud.rgb, atmosphereColor, innerHaze * scatter * 0.28);
    color = mix(color, cloud.rgb, cloud.a);
    alpha = cloud.a + alpha * (1.0 - cloud.a);
    alpha *= u_opacity;
    fragColor = vec4(color * u_opacity, alpha);
#ifdef OVERDRAW_INSPECTOR
    fragColor = vec4(1.0);
#endif
}
)";
};

} // namespace shaders
} // namespace mln
