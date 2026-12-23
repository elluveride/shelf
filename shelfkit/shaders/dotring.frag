#version 440
// The assistant's working indicator: seven white dots of different size with a soft glow, turning. `open` 0 = one dot
// (they start out as one and spread into the ring).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float side;       // item size, px
    float ring;       // radius of the circle the dots sit on
    float dotMin;     // dot radii
    float dotMax;
    float open;
    float phase;      // 0..1, one turn
};

void main()
{
    vec2 p = (qt_TexCoord0 - 0.5) * side;
    float solid = 0.0, glow = 0.0;
    for (int i = 0; i < 7; i++) {
        float a = 6.2831853 * float(i) / 7.0;
        float size = mix(dotMin, dotMax, pow(0.5 + 0.5 * cos(a), 1.5));
        size = mix(dotMax, size, open);
        float t = a + 6.2831853 * phase;
        float d = length(p - vec2(cos(t), sin(t)) * ring * open) - size;
        solid = max(solid, clamp(0.5 - d, 0.0, 1.0));
        glow += exp(-max(d, 0.0) * 0.45) * 0.28 * size / dotMax * mix(1.0 / 7.0, 1.0, open);
    }
    float a = max(solid, min(glow, 0.5));
    fragColor = vec4(a * qt_Opacity);
}
