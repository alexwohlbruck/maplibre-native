layout (std140) uniform SkyDrawableUBO {
    highp vec4 u_sky_color;
    highp vec4 u_horizon_color;
    highp vec4 u_fog_color;
    highp vec2 u_horizon;
    highp vec2 u_horizon_normal;
    highp float u_sky_horizon_blend;
    highp float u_framebuffer_height;
    lowp float sky_pad1;
    lowp float sky_pad2;
};

// GL JS's sky: above the horizon, its colour turning into the sky's over `sky-horizon-blend`; the fog below it
void main() {
    highp vec2 position = vec2(gl_FragCoord.x, u_framebuffer_height - gl_FragCoord.y);
    highp float blend = dot(position - u_horizon, u_horizon_normal);
    fragColor = blend <= 0.0                ? u_fog_color
                : blend < u_sky_horizon_blend
                    ? mix(u_sky_color, u_horizon_color, pow(1.0 - blend / u_sky_horizon_blend, 2.0))
                    : u_sky_color;
}
