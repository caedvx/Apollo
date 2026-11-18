#version 440
// SPDX-License-Identifier: AGPL-3.0-or-later
// Every painted part of the CD world (JewelCase3d, Disc): one face of the case, the disc, the floor's
// reflection and shadow. `kind` picks the part; each is drawn in its own space, `size` pixels wide and tall, with
// `unit` pixels per millimetre. Layers are stacked bottom-up with "over", exactly as the the old app canvas draws them,
// and every edge is box-filtered against the pixel's footprint (fwidth), so thin ribs and seams stay smooth when
// the face is tilted and squeezed.
layout(location = 0) in vec2 vLocal;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 size;
    float kind;
    float unit;
    vec2 stageFade;    // the stage's width and its edge fade (0: no fade)
    vec4 params;  // per kind, see main()
    vec4 extra;   // x: 1 when there is a cover
    vec4 source;  // the cover's crop in texture coordinates: x, y, width, height
    vec4 fadeY;   // reflection: the face→item map's y row (x, y, 1 coefficients) and where the fade starts
    vec4 fadeW;   // the face→item map's w row; reflection: how long the floor fade is
    vec4 fadeX;   // the map's x row, for the edge fade
};
layout(binding = 1) uniform sampler2D cover;

const float PI = 3.14159265358979;
const vec4 CLEAR = vec4(0.0);

// The size of one screen pixel in local units, per axis.
vec2 px;

vec4 grey(float v, float a) { return vec4(vec3(v / 255.0), a); }
vec4 white(float a) { return vec4(1.0, 1.0, 1.0, a); }
vec4 black(float a) { return vec4(0.0, 0.0, 0.0, a); }
vec4 premul(vec4 c) { return vec4(c.rgb * c.a, c.a); }
vec4 over(vec4 dst, vec4 src) { return src + dst * (1.0 - src.a); }
/// Lays a straight (unpremultiplied) colour over `dst` where `coverage` says.
vec4 paint(vec4 dst, vec4 straight, float coverage) { return over(dst, premul(straight) * coverage); }

/// How much of the pixel's footprint [x ± w/2] falls inside [a, b].
float span(float x, float a, float b, float w) {
    float lo = max(x - 0.5 * w, a);
    float hi = min(x + 0.5 * w, b);
    return clamp((hi - lo) / w, 0.0, 1.0);
}
float rect(vec2 p, vec2 origin, vec2 extent) {
    return span(p.x, origin.x, origin.x + extent.x, px.x) * span(p.y, origin.y, origin.y + extent.y, px.y);
}
/// A stroke of width `sw` centred on a rectangle's edge (the old UI toolkit's Stroke style).
float frame(vec2 p, vec2 origin, vec2 extent, float sw) {
    float outer = rect(p, origin - 0.5 * sw, extent + sw);
    vec2 inner = extent - sw;
    float hole = inner.x > 0.0 && inner.y > 0.0 ? rect(p, origin + 0.5 * sw, inner) : 0.0;
    return max(outer - hole, 0.0);
}
/// A vertical line of width `sw` with flat ends, from top to bottom.
float vline(vec2 p, float x, float sw) { return rect(p, vec2(x - 0.5 * sw, 0.0), vec2(sw, size.y)); }

float radialPx() { return 0.5 * (px.x + px.y); }
float circle(vec2 p, vec2 c, float r) { return span(length(p - c), -1.0, r, radialPx()); }
float ring(vec2 p, vec2 c, float r, float sw) { return span(length(p - c), r - 0.5 * sw, r + 0.5 * sw, radialPx()); }

/// One more stop of a gradient: past stop `a`, the colour runs from `ca` to `cb` (reached at `b`). Applied stop by
/// stop in ascending order, starting from the first colour, this gives the whole gradient. Colours are straight
/// (unpremultiplied) and mixed that way, like Skia's gradients. (No arrays: the GLSL 1.20 variant qsb makes for
/// OpenGL can't hold constant arrays.)
vec4 stop(vec4 col, float t, float a, vec4 ca, float b, vec4 cb) {
    return t > a ? mix(ca, cb, clamp((t - a) / max(b - a, 1e-6), 0.0, 1.0)) : col;
}
/// Where `p` falls along a linear gradient from `a` to `b`, clamped.
float along(vec2 p, vec2 a, vec2 b) {
    vec2 d = b - a;
    return clamp(dot(p - a, d) / dot(d, d), 0.0, 1.0);
}
/// Where `p` falls around a sweep gradient about `c`: 0 pointing right, growing clockwise on screen.
float sweep(vec2 p, vec2 c) { return fract(atan(p.y - c.y, p.x - c.x) / (2.0 * PI) + 1.0); }

