#version 300 es

// Dual-Kawase upsample: one level of the blur, at twice the source's size.

precision highp float;

in vec2 v_uv;

uniform sampler2D tex;
// Tap spread, in the source's texture coordinates.
uniform vec2 halfpixel;

layout(location = 0) out vec4 fragColor;

void main() {
    vec2 uv = v_uv;
    vec2 h = halfpixel;
    vec4 sum = texture(tex, uv + vec2(-2.0 * h.x, 0.0));
    sum += texture(tex, uv + vec2(-h.x, h.y)) * 2.0;
    sum += texture(tex, uv + vec2(0.0, 2.0 * h.y));
    sum += texture(tex, uv + vec2(h.x, h.y)) * 2.0;
    sum += texture(tex, uv + vec2(2.0 * h.x, 0.0));
    sum += texture(tex, uv + vec2(h.x, -h.y)) * 2.0;
    sum += texture(tex, uv + vec2(0.0, -2.0 * h.y));
    sum += texture(tex, uv + vec2(-h.x, -h.y)) * 2.0;
    fragColor = sum / 12.0;
}
