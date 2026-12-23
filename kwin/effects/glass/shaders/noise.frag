#version 140
// Shelf glass grain, masked to the same rounded box as onscreen_glass.frag.
uniform sampler2D texUnit;
uniform vec2 noiseTextureSize;
uniform vec4 box;            // center.xy, half-extents.zw (device px, background-rect space)
uniform vec4 cornerRadius;   // tl, tr, bl, br as KWin packs them
in vec2 uv;
in vec2 vertex;
out vec4 fragColor;

// from KWin src/opengl/sdf.glsl (GPL-2.0-or-later)
float sdfRoundedBox(vec2 position, vec2 center, vec2 extents, vec4 radius)
{
    vec2 p = position - center;
    float r = p.x > 0.0 ? (p.y < 0.0 ? radius.y : radius.w) : (p.y < 0.0 ? radius.x : radius.z);
    vec2 q = abs(p) - extents + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main(void)
{
    float f = sdfRoundedBox(vertex, box.xy, box.zw, cornerRadius);
    float mask = 1.0 - clamp(0.5 + f / max(fwidth(f), 1e-4), 0.0, 1.0);
    fragColor = vec4(texture(texUnit, gl_FragCoord.xy / noiseTextureSize).rrr * mask, 0);
}
