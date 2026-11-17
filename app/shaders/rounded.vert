#version 440
// SPDX-License-Identifier: AGPL-3.0-or-later
layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 localCoord;
layout(location = 0) out vec2 vLocal;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;
    float radius;
    float borderWidth;
    float blur;
    vec4 fill;
    vec4 border;
};

void main() {
    vLocal = localCoord;
    gl_Position = qt_Matrix * qt_Vertex;
}