/// The cover (premultiplied) at `t` across the art's square, 0..1.
vec4 art(vec2 t) { return texture(cover, source.xy + clamp(t, 0.0, 1.0) * source.zw); }

/// The booklet behind the lid: dark card under the cover.
vec4 booklet(vec4 col, vec2 p, vec2 at, float b) {
    float inside = rect(p, at, vec2(b));
    col = paint(col, grey(28.0, 1.0), inside);
    if (extra.x > 0.5) col = over(col, art((p - at) / b) * inside);
    return col;
}

vec4 frontFace(vec2 p, float angle) {
    float u = unit;
    vec2 s = size;
    vec4 col = premul(grey(6.0, 1.0));
    float b = 120.0 * u;
    vec2 at = vec2(15.0 * u, (125.0 - 120.0) / 2.0 * u);
    col = booklet(col, p, at, b);
    // Booklet sits a hair under the lid: a soft inner shadow along its top.
    col = paint(col, mix(black(0.35), CLEAR, clamp((p.y - at.y) / (3.0 * u), 0.0, 1.0)), rect(p, at, vec2(b, 3.0 * u)));
    // Lid tabs on the opening side that hold the booklet.
    for (int i = 0; i < 2; ++i) {
        float t = i == 0 ? 0.16 : 0.84;
        col = paint(col, white(0.05), rect(p, vec2(at.x + b - 1.6 * u, at.y + b * t - 4.0 * u), vec2(2.4 * u, 8.0 * u)));
    }
    // Hinge: frosted plastic with fine ribs and the knuckle seam.
    col = paint(col, grey(138.0, 0.16), rect(p, vec2(0.0), vec2(8.0 * u, s.y)));
    for (float x = 0.8 * u; x < 8.0 * u - 0.6 * u; x += 0.9 * u) col = paint(col, white(0.07), vline(p, x, 0.5 * u));
    col = paint(col, white(0.28), vline(p, 8.0 * u, 0.5 * u));
    for (int i = 0; i < 2; ++i) {
        float t = i == 0 ? 0.06 : 0.94;
        col = paint(col, white(0.16), rect(p, vec2(0.0, s.y * t - 4.0 * u), vec2(8.0 * u)));
    }
    // Raised lid lip inside the edge.
    col = paint(col, white(0.10), frame(p, vec2(1.4 * u), s - 2.8 * u, 0.6 * u));
    // Glare slides across the lid as the case turns, brightest at glancing angles.
    float g = params.y;
    float t = along(p, vec2(0.0), s);
    float s0 = clamp(g - 0.22, 0.0, 1.0), s1 = clamp(g - 0.04, 0.0, 1.0), s2 = clamp(g, 0.0, 1.0);
    float s3 = clamp(g + 0.03, 0.0, 1.0), s4 = clamp(g + 0.2, 0.0, 1.0);
    vec4 glare = CLEAR;
    glare = stop(glare, t, s0, CLEAR, s1, white(0.13));
    glare = stop(glare, t, s1, white(0.13), s2, white(0.2));
    glare = stop(glare, t, s2, white(0.2), s3, white(0.06));
    glare = stop(glare, t, s3, white(0.06), s4, CLEAR);
    col = paint(col, glare, 1.0);
    col = paint(col, white(abs(sin(angle)) * 0.08 + 0.025), 1.0);
    col = paint(col, white(0.3), frame(p, vec2(0.0), s, 0.45 * u));
    return col;
}

/// The open tray: black plastic, the ring the disc sits in, and the hub when the disc is away.
vec4 trayFace(vec2 p, bool hasDisc) {
    float u = unit;
    vec2 s = size;
    vec4 col = premul(grey(7.0, 1.0));
    col = paint(col, white(0.12), frame(p, vec2(1.4 * u), s - 2.8 * u, 0.5 * u));
    vec2 c = vec2(s.x / 2.0 + 2.0 * u, s.y / 2.0);
    float r = 59.0 * u;
    col = paint(col, white(0.05), circle(p, c, r + 1.5 * u));
    if (!hasDisc) {
        // Hub teeth that grip the disc: twelve, one every 30°, the first pointing up.
        vec2 q = p - c;
        float turn = floor(0.5 + atan(q.x, -q.y) / (PI / 6.0)) * (PI / 6.0);
        float cs = cos(turn), sn = sin(turn);
        vec2 local = vec2(cs * q.x + sn * q.y, -sn * q.x + cs * q.y);
        col = paint(col, grey(36.0, 1.0), rect(local, vec2(-0.8 * u, -7.5 * u), vec2(1.6 * u, 4.0 * u)));
        col = paint(col, grey(21.0, 1.0), circle(p, c, 3.2 * u));
    }
    return col;
}

