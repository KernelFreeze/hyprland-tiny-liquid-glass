#version 300 es

// Covers the whole target with the unit quad Hyprland's CShader uploads.
// `v_uv` is the target's own texture coordinate, so a texel written at `v_uv`
// is read back at the same coordinate.

in vec2 pos;
in vec2 texcoord;

out vec2 v_uv;

void main() {
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
    v_uv = texcoord;
}
