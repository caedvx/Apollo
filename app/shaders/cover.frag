#version 440
// SPDX-License-Identifier: AGPL-3.0-or-later
// A picture in a rounded rectangle: the same signed-distance edge as rounded.frag, the image cropped to `source`
// (texture coordinates: origin, size) and faded in over a placeholder fill by `reveal`.
layout(location = 0) in vec2 vLocal;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;
    float radius;
    float reveal;
    vec4 fill;
    vec4 source;
};
layout(binding = 1) uniform sampler2D image;

float box(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    vec2 hs = size * 0.5;
    float d = box(vLocal - hs, hs, min(radius, min(hs.x, hs.y)));
    float coverage = clamp(0.5 - d, 0.0, 1.0);
    vec2 uv = source.xy + clamp(vLocal / size, 0.0, 1.0) * source.zw;
    fragColor = mix(fill, texture(image, uv), reveal) * coverage * qt_Opacity;
}