/// Inside the open lid: the booklet behind clear plastic, held by the tabs.
vec4 lidInsideFace(vec2 p) {
    float u = unit;
    vec2 s = size;
    float b = 120.0 * u;
    vec4 col = premul(grey(11.0, 1.0));
    col = booklet(col, p, vec2(s.x - 15.0 * u - b, (125.0 - 120.0) / 2.0 * u), b);
    col = paint(col, white(0.05), 1.0);
    col = paint(col, stop(white(0.12), along(p, vec2(0.0), s), 0.0, white(0.12), 0.35, CLEAR), 1.0);
    col = paint(col, white(0.28), frame(p, vec2(0.0), s, 0.45 * u));
    return col;
}

/// A spine's plastic over its print (the print is a text node drawn between spineBase and this).
vec4 spineOver(vec2 p, bool lidAtRight) {
    float u = unit;
    vec2 s = size;
    float lid = 2.2 * u;
    vec4 col = CLEAR;
    col = paint(col, grey(154.0, 0.18), rect(p, vec2(lidAtRight ? s.x - lid : 0.0, 0.0), vec2(lid, s.y)));
    col = paint(col, white(0.25), vline(p, lidAtRight ? s.x - lid : lid, 0.4 * u));
    float t = clamp(p.x / s.x, 0.0, 1.0);
    vec4 sheen = stop(white(0.10), t, 0.0, white(0.10), 0.5, CLEAR);
    sheen = stop(sheen, t, 0.5, CLEAR, 1.0, white(0.06));
    col = paint(col, sheen, 1.0);
    col = paint(col, white(0.22), frame(p, vec2(0.0), s, 0.4 * u));
    return col;
}

/// Top and bottom edges: the lid's strip, the hinge knuckles and fine moulding lines.
vec4 edgeFace(vec2 p, bool lidAtBottom) {
    float u = unit;
    vec2 s = size;
    float lid = 2.2 * u;
    vec4 col = premul(grey(12.0, 1.0));
    col = paint(col, grey(154.0, 0.2), rect(p, vec2(0.0, lidAtBottom ? s.y - lid : 0.0), vec2(s.x, lid)));
    col = paint(col, white(0.12), rect(p, vec2(0.0), vec2(8.0 * u, s.y)));
    // Lines every 2.2 mm from the left edge; only the nearest one can touch this pixel.
    float pitch = 2.2 * u;
    float last = ceil(s.x / pitch) - 1.0;
    float k = clamp(floor(0.5 + p.x / pitch), 0.0, last);
    col = paint(col, white(0.035), vline(p, k * pitch, 0.4 * u));
    col = paint(col, white(0.22), frame(p, vec2(0.0), s, 0.4 * u));
    return col;
}

/// The disc under its print: silver, then the label band turned by `angle` (radians, clockwise).
vec4 discBase(vec2 p, float angle) {
    vec2 c = size / 2.0;
    float r = min(size.x, size.y) / 2.0;
    vec4 col = CLEAR;
    float t = sweep(p, c);
    vec4 silver = grey(233.0, 1.0);
    silver = stop(silver, t, 0.0, grey(233.0, 1.0), 0.25, grey(156.0, 1.0));
    silver = stop(silver, t, 0.25, grey(156.0, 1.0), 0.5, grey(247.0, 1.0));
    silver = stop(silver, t, 0.5, grey(247.0, 1.0), 0.75, grey(140.0, 1.0));
    silver = stop(silver, t, 0.75, grey(140.0, 1.0), 1.0, grey(233.0, 1.0));
    col = paint(col, silver, circle(p, c, r));
    float d = length(p - c);
    float band = span(d, r * 0.38, r * 0.97, radialPx());
    col = paint(col, grey(28.0, 1.0), band);
    if (extra.x > 0.5) {
        float cs = cos(angle), sn = sin(angle);
        vec2 q = p - c;
        vec2 turned = vec2(cs * q.x + sn * q.y, -sn * q.x + cs * q.y) + c;
        col = over(col, art(turned / (2.0 * r)) * band);
    }
    return col;
}

