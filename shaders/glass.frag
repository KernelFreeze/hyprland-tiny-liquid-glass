#version 300 es

// Glass behind a window or part of a surface: a rounded rectangle that
// refracts the blurred backdrop through a curved rim.
//
// Lengths are device pixels of the render target, origin at the top left.
// Colors are the values stored in the render target, premultiplied.

precision highp float;

in vec2 v_uv;

// The blurred backdrop, covering the device-pixel rectangle
// `captureOrigin`/`captureSize` of the render target.
uniform sampler2D tex;
uniform vec2 captureOrigin;
uniform vec2 captureSize;

uniform vec2 boxPos;
uniform vec2 boxSize;
// Corner radii: top left, top right, bottom right, bottom left.
uniform vec4 radii;

uniform float bezelWidth;
// Superellipse exponent of the rim's profile: 2 is a quarter circle.
uniform float bezelProfile;
uniform float thickness;
uniform float ior;
uniform float dispersion;
uniform float saturation;
// RGB, plus the mix amount in alpha.
uniform vec4 tint;
uniform float rimStrength;
uniform float rimWidth;
// Unit vector pointing toward the light, y down.
uniform vec2 light;
// Strength of the reflection that grows toward the rim, where the surface
// turns away from the viewer.
uniform float fresnel;
uniform float alpha;

layout(location = 0) out vec4 fragColor;

const vec3 GRAYSCALE_FACTORS = vec3(0.2126, 0.7152, 0.0722);

float roundedBoxSdf(vec2 p, vec2 halfSize, float r) {
    vec2 q = abs(p) - halfSize + vec2(r);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - r;
}

float cornerRadius(vec2 p, vec4 r) {
    if (p.x < 0.0)
        return p.y < 0.0 ? r.x : r.w;
    return p.y < 0.0 ? r.y : r.z;
}

// Gradient of the rounded-box SDF: the outward 2D normal of the shape.
vec2 roundedBoxGradient(vec2 p, vec2 halfSize, float r) {
    vec2 q = abs(p) - halfSize + vec2(r);
    vec2 s = vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
    if (q.x > 0.0 && q.y > 0.0)
        return s * normalize(q);
    if (q.x > q.y)
        return vec2(s.x, 0.0);
    return vec2(0.0, s.y);
}

// Where a point sits on the rim: its signed distance from the edge, and the
// direction the rim slopes down toward there.
//
// Near a corner, the rim is shaped as if the corner had a radius of `rimR`,
// at least the rim's width. With the corner's own radius `r`, a rim wider
// than the corner reaches the diagonal where the outward direction flips
// from one edge to the other, and the refraction shows that as a crease
// running in from the corner. Inside the zone of a `rimR` corner, the rim
// points away from that corner's center, and the distance is measured along
// that direction to the real edge, then stretched so that the rim ends at the
// real edge and starts `width` in from the `rimR` corner. Outside the zone,
// both corners have the same straight edge.
void rimShape(vec2 p, vec2 halfSize, float r, float rimR, float width, out float distance, out vec2 direction) {
    vec2 q = abs(p) - halfSize + vec2(rimR);
    if (q.x <= 0.0 || q.y <= 0.0) {
        distance = roundedBoxSdf(p, halfSize, rimR);
        direction = roundedBoxGradient(p, halfSize, rimR);
        return;
    }

    vec2 s = vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
    float rho = length(q);
    vec2 dir = q / rho;

    // From the corner's center, the real edge is the nearer of the two
    // straight sides and the real corner's arc, whose center is `inset`
    // further out on both axes.
    float inset = rimR - r;
    float edge = 1e9;
    if (dir.x > 1e-6)
        edge = min(edge, rimR / dir.x);
    if (dir.y > 1e-6)
        edge = min(edge, rimR / dir.y);
    float along = (dir.x + dir.y) * inset;
    float disc = along * along - 2.0 * inset * inset + r * r;
    if (disc >= 0.0) {
        float t = along + sqrt(disc);
        if (all(greaterThanEqual(t * dir, vec2(inset - 0.0001))))
            edge = min(edge, t);
    }

    distance = -width * (edge - rho) / max(edge - rimR + width, 0.001);
    direction = s * dir;
}

// Surface normal of the rim: horizontal at the edge, (0, 0, 1) once the
// surface is flat. The rim's height is h(u) = (1 - u^k)^(1/k), with u = 1 at
// the edge.
vec3 bevelNormal(float distance, vec2 gradient, float width, float profile) {
    float u = 1.0 - clamp(-distance / max(width, 0.001), 0.0, 1.0);
    float slope = pow(u, profile - 1.0) * pow(max(1.0 - pow(u, profile), 0.0001), 1.0 / profile - 1.0);
    return normalize(vec3(gradient * slope, 1.0));
}

// With an index of at least 1 the sample moves against the outward normal,
// so the glass only reads pixels inside its own shape. `ior - dispersion`
// can drop below 1, hence the clamp.
vec3 tap(vec2 position, vec3 normal, float eta) {
    vec3 refracted = refract(vec3(0.0, 0.0, -1.0), normal, 1.0 / max(eta, 1.0));
    vec2 target = position + refracted.xy * thickness;
    return texture(tex, (target - captureOrigin) / captureSize).rgb;
}

void main() {
    vec2 position = boxPos + v_uv * boxSize;
    vec2 halfSize = boxSize * 0.5;
    vec2 p = position - (boxPos + halfSize);

    float minHalf = min(halfSize.x, halfSize.y);
    float r = min(cornerRadius(p, radii), minHalf);
    float distance = roundedBoxSdf(p, halfSize, r);
    float coverage = clamp(0.5 - distance, 0.0, 1.0) * alpha;
    if (coverage <= 0.0)
        discard;

    float bezel = min(bezelWidth, minHalf);
    float rimDistance;
    vec2 gradient;
    rimShape(p, halfSize, r, min(max(r, bezel), minHalf), bezel, rimDistance, gradient);
    vec3 normal = bevelNormal(rimDistance, gradient, bezel, bezelProfile);

    vec3 color = vec3(
        tap(position, normal, ior - dispersion).r,
        tap(position, normal, ior).g,
        tap(position, normal, ior + dispersion).b
    );
    float luma = dot(color, GRAYSCALE_FACTORS);
    color = mix(vec3(luma), color, saturation);
    color = mix(color, tint.rgb, tint.a);

    // Schlick-style falloff on the rim's tilt: flat glass reflects almost
    // nothing, the steep edge reflects the most.
    float tilt = 1.0 - normal.z;
    color = mix(color, vec3(1.0), fresnel * tilt * tilt);

    // Rim light: a thin line on the edge, brightest facing the light and
    // dimmer facing away.
    float edge = smoothstep(-max(rimWidth, 0.001), 0.0, distance);
    float facing = dot(gradient, light);
    float lit = max(facing, 0.0);
    float back = max(-facing, 0.0);
    color += rimStrength * edge * edge * (0.12 + lit * lit + 0.45 * back * back);

    color = clamp(color, 0.0, 1.0);
    fragColor = vec4(color * coverage, coverage);
}
