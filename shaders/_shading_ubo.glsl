// The map's shading (RenderShading), read alike by every receiver
layout (std140) uniform ShadingUBO {
    highp vec4 u_sun; // strength (0 with no sun map), a texel in uv, the depth a texel spans, unused
    highp vec4 u_occlusion_ground; // occlusion strength (0 with none) and power, ground slope to the light, ground shadow darkness
    highp vec4 u_shadow_color; // rgb, unused
    highp vec4 u_light; // the spill's colour at the lamplight's strength, and that strength (0 by day)
    highp vec4 u_shade; // wall foot darkness, its share of the wall, roofline edge darkness, its width in device px
    highp vec4 u_sun_tint; // rgb, how much lighter a wall's top is than its foot
    highp vec4 u_sky_tint; // rgb, how much lighter a roof is than the walls
    highp vec4 u_shade_flags; // extrusions shaded (1 or 0), facades (1 or 0), metres up a wall lamplight fades over, unused
    highp vec4 u_glass; // facade glass rgb, how much of it is the glass's own colour
    highp vec4 u_window_light; // rgb, window glow
    highp vec4 u_facade; // night (1 lights windows), share of lit buildings, unused, unused
};
