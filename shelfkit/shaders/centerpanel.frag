#version 440
// A centre panel's fill, rim and drop shadow in one pass (metrics.centerPanel, shell/spotlight/GlassPanel.qml). The
// item is `margin` larger than the panel on every side. The shadow is the exact Gaussian blur of the rounded box and
// stops under the panel's own antialiased edge, so there is no seam, no square corner and nothing under the glass.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    float margin;
    float tint;         // grey level of the fill, 0..1
    vec2 panelSize;
    vec4 fill;          // alpha at the top, bend position (0..1), alpha at the bend, alpha at the bottom
    vec4 rim;           // white at the top, black at the sides, white at the bottom (alphas), and a fine bright line right at the bottom edge
    vec4 shadow;        // alpha, sigma, y offset
};

float sdRoundBox(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

vec2 erf2(vec2 x)   // Abramowitz-Stegun 7.1.27, error < 5e-4
{
    vec2 s = sign(x), a = abs(x);
    x = 1.0 + (0.278393 + (0.230389 + 0.078108 * (a * a)) * a) * a;
    x *= x;
    return s - s / (x * x);
}

// one row of the rounded box, blurred along x
float shadowRow(float x, float y, float sigma, float r, vec2 b)
{
    float d = min(b.y - r - abs(y), 0.0);
    float half_ = b.x - r + sqrt(max(0.0, r * r - d * d));
    vec2 i = 0.5 + 0.5 * erf2((x + vec2(-half_, half_)) * (0.70710678 / sigma));
    return i.y - i.x;
}

float boxShadow(vec2 p, vec2 b, float r, float sigma)
{
    float lo = clamp(-3.0 * sigma, p.y - b.y, p.y + b.y), hi = clamp(3.0 * sigma, p.y - b.y, p.y + b.y);
    float stepY = (hi - lo) / 8.0, y = lo + stepY * 0.5, v = 0.0;
    for (int i = 0; i < 8; i++) {
        v += shadowRow(p.x, p.y - y, sigma, r, b) * exp(-0.5 * y * y / (sigma * sigma)) * 0.39894228 / sigma * stepY;
        y += stepY;
    }
    return v;
}

void main()
{
    vec2 b = panelSize * 0.5;
    vec2 p = qt_TexCoord0 * (panelSize + 2.0 * margin) - margin - b;
    float r = min(radius, min(b.x, b.y));
    float d = sdRoundBox(p, b, r);
    float cover = clamp(0.5 - d, 0.0, 1.0);

    vec4 c = vec4(0.0);
    if (cover > 0.0) {
        float y = clamp((p.y + b.y) / panelSize.y, 0.0, 1.0);
        float a = y < fill.y ? mix(fill.x, fill.z, y / fill.y) : mix(fill.z, fill.w, (y - fill.y) / (1.0 - fill.y));
        c = vec4(vec3(tint * a), a);
        float line = clamp(1.0 - abs(d + 0.5), 0.0, 1.0);
        if (line > 0.0) {
            float ny = sdRoundBox(p + vec2(0.0, 0.5), b, r) - sdRoundBox(p - vec2(0.0, 0.5), b, r);   // -1 top, 1 bottom
            float k = ny * ny;
            float white = k * (ny < 0.0 ? line * rim.x : line * rim.z + clamp(1.0 + d, 0.0, 1.0) * rim.w), black = line * (1.0 - k) * rim.y;
            c = vec4(c.rgb * (1.0 - black), c.a + (1.0 - c.a) * black);
            c = c * (1.0 - white) + vec4(white);
        }
        c *= cover;
    }
    if (cover < 1.0) {
        float s = shadow.x * boxShadow(p - vec2(0.0, shadow.z), b, r, shadow.y);
        // the last few px before the item ends: exactly nothing at the border
        vec2 edge = b + margin - abs(p);
        s *= clamp(min(edge.x, edge.y) / 8.0, 0.0, 1.0);
        c.a += s * (1.0 - cover);
    }
    // under one 8-bit step a slow gradient shows bands: spread the rounding
    float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
    if (c.a > 0.004)
        c += vec4(vec3(0.0), n / 255.0) * (1.0 - cover);
    fragColor = c * qt_Opacity;
}
