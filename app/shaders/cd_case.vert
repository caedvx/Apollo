#version 440
// SPDX-License-Identifier: AGPL-3.0-or-later
// Passes each corner's position in the face's own drawing space on to cd_case.frag. The perspective comes from the
// node's matrix (a projective QTransform), so the GPU interpolates that position perspective-correctly.
layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 localCoord;
layout(location = 0) out vec2 vLocal;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;
    float kind;
    float unit;
    vec2 stageFade;
    vec4 params;
    vec4 extra;
    vec4 source;
    vec4 fadeY;
    vec4 fadeW;
    vec4 fadeX;
};

void main() {
    vLocal = localCoord;
    gl_Position = qt_Matrix * qt_Vertex;
}
