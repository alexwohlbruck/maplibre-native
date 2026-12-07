layout (std140) uniform LandmarkPropsUBO {
    highp vec4 u_style_light;
    highp vec4 u_flavor;
    highp vec4 u_foliage_alt;
};

#include "_landmark_ubo.glsl"
#include "_shading.glsl"
#include "_facade.glsl"

uniform sampler2D u_mask;

in highp vec3 v_normal;
in highp vec2 v_uv;
in highp float v_floor;
in highp vec3 v_model;
in highp vec3 v_model_normal;
in highp vec4 v_sun;
in highp vec2 v_light_uv;
in highp vec3 v_anchor;
flat in highp vec3 v_color;
flat in highp vec3 v_emission;
flat in highp float v_role;
in highp float v_floodlight;
in highp float v_above;

const highp vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);

// The mask, its alpha scaled up with the mip level sampled so a thin lattice keeps its coverage far off
void landmark_cut() {
    if (u_draw.y < 0.0) return;
    highp float a = texture(u_mask, v_uv).a;
    highp vec2 texels = v_uv * vec2(textureSize(u_mask, 0));
    highp vec2 d = max(abs(dFdx(texels)), abs(dFdy(texels)));
    a *= 1.0 + max(0.0, log2(max(d.x, d.y))) * 0.3;
    if (a < u_draw.y) discard;
}

highp float hash3(highp vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

highp float landmark_noise3(highp vec3 x) {
    highp vec3 i = floor(x), f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash3(i), hash3(i + vec3(1, 0, 0)), f.x), mix(hash3(i + vec3(0, 1, 0)), hash3(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash3(i + vec3(0, 0, 1)), hash3(i + vec3(1, 0, 1)), f.x), mix(hash3(i + vec3(0, 1, 1)), hash3(i + vec3(1, 1, 1)), f.x), f.y),
               f.z);
}

bool is_surface(highp float role) { return role >= 6.0 && role <= 10.0; }
bool is_flat_surface(highp float role) { return role >= 8.0 && role <= 10.0; }

highp vec3 surface_color(highp vec3 base, highp float role, highp vec3 at) {
    if (role == 6.0) {
        highp float patches = landmark_noise3(at * 0.35);
        base = mix(base, u_foliage_alt.rgb, smoothstep(0.25, 0.75, patches));
        return base * mix(0.88, 1.08, landmark_noise3(at * 1.05 + 7.0));
    }
    if (role == 8.0) return base * mix(0.95, 1.04, landmark_noise3(at * 0.20));
    return base;
}

// The lamplight on the ground under a point, fading with its height over the ground
highp vec3 landmark_lamp_light(highp vec2 uv, highp float height) {
    if (u_light.a <= 0.0) return vec3(0.0);
    highp vec2 edge = abs(uv * 2.0 - 1.0);
    highp float reach = max(edge.x, edge.y);
    if (reach >= 1.0) return vec3(0.0);
    highp vec4 light = textureLod(u_lights, uv, 0.0);
    return (light.rgb * u_light.a + u_light.rgb * light.a) * (1.0 - smoothstep(0.8, 1.0, reach)) *
           exp(-max(height, 0.0) / max(u_shade_flags.z, 1e-3));
}

