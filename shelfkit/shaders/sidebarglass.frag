#version 440
// A window's sidebar that lets some of what is behind the window through at its left, top and bottom edge, fading out
// inwards (Settings; metrics.settings.sidebarThrough). Left corners round.
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 itemSize;
    float radius;
    float through;
    float fade;
    vec4 color;
};

void main()
{
    vec2 p = qt_TexCoord0 * itemSize;
    float edge = min(p.x, min(p.y, itemSize.y - p.y));
    float y = min(p.y, itemSize.y - p.y);
    vec2 q = max(vec2(radius - p.x, radius - y), 0.0);
    float d = length(q) - radius;
    float shape = (p.x < radius && y < radius) ? 1.0 - smoothstep(-0.5, 0.5, d) : 1.0;
    float a = (1.0 - through * exp(-max(edge, 0.0) / fade)) * shape * color.a * qt_Opacity;
    fragColor = vec4(color.rgb * a, a);
}
