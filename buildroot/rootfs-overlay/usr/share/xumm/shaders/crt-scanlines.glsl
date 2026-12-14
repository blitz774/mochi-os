// Mochi CRT: the look of a TV from the 90s - each game line is drawn as a bright scanline
// that fades towards the dark gap between lines, plus a very soft red/green/blue column
// mask. Light enough for the Mali-G31. Single pass, RetroArch GLSL format (GLES2/3).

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
    // a little horizontal softness, like a TV beam; lines stay separate
    float x0 = floor(texel.x - 0.5) + 0.5, fx = texel.x - x0;
    float y = floor(texel.y) + 0.5;
    vec3 a = COMPAT_TEXTURE(Texture, vec2(x0, y) / TextureSize).rgb;
    vec3 b = COMPAT_TEXTURE(Texture, vec2(x0 + 1.0, y) / TextureSize).rgb;
    vec3 c = mix(a, b, smoothstep(0.25, 0.75, fx));
    float d = fract(texel.y) - 0.5;
    float scan = exp(-d * d * 9.0);                       // 1 in the middle of a line
    float m = mod(gl_FragCoord.x, 3.0);
    vec3 mask = m < 1.0 ? vec3(1.0, 0.88, 0.88) : m < 2.0 ? vec3(0.88, 1.0, 0.88) : vec3(0.88, 0.88, 1.0);
    FragColor = vec4(min(c * mix(0.50, 1.0, scan) * mask * 1.22, vec3(1.0)), 1.0);
}
#endif
