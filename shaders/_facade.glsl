// The built-in facades (the web app's facade-shader.ts): soft glass bands, a look per kind of building, and at night a
// share of the buildings lit in long stretches. Generated per fragment and box-filtered. Uses ShadingUBO.
precision highp float;

// Styles: 0 plain, 1 curtain, 2 punched, 3 shopfront, 4 industrial, 5 parking, 6 house; 15 unknown, guessed

float facade_hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

// Integral of a pulse train with one window of width d centred in each unit cell
float facade_pulse_int(float x, float d) {
    return floor(x) * d + clamp(fract(x) - 0.5 * (1.0 - d), 0.0, d);
}

// Share of [x - w/2, x + w/2] covered by windows: exact box filter of the train
float facade_pulse(float x, float d, float w) {
    w = max(w, 1e-4);
    return (facade_pulse_int(x + 0.5 * w, d) - facade_pulse_int(x - 0.5 * w, d)) / w;
}

// 1 inside [lo, hi] in units of y, softened over the pixel footprint wy
float facade_between(float y, float lo, float hi, float wy) {
    return clamp((y - lo) / max(wy, 1e-4) + 0.5, 0.0, 1.0) * clamp((hi - y) / max(wy, 1e-4) + 0.5, 0.0, 1.0);
}

// How much of a style's buildings keep lights on, as a share of the share asked for
float facade_lit_share(int s) {
    if (s == 1) return 0.3;
    if (s == 2) return 0.35;
    if (s == 3) return 0.6;
    if (s == 4 || s == 5) return 0.0;
    return 0.3;
}

// 1 for a building whose lights are on tonight
float facade_on(float seed, int s, float lit_share) {
    return step(facade_hash(vec2(seed * 61.0, 3.7)), lit_share * facade_lit_share(s) * u_facade.y);
}

// A style for a building whose kind is not known, from its height and seed
float facade_guess(float height, float seed) {
    float r = fract(seed * 13.7);
    if (height < 9.0) return r < 0.6 ? 6.0 : 0.0;
    if (height < 16.0) return r < 0.5 ? 3.0 : r < 0.85 ? 2.0 : 0.0;
    if (height < 45.0) return r < 0.6 ? 2.0 : r < 0.9 ? 1.0 : 0.0;
    return r < 0.7 ? 1.0 : 2.0;
}

// Glass coverage, the share of it lit, and 0 warm to 1 cool light, at metres along and up a wall of a roof height
vec3 facade(float along, float up, float height, float seed, float style, float lit_share) {
    int s = int(style + 0.5);
    if (s == 0 || height < 3.0) return vec3(0.0);
    float storey_m = s == 6 ? 3.0 : 3.8;
    float levels = max(1.0, floor(height / storey_m + 0.35));
    float storey = height / levels;
    float y = up / storey;
    float wy = fwidth(y);
    // Under about two pixels a storey: flat average, nothing to shimmer
    float far = smoothstep(0.35, 0.6, wy);
    float s1 = fract(seed * 7.13), s2 = fract(seed * 3.71);

    float bay = 3.2, dx = 0.5, dy = 0.45, lo = 0.0, hi = levels - 0.3, stretch = 4.0, share = 0.22, cool = 0.0;
    if (s == 1) { bay = 1.6; dx = 0.9; dy = 0.52; stretch = 12.0; share = 0.25; cool = 1.0; }
    else if (s == 3) { hi = height > 14.0 ? hi : 1.0; share = 0.9; stretch = 30.0; }
    else if (s == 4) { dy = 0.22; dx = 0.8; bay = 4.0; lo = levels - 1.0; }
    else if (s == 5) { dy = 0.4; dx = 0.92; bay = 6.0; }
    else if (s != 2) { bay = 4.0; dx = 0.3; dy = 0.38; stretch = 1.0; share = 0.5; }
    float row_y = y - 0.15;
    float rows = mix(facade_pulse(row_y, dy, wy), dy, far);
    // A shopfront is one tall pane across the ground storey
    if (s == 3 && y < 1.0) rows = facade_between(y, 0.1, 0.85, wy);
    float x = along / bay;
    float wx = fwidth(x);
    // Columns only once a bay is six pixels wide; until then each floor is one band
    float cols = mix(dx, facade_pulse(x, dx, wx), smoothstep(0.25, 0.15, wx));
    float glass = rows * cols * facade_between(y, lo, hi, wy);

    // Most buildings stay dark; a lit one has a few floors lit in long stretches
    float on = facade_on(seed, s, lit_share);
    vec2 cell = vec2(floor(x / stretch + s2 * 5.0), floor(row_y));
    float lit = on * step(facade_hash(cell + seed * 97.0), share * mix(0.6, 1.4, s1));
    lit = mix(lit, on * share, far);
    return vec3(glass, lit, cool);
}

// Glass a soft cool tint of its wall by day; at night unlit glass barely darker and lit glass a gentle glow
vec3 facade_shade(vec3 wall, vec3 f) {
    vec3 glass = mix(wall, u_glass.rgb * (0.55 + 0.6 * dot(wall, vec3(0.2126, 0.7152, 0.0722))), u_glass.a);
    vec3 light = mix(u_window_light.rgb, vec3(0.8, 0.8, 0.76), f.z * 0.5);
    vec3 lit = mix(glass, light, f.y * u_facade.x * u_window_light.a);
    return mix(wall, lit, f.x);
}

// A shaded wall's colour with its facade: `wall` is metres along it, metres up it and the roof's height
vec3 shade_wall(vec3 color, vec3 wall, float seed, float style) {
    if (style > 14.5) style = facade_guess(wall.z, seed);
    return facade_shade(color, facade(wall.x, wall.y, wall.z, seed, style, 1.0));
}

// How much light a building spills on the ground round it, 0 to 1
float wall_light(float seed, float style, float height) {
    if (style > 14.5) style = facade_guess(height, seed);
    int s = int(style + 0.5);
    if (s == 0 || height < 3.0) return 0.0;
    return u_facade.x * facade_on(seed, s, 1.0) * (s == 3 ? 1.0 : 0.6);
}

precision mediump float;
