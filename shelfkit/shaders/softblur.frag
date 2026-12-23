#version 440
// Text and icons that sharpen out of a blur (shelfkit/qml/ShelfKit/SoftBlur.qml): 16 samples on a golden-angle spiral
// from the mip level that fits their spacing, so any radius costs the same. Below `front` (px from the top, < 0 = off)
// lines are still blurred and transparent: an answer appears line by line. fadeEnds: left and right edge fade, px.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float radius;
    float front;
    float frontSoft;
    float frontBlur;
    float pixelRatio;
    vec2 itemSize;
    vec2 fadeEnds;
};
layout(binding = 1) uniform sampler2D source;

vec4 blurred(vec2 uv, float r)
{
    if (r < 0.35)
        return texture(source, uv);
    float lod = max(0.0, log2(r * pixelRatio * 0.5));
    vec4 sum = vec4(0.0);
    float total = 0.0;
    for (int i = 0; i < 16; i++) {
        float f = sqrt((float(i) + 0.5) / 16.0), a = float(i) * 2.3999632;
        float weight = exp(-2.0 * f * f);
        sum += textureLod(source, uv + vec2(cos(a), sin(a)) * f * 1.6 * r / itemSize, lod) * weight;
        total += weight;
    }
    return sum / total;
}

void main()
{
    vec2 px = qt_TexCoord0 * itemSize;
    float shown = front < 0.0 ? 1.0 : smoothstep(0.0, 1.0, clamp((front - px.y) / frontSoft, 0.0, 1.0));
    float ends = (fadeEnds.x > 0.0 ? clamp(px.x / fadeEnds.x, 0.0, 1.0) : 1.0)
               * (fadeEnds.y > 0.0 ? clamp((itemSize.x - px.x) / fadeEnds.y, 0.0, 1.0) : 1.0);
    if (shown * ends <= 0.0) {
        fragColor = vec4(0.0);
        return;
    }
    fragColor = blurred(qt_TexCoord0, max(radius, (1.0 - shown) * frontBlur)) * shown * ends * qt_Opacity;
}
