#version 440
// Liquid Glass rim (IDEA.md 4.3 layer 4, ref 04): a bright edge whose intensity follows the surface normal against a
// top-left light, so the top-left and bottom-right edges catch light and the others stay dim, plus a faint inner
// glow that reads as material thickness. Rounded-rect SDF, so it follows any radius (capsule included).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 itemSize;
    float radius;
    float rimWidth;     // bright band, px
    float glowWidth;    // inner glow, px
    float base;         // rim intensity on edges facing away from the light
    float strength;     // extra intensity on edges facing the light (and the opposite edge)
    float glow;         // inner glow intensity
    vec4 color;
    float lightX;       // direction the light comes FROM (y down); (0,-1) = top/bottom edges catch it
    float lightY;
};

float sdRoundBox(vec2 p, vec2 b, float r)
{
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main()
{
    vec2 he = itemSize * 0.5;   // ('half' is reserved in GLSL)
    vec2 p = qt_TexCoord0 * itemSize - he;
    float r = min(radius, min(he.x, he.y));
    float d = sdRoundBox(p, he, r);              // < 0 inside
    float aa = max(fwidth(d), 1e-3);
    float inside = 1.0 - smoothstep(-aa, 0.0, d);  // shape coverage
    float band = smoothstep(-rimWidth - aa, -rimWidth, d) * inside;
    float inner = smoothstep(-glowWidth, 0.0, d) * inside;

    vec2 e = vec2(0.5, 0.0);
    vec2 n = vec2(sdRoundBox(p + e.xy, he, r) - sdRoundBox(p - e.xy, he, r),
                  sdRoundBox(p + e.yx, he, r) - sdRoundBox(p - e.yx, he, r));
    n = length(n) > 1e-5 ? normalize(n) : vec2(0.0);
    float facing = abs(dot(n, normalize(vec2(lightX, lightY))));   // y down; default light from the top-left
    float k = band * (base + strength * facing * facing) + inner * glow * (0.4 + 0.6 * facing);
    float a = clamp(k * color.a, 0.0, 1.0);
    fragColor = vec4(color.rgb * a, a) * qt_Opacity;            // premultiplied
}
