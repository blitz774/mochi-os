// Mochi LCD grid: the look of a handheld's screen - every game pixel is a little square
// with a thin darker gap around it, as on a Game Boy Advance or Game Gear LCD. The gap is
// about one panel pixel wide at any scale. Single pass, RetroArch GLSL format (GLES2/3).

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
    vec3 c = COMPAT_TEXTURE(Texture, (floor(texel) + 0.5) / TextureSize).rgb;
    vec2 f = fract(texel);
    // one output pixel, measured in game pixels
    vec2 px = InputSize / max(OutputSize, vec2(1.0));
    vec2 edge = smoothstep(vec2(0.0), px, f) * smoothstep(vec2(0.0), px, 1.0 - f);
    float grid = mix(0.70, 1.0, edge.x * edge.y);
    FragColor = vec4(min(c * grid * 1.08, vec3(1.0)), 1.0);
}
#endif
