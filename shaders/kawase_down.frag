#version 300 es

// Dual-Kawase downsample: one level of the blur, at half the source's size.

precision highp float;

in vec2 v_uv;

uniform sampler2D tex;
// Maps the target's coordinate to the region of `tex` it covers. The first
// pass reads a window-sized region out of the whole render target; later
// passes read a full level.
uniform vec2 uvOffset;
uniform vec2 uvScale;
// Tap spread, in the source's texture coordinates.
uniform vec2 halfpixel;

layout(location = 0) out vec4 fragColor;

void main() {
    vec2 uv = uvOffset + v_uv * uvScale;
    vec4 sum = texture(tex, uv) * 4.0;
    sum += texture(tex, uv - halfpixel);
    sum += texture(tex, uv + halfpixel);
    sum += texture(tex, uv + vec2(halfpixel.x, -halfpixel.y));
    sum += texture(tex, uv - vec2(halfpixel.x, -halfpixel.y));
    fragColor = sum / 8.0;
}