/// Over the print: the clear hub, the stacking rings, and light that stays put while the disc turns under it.
vec4 discOver(vec2 p) {
    vec2 c = size / 2.0;
    float r = min(size.x, size.y) / 2.0;
    vec4 col = CLEAR;
    col = paint(col, white(0.14), circle(p, c, r * 0.38));
    col = paint(col, black(0.25), ring(p, c, r * 0.3, r * 0.012));
    col = paint(col, white(0.45), ring(p, c, r * 0.24, r * 0.01));
    float inside = circle(p, c, r);
    float t = sweep(p, c);
    vec4 light = CLEAR;
    light = stop(light, t, 0.0, CLEAR, 1.0 / 6.0, white(0.16));
    light = stop(light, t, 1.0 / 6.0, white(0.16), 2.0 / 6.0, CLEAR);
    light = stop(light, t, 2.0 / 6.0, CLEAR, 3.0 / 6.0, black(0.10));
    light = stop(light, t, 3.0 / 6.0, black(0.10), 4.0 / 6.0, CLEAR);
    light = stop(light, t, 4.0 / 6.0, CLEAR, 5.0 / 6.0, white(0.12));
    light = stop(light, t, 5.0 / 6.0, white(0.12), 1.0, CLEAR);
    col = paint(col, light, inside);
    float d = along(p, c - r, c + r);
    vec4 diagonal = stop(white(0.22), d, 0.0, white(0.22), 0.45, CLEAR);
    diagonal = stop(diagonal, d, 0.45, CLEAR, 1.0, black(0.18));
    col = paint(col, diagonal, inside);
    col = paint(col, white(0.35), ring(p, c, r - 0.75, 1.5));
    return col;
}

/// The hole through the middle: cleared, so whatever is behind shows.
float discMask(vec2 p) {
    vec2 c = size / 2.0;
    float r = min(size.x, size.y) / 2.0;
    return 1.0 - circle(p, c, r * 0.1);
}

void main() {
    vec2 p = vLocal;
    px = max(fwidth(p), vec2(1e-4));
    int k = int(kind + 0.5);
    vec4 col = CLEAR;
    float clip = rect(p, vec2(0.0), size);
    if (k == 1) {
        // params: x = the case's turn (radians), y = the glare's centre.
        col = frontFace(p, params.x) * clip;
    } else if (k == 2) {
        col = premul(grey(16.0, 1.0)) * clip;
    } else if (k == 3) {
        // params.x: 1 when the lid is on the right of this spine.
        col = spineOver(p, params.x > 0.5) * clip;
    } else if (k == 4) {
        // params.x: 1 when the lid is along the bottom of this edge.
        col = edgeFace(p, params.x > 0.5) * clip;
    } else if (k == 5) {
        // params.x: 1 when a disc lies in the tray.
        col = trayFace(p, params.x > 0.5) * clip;
    } else if (k == 6) {
        col = lidInsideFace(p) * clip;
    } else if (k == 7) {
        col = paint(CLEAR, grey(154.0, 0.22), 1.0);
        col = paint(col, white(0.25), frame(p, vec2(0.0), size, 0.3 * unit));
        col *= clip;
    } else if (k == 8) {
        // params.x: the face's shade.
        col = premul(black(params.x)) * clip;
    } else if (k == 9) {
        // params.x: the disc's turn (radians).
        col = discBase(p, params.x) * discMask(p);
    } else if (k == 10) {
        col = discOver(p) * discMask(p);
    } else if (k == 11) {
        // The front mirrored in the floor, dimmed (params.z) and faded out going down the floor.
        col = paint(frontFace(p, params.x), black(params.z), 1.0) * clip;
        float y = dot(fadeY.xyz, vec3(p, 1.0)) / dot(fadeW.xyz, vec3(p, 1.0));
        col *= 0.32 * (1.0 - clamp((y - fadeY.w) / fadeW.w, 0.0, 1.0));
    } else if (k == 12) {
        // A soft contact shadow, in item coordinates: params = centre x, y, radius, darkness.
        vec2 q = vec2(p.x - params.x, (p.y - params.y) / 0.09);
        col = premul(black(params.w * (1.0 - clamp(length(q) / params.z, 0.0, 1.0))));
    }
    // On the shelf, cases fade out over the stage's left and right edges (CdShelf); x is in item pixels.
    if (stageFade.y > 0.0) {
        vec3 h = vec3(p, 1.0);
        float x = dot(fadeX.xyz, h) / dot(fadeW.xyz, h);
        col *= clamp(x / stageFade.y, 0.0, 1.0) * clamp((stageFade.x - x) / stageFade.y, 0.0, 1.0);
    }
    fragColor = col * qt_Opacity;
}
