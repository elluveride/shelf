#version 140
// Shelf glass on-screen pass: final Kawase upsample + saturation (layer 1) + edge lens (layer 3) + SDF shape mask.
// Layers 2 (tint) and 4 (specular rim, edge darkening) are drawn client-side by ShelfKit Glass.qml.
uniform sampler2D texUnit;
uniform mat4 colorMatrix;
uniform float offset;
uniform vec2 halfpixel;
uniform vec4 box;            // center.xy, half-extents.zw (device px, background-rect space)
uniform vec4 cornerRadius;   // tl, tr, bl, br as KWin packs them
uniform float opacity;
uniform float lensBand;      // px from the edge where the lens acts
uniform float lensStrength;  // max inward displacement in px; 0 disables
uniform vec2 textureSize;    // background rect size in device px
uniform vec2 lift;           // black ink: brightness where lifting starts, brightness it never falls below; y 0 = off
uniform vec2 dim;            // white ink: brightness where dimming starts, brightness it never passes; y 0 = off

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

vec4 sampleBlur(vec2 uv)
{
    vec4 sum = texture(texUnit, uv + vec2(-halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, uv + vec2(-halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(0.0, halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, uv + vec2(halfpixel.x, halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(halfpixel.x * 2.0, 0.0) * offset);
    sum += texture(texUnit, uv + vec2(halfpixel.x, -halfpixel.y) * offset) * 2.0;
    sum += texture(texUnit, uv + vec2(0.0, -halfpixel.y * 2.0) * offset);
    sum += texture(texUnit, uv + vec2(-halfpixel.x, -halfpixel.y) * offset) * 2.0;
    return sum / 12.0;
}

void main(void)
{
    float f = sdfRoundedBox(vertex, box.xy, box.zw, cornerRadius);
    vec2 sampleUv = uv;

    if (lensStrength > 0.0) {
        float depth = -f; // distance inside the shape
        if (depth >= 0.0 && depth < lensBand) {
            // outward normal by central differences in vertex space (y down)
            vec2 g = vec2(sdfRoundedBox(vertex + vec2(0.5, 0.0), box.xy, box.zw, cornerRadius)
                              - sdfRoundedBox(vertex - vec2(0.5, 0.0), box.xy, box.zw, cornerRadius),
                          sdfRoundedBox(vertex + vec2(0.0, 0.5), box.xy, box.zw, cornerRadius)
                              - sdfRoundedBox(vertex - vec2(0.0, 0.5), box.xy, box.zw, cornerRadius));
            float len = length(g);
            if (len > 1e-4) {
                vec2 inward = -g / len;
                float t = 1.0 - depth / lensBand;
                float disp = lensStrength * t * t;
                // texture v is flipped relative to vertex y
                sampleUv += vec2(inward.x, -inward.y) * disp / textureSize;
            }
        }
    }

    vec4 glass = sampleBlur(sampleUv) * colorMatrix;
    if (dim.y > 0.0) {   // white labels: bright backdrops are dimmed, dark ones stay as they are
        glass.rgb = clamp(glass.rgb, 0.0, 1.0);
        float lum = dot(glass.rgb, vec3(0.2126, 0.7152, 0.0722));
        if (lum > dim.x)
            glass.rgb *= (dim.x + (dim.y - dim.x) * (1.0 - exp((dim.x - lum) / (dim.y - dim.x)))) / lum;
    }
    if (lift.y > 0.0) {  // black labels: the same upside down; a grey is added, since black times anything stays black
        glass.rgb = clamp(glass.rgb, 0.0, 1.0);
        float lum = dot(glass.rgb, vec3(0.2126, 0.7152, 0.0722));
        if (lum < lift.x)
            glass.rgb += lift.x - (lift.x - lift.y) * (1.0 - exp((lum - lift.x) / (lift.x - lift.y))) - lum;
    }
    fragColor = glass * opacity;
    float df = fwidth(f);
    fragColor *= 1.0 - clamp(0.5 + f / max(df, 1e-4), 0.0, 1.0);
}
