layout (location = 0) in vec2 a_pos;

// One triangle over the whole view
void main() {
    gl_Position = vec4(a_pos, 0.0, 1.0);
}
