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
