#version 300 es

// `pos` and `texcoord` are the unit quad Hyprland's CShader uploads; `proj`
// maps it onto the glass box in the render target.
uniform mat3 proj;

in vec2 pos;
in vec2 texcoord;

out vec2 v_uv;

void main() {
    gl_Position = vec4(proj * vec3(pos, 1.0), 1.0);
    v_uv = texcoord;
}
