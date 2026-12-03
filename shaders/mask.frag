#version 300 es

// Turns a layer's alpha into the mask that shapes its glass: 1 where the
// layer is opaque enough to count, 0 elsewhere.

precision highp float;

in vec2 v_uv;

uniform sampler2D tex;
uniform float threshold;

layout(location = 0) out vec4 fragColor;

void main() {
    fragColor = vec4(step(threshold, texture(tex, v_uv).a));
}