void main() {
    if (v_floor < 0.0) discard;
    landmark_cut();
    highp float cover = 0.35 / max(length(fwidth(v_model)), 1e-4);
    highp float alpha = v_role == 3.0 ? min(cover, 1.0)
        : v_role == 4.0 ? min(cover, 1.0) * smoothstep(0.90, 1.60, cover)
        : 1.0;
    if (alpha < 0.02) discard;
    highp vec4 paint = u_palette.w > 0.5 ? texture(u_mask, v_uv) : vec4(1.0);
    highp vec3 base = v_color * paint.rgb;
    highp vec3 own = base;
    highp float opacity_in = u_draw.z;
    bool glass = opacity_in < 1.0;
    bool neon = v_role == 5.0;
    bool surface = is_surface(v_role);
    highp float harmony_in = u_look.y;
    highp vec3 pulled = u_palette.rgb * mix(u_flavor.x, 0.95, dot(base, LUMA));
    highp vec3 toned = min(base * dot(pulled, LUMA) / max(dot(base, LUMA), 0.02), 1.0);
    base = glass || neon ? base : surface ? surface_color(base, v_role, v_model) : mix(base + (1.0 - base) * u_look.z, toned, u_look.w);
    highp float hi = max(base.r, max(base.g, base.b));
    highp float chroma = (hi - min(base.r, min(base.g, base.b))) / max(hi, 0.02);
    highp float harmony = mix(max(harmony_in, u_flavor.y), harmony_in, smoothstep(0.08, 0.35, chroma));
    base = mix(base, pulled, neon || surface ? 0.0 : glass ? harmony_in * 0.3 : harmony);
    highp vec3 n = normalize(v_normal);
    if (!gl_FrontFacing) n = -n;
    highp float value = dot(base, LUMA);
    highp float facing = clamp(dot(n, normalize(u_style_light.xyz)), 0.0, 1.0);
    highp float in_shadow = facing > 0.0 ? sun_shade(v_sun, sqrt(1.0 - facing * facing) / max(facing, 0.2)) : 0.0;
    highp float directional = clamp(dot(n, u_style_light.xyz), 0.0, 1.0) * (1.0 - in_shadow);
    directional = mix(1.0 - u_style_light.w, max(1.0 - value + u_style_light.w, 1.0), directional);
    if (glass) directional = mix(directional, 1.0, 0.7);
    highp float sky = mix(0.84, 1.05, n.z * 0.5 + 0.5);
    highp vec3 shaded = clamp((base + 0.03) * directional * sky * (1.0 - 0.1 * in_shadow), 0.0, 1.0);
    highp float height = u_eye.w;
    highp float rise = max(v_above, 0.0) / max(height, 1.0);
    highp float band_share = max(u_shade.y, 0.01);
    highp float band = rise < band_share ? (exp(-3.0 * rise / band_share) - 0.0498) * 1.0524 : 0.0;
    shaded *= 1.0 - u_shade.x * band * (1.0 - smoothstep(0.7, 0.95, n.z));
    if (is_flat_surface(v_role)) shaded = mix(shaded, base * (1.0 - 0.25 * in_shadow), smoothstep(0.80, 0.97, n.z));
    if (v_role == 1.0) {
        highp vec3 mn = abs(v_model_normal);
        bool wall = mn.y < 0.6;
        highp vec3 f = height < 8.0
            ? vec3(1.0, 0.5, u_look.x)
            : facade(mn.x > mn.z ? v_model.y : v_model.x, v_model.z, height, u_look.x, height > 36.0 ? 1.0 : 2.0, 2.5);
        f.x = u_draw.x > 0.5 ? 1.0 - paint.a : (wall ? f.x : 1.0);
        if (!wall) f.y = 0.0;
        shaded = facade_shade(shaded, f);
    }
    shaded += (base + 0.06) * landmark_lamp_light(v_light_uv, v_above);
    highp float night = u_flavor.w;
    highp float crown_share = u_place.w;
    highp float crown = night * smoothstep(height * (1.0 - crown_share), height, v_model.z) * step(0.001, crown_share);
    highp float flood = mix(1.0, 0.50, smoothstep(0.2, 0.9, n.z)) * (1.0 - 0.35 * (0.5 - 0.5 * dot(n.xy, vec2(0.6, -0.8))));
    shaded = mix(shaded, u_window_light.rgb * 0.9 * flood, crown * 0.45);
    highp vec3 floodlit = min(v_color * paint.rgb * vec3(0.949, 0.851, 0.722) * flood, 1.0);
    shaded = mix(shaded, floodlit, clamp(v_floodlight, 0.0, 1.0) * night * 0.75);
    if (v_emission != vec3(0.0)) {
        highp vec3 lit = pow(shaded, vec3(2.2)) + v_emission;
        shaded = pow(clamp(lit, 0.0, 1.0), vec3(1.0 / 2.2));
    }
    if (v_role == 2.0) shaded = pow(min(v_emission, 1.0), vec3(1.0 / 2.2));
    if (neon) {
        highp vec3 glow = pow(min(pow(own, vec3(2.2)) * 1.30 + 0.04, 1.0), vec3(1.0 / 2.2));
        glow *= mix(0.70, 1.0, abs(dot(n, normalize(u_eye.xyz - v_anchor))));
        shaded = mix(shaded, glow, night);
    }
    highp float opacity = opacity_in;
    if (glass) {
        highp float facing_eye = abs(dot(n, normalize(u_eye.xyz - v_anchor)));
        opacity = mix(opacity_in, 1.0, 0.85 * pow(1.0 - facing_eye, 3.0));
    }
    highp float a = alpha * opacity * u_flavor.z;
    fragColor = vec4(shaded * a, a);
}
