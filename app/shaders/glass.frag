#version 440
// SPDX-License-Identifier: AGPL-3.0-or-later
// A rounded slab of glass over the backdrop: flat in the middle, curving over `bevel` at the rim where it bends what
// lies just beyond its edge inward, splitting red and blue apart as it does. Lit from the top left; the rim facing
// the light catches it, the far rim faintly. `dim` darkens the middle for legible text and eases off toward the rim
// so the bent edge stays bright. Port of the SkSL lens in the old app (shared-ui LiquidGlass), same maths.
layout(location = 0) in vec2 vLocal;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float margin;
    vec2 size;
    float radius;
    float bevel;
    float depth;
    float chroma;
    float dim;
    float shine;
    float zoom;
    float lift;
    float gloss;
    float rimDim;
    float frost;
    vec2 origin;       // the glass's top-left in backdrop pixels
    vec2 backdropSize; // backdrop size in pixels
    float flipY;       // 1 when the backdrop texture is stored bottom-up
};
layout(binding = 1) uniform sampler2D backdrop;

float box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

vec4 sampleAt(vec2 b, float lod) {
    vec2 uv = b / backdropSize;
    if (flipY > 0.5) uv.y = 1.0 - uv.y;
    return textureLod(backdrop, uv, lod);
}

// The backdrop at q (lens pixels), frosted. Mip levels stand in for the Gaussian blur: each level averages twice as
// wide, and four taps a frost-width apart smooth the steps between texels. Clamped so the rim never bends in
// what lies past the backdrop's edge; dividing out alpha undoes the darkening of blurred transparent pixels.
vec3 pick(vec2 q) {
    vec2 b = clamp(q - margin + origin, vec2(0.5), backdropSize - 0.5);
    vec4 s;
    if (frost <= 0.5) {
        s = sampleAt(b, 0.0);
    } else {
        float lod = log2(frost);
        float r = frost * 0.5;
        s = 0.25 * (sampleAt(b + vec2(-r, -r), lod) + sampleAt(b + vec2(r, -r), lod) +
                    sampleAt(b + vec2(-r, r), lod) + sampleAt(b + vec2(r, r), lod));
    }
    return s.rgb / max(s.a, 0.001);
}

void main() {
    vec2 xy = vLocal;
    vec2 hs = size * 0.5;
    vec2 p = xy - margin - hs;
    float d = box(p, hs, radius);
    if (d > 1.0) {
        fragColor = vec4(0.0);
        return;
    }
    vec2 g = vec2(box(p + vec2(1.0, 0.0), hs, radius) - box(p - vec2(1.0, 0.0), hs, radius),
                  box(p + vec2(0.0, 1.0), hs, radius) - box(p - vec2(0.0, 1.0), hs, radius));
    vec2 n = g / max(length(g), 0.0001);
    float bw = max(min(bevel, min(hs.x, hs.y)), 1.0);
    float x = clamp(-d / bw, 0.0, 1.0);
    float k = 1.0 - x;
    float lens = 1.0 - sqrt(max(1.0 - k * k, 0.0));
    vec2 off = n * depth * lens;
    vec2 at = margin + hs + p / zoom;
    vec3 c = vec3(pick(at + off * (1.0 + chroma)).r, pick(at + off).g, pick(at + off * (1.0 - chroma)).b);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, 1.2);
    c *= 1.0 - dim * mix(rimDim, 1.0, smoothstep(0.0, 1.0, x));
    vec2 light = normalize(vec2(-0.55, -0.85));
    float lit = max(dot(n, light), 0.0);
    float far = max(dot(n, -light), 0.0);
    float edge = exp(min(d, 0.0) / 1.4);
    float spec = edge * (0.16 + 0.84 * lit * lit + 0.4 * far * far) +
                 k * k * (0.12 * lit + 0.05 * far) * (1.0 - rimDim) / 0.45;
    c = mix(c, vec3(1.0), lift);
    vec2 q = (p - vec2(0.0, -0.42 * hs.y)) / (hs * vec2(0.62, 0.3));
    c += gloss * exp(-2.2 * dot(q, q));
    c += spec * shine;
    float a = clamp(0.5 - d, 0.0, 1.0) * qt_Opacity;
    fragColor = vec4(clamp(c, 0.0, 1.0) * a, a);
}
