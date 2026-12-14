// xumm sharp-bilinear: nearest-neighbour look at any scale, but the seams between
// source pixels are blended over one output pixel, so a 2.67x picture has no uneven
// fat/thin pixels and no blur. Single pass, RetroArch GLSL format (GLES2/3).
// The integer pre-scale uses the long sides, so it is the same whether RetroArch
// rotates the picture or not (portrait panel).

#if defined(VERTEX)
#if __VERSION__ >= 130
#define COMPAT_VARYING out
#define COMPAT_ATTRIBUTE in
#else
#define COMPAT_VARYING varying
#define COMPAT_ATTRIBUTE attribute
#endif
COMPAT_ATTRIBUTE vec4 VertexCoord;
COMPAT_ATTRIBUTE vec4 TexCoord;
COMPAT_VARYING vec4 TEX0;
uniform mat4 MVPMatrix;
void main()
{
    gl_Position = MVPMatrix * VertexCoord;
    TEX0.xy = TexCoord.xy;
}

#elif defined(FRAGMENT)
#ifdef GL_ES
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
#endif
#if __VERSION__ >= 130
#define COMPAT_VARYING in
#define COMPAT_TEXTURE texture
out vec4 FragColor;
#else
#define COMPAT_VARYING varying
#define FragColor gl_FragColor
#define COMPAT_TEXTURE texture2D
#endif
uniform vec2 OutputSize;
uniform vec2 TextureSize;
uniform vec2 InputSize;
uniform sampler2D Texture;
COMPAT_VARYING vec4 TEX0;

void main()
{
    vec2 texel = TEX0.xy * TextureSize;
    float s = max(floor(max(OutputSize.x, OutputSize.y) / max(InputSize.x, InputSize.y)), 1.0);
    vec2 base = floor(texel);
    vec2 d = fract(texel) - 0.5;
    float range = 0.5 - 0.5 / s;
    vec2 f = (d - clamp(d, -range, range)) * s + 0.5;
    FragColor = vec4(COMPAT_TEXTURE(Texture, (base + f) / TextureSize).rgb, 1.0);
}
#endif
