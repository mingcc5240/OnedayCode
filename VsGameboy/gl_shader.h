#ifndef GL_SHADER_H
#define GL_SHADER_H

#include <SDL.h>
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>
#include <stdio.h>
#include <stdbool.h>

typedef enum {
    FILTER_NEAREST = 0,
    FILTER_SHARP_BILINEAR,
    FILTER_LCD_GRID,
    FILTER_XBR,
    FILTER_COUNT
} FilterMode;

static const char* FILTER_NAMES[FILTER_COUNT] = {
    "Nearest",
    "SharpBilinear",
    "LCD-Grid",
    "xBR"
};

// OpenGL 2.0 Shader Function Pointers
static PFNGLCREATESHADERPROC        p_glCreateShader = NULL;
static PFNGLSHADERSOURCEPROC        p_glShaderSource = NULL;
static PFNGLCOMPILESHADERPROC       p_glCompileShader = NULL;
static PFNGLGETSHADERIVPROC         p_glGetShaderiv = NULL;
static PFNGLGETSHADERINFOLOGPROC    p_glGetShaderInfoLog = NULL;
static PFNGLCREATEPROGRAMPROC       p_glCreateProgram = NULL;
static PFNGLATTACHSHADERPROC        p_glAttachShader = NULL;
static PFNGLLINKPROGRAMPROC         p_glLinkProgram = NULL;
static PFNGLGETPROGRAMIVPROC        p_glGetProgramiv = NULL;
static PFNGLUSEPROGRAMPROC          p_glUseProgram = NULL;
static PFNGLGETUNIFORMLOCATIONPROC  p_glGetUniformLocation = NULL;
static PFNGLUNIFORM1IPROC           p_glUniform1i = NULL;
static PFNGLUNIFORM2FPROC           p_glUniform2f = NULL;
static PFNGLDELETESHADERPROC        p_glDeleteShader = NULL;
static PFNGLDELETEPROGRAMPROC       p_glDeleteProgram = NULL;

static bool gl_load_shader_funcs(void) {
    p_glCreateShader = (PFNGLCREATESHADERPROC)SDL_GL_GetProcAddress("glCreateShader");
    p_glShaderSource = (PFNGLSHADERSOURCEPROC)SDL_GL_GetProcAddress("glShaderSource");
    p_glCompileShader = (PFNGLCOMPILESHADERPROC)SDL_GL_GetProcAddress("glCompileShader");
    p_glGetShaderiv = (PFNGLGETSHADERIVPROC)SDL_GL_GetProcAddress("glGetShaderiv");
    p_glGetShaderInfoLog = (PFNGLGETSHADERINFOLOGPROC)SDL_GL_GetProcAddress("glGetShaderInfoLog");
    p_glCreateProgram = (PFNGLCREATEPROGRAMPROC)SDL_GL_GetProcAddress("glCreateProgram");
    p_glAttachShader = (PFNGLATTACHSHADERPROC)SDL_GL_GetProcAddress("glAttachShader");
    p_glLinkProgram = (PFNGLLINKPROGRAMPROC)SDL_GL_GetProcAddress("glLinkProgram");
    p_glGetProgramiv = (PFNGLGETPROGRAMIVPROC)SDL_GL_GetProcAddress("glGetProgramiv");
    p_glUseProgram = (PFNGLUSEPROGRAMPROC)SDL_GL_GetProcAddress("glUseProgram");
    p_glGetUniformLocation = (PFNGLGETUNIFORMLOCATIONPROC)SDL_GL_GetProcAddress("glGetUniformLocation");
    p_glUniform1i = (PFNGLUNIFORM1IPROC)SDL_GL_GetProcAddress("glUniform1i");
    p_glUniform2f = (PFNGLUNIFORM2FPROC)SDL_GL_GetProcAddress("glUniform2f");
    p_glDeleteShader = (PFNGLDELETESHADERPROC)SDL_GL_GetProcAddress("glDeleteShader");
    p_glDeleteProgram = (PFNGLDELETEPROGRAMPROC)SDL_GL_GetProcAddress("glDeleteProgram");
    return (p_glCreateShader && p_glCreateProgram && p_glUseProgram);
}

// Common Vertex Shader
static const char* COMMON_VERT_SRC =
"#version 120\n"
"varying vec2 v_uv;\n"
"void main() {\n"
"    v_uv = gl_MultiTexCoord0.xy;\n"
"    gl_Position = gl_Vertex;\n"
"}\n";

// 1) Sharp Bilinear Fragment Shader (requires GL_LINEAR)
static const char* SHARP_BILINEAR_FRAG_SRC =
"#version 120\n"
"uniform sampler2D u_tex;\n"
"uniform vec2 u_texSize;\n"
"uniform vec2 u_outSize;\n"
"varying vec2 v_uv;\n"
"void main() {\n"
"    vec2 scale = max(floor(u_outSize / u_texSize), vec2(1.0));\n"
"    vec2 pixel = v_uv * u_texSize - 0.5;\n"
"    vec2 f = fract(pixel);\n"
"    vec2 i = floor(pixel);\n"
"    f = clamp((f - 0.5) * scale + 0.5, 0.0, 1.0);\n"
"    vec2 uv = (i + f + 0.5) / u_texSize;\n"
"    gl_FragColor = texture2D(u_tex, uv);\n"
"}\n";

// 2) LCD Grid Fragment Shader (dot-matrix look, crisp text)
static const char* LCD_GRID_FRAG_SRC =
"#version 120\n"
"uniform sampler2D u_tex;\n"
"uniform vec2 u_texSize;\n"
"varying vec2 v_uv;\n"
"void main() {\n"
"    vec2 pos = v_uv * u_texSize;\n"
"    vec2 fp = fract(pos);\n"
"    vec3 col = texture2D(u_tex, (floor(pos) + 0.5) / u_texSize).rgb;\n"
"    float gx = smoothstep(0.0, 0.12, fp.x) * smoothstep(1.0, 0.88, fp.x);\n"
"    float gy = smoothstep(0.0, 0.12, fp.y) * smoothstep(1.0, 0.88, fp.y);\n"
"    float grid = mix(0.75, 1.0, gx * gy);\n"
"    gl_FragColor = vec4(col * grid, 1.0);\n"
"}\n";

// 3) Hard-edge xBR Fragment Shader (sharper text edges)
static const char* XBR_FRAG_SRC =
"#version 120\n"
"uniform sampler2D u_tex;\n"
"uniform vec2 u_texSize;\n"
"varying vec2 v_uv;\n"
"\n"
"float df(vec3 A, vec3 B) {\n"
"    vec3 d = A - B;\n"
"    float y = abs(dot(d, vec3( 0.299,  0.587,  0.114))) * 48.0;\n"
"    float u = abs(dot(d, vec3(-0.169, -0.331,  0.500))) * 7.0;\n"
"    float v = abs(dot(d, vec3( 0.500, -0.419, -0.081))) * 6.0;\n"
"    return y + u + v;\n"
"}\n"
"\n"
"vec3 samplePx(vec2 base, float dx, float dy, vec2 px) {\n"
"    return texture2D(u_tex, base + vec2(dx, dy) * px).rgb;\n"
"}\n"
"\n"
"void main() {\n"
"    vec2 px = 1.0 / u_texSize;\n"
"    vec2 pos = v_uv * u_texSize;\n"
"    vec2 fp = fract(pos);\n"
"    vec2 base = (floor(pos) + 0.5) * px;\n"
"\n"
"    vec3 B1 = samplePx(base,  0.0, -2.0, px);\n"
"    vec3 A  = samplePx(base, -1.0, -1.0, px);\n"
"    vec3 B  = samplePx(base,  0.0, -1.0, px);\n"
"    vec3 C  = samplePx(base,  1.0, -1.0, px);\n"
"    vec3 D0 = samplePx(base, -2.0,  0.0, px);\n"
"    vec3 D  = samplePx(base, -1.0,  0.0, px);\n"
"    vec3 E  = samplePx(base,  0.0,  0.0, px);\n"
"    vec3 F  = samplePx(base,  1.0,  0.0, px);\n"
"    vec3 F4 = samplePx(base,  2.0,  0.0, px);\n"
"    vec3 G  = samplePx(base, -1.0,  1.0, px);\n"
"    vec3 H  = samplePx(base,  0.0,  1.0, px);\n"
"    vec3 I  = samplePx(base,  1.0,  1.0, px);\n"
"    vec3 H5 = samplePx(base,  0.0,  2.0, px);\n"
"    vec3 A0 = samplePx(base, -2.0, -1.0, px);\n"
"    vec3 A1 = samplePx(base, -1.0, -2.0, px);\n"
"    vec3 C1 = samplePx(base,  1.0, -2.0, px);\n"
"    vec3 C4 = samplePx(base,  2.0, -1.0, px);\n"
"    vec3 G0 = samplePx(base, -2.0,  1.0, px);\n"
"    vec3 G5 = samplePx(base, -1.0,  2.0, px);\n"
"    vec3 I4 = samplePx(base,  2.0,  1.0, px);\n"
"    vec3 I5 = samplePx(base,  1.0,  2.0, px);\n"
"\n"
"    vec3 res = E;\n"
"\n"
"    if (fp.x >= 0.5 && fp.y >= 0.5) {\n"
"        float e = df(E, C) + df(E, G) + df(I, H5) + df(I, F4) + 4.0 * df(H, F);\n"
"        float i = df(H, D) + df(H, I5) + df(F, I4) + df(F, B)  + 4.0 * df(E, I);\n"
"        if (e < i) {\n"
"            vec3 p = (df(E, F) <= df(E, H)) ? F : H;\n"
"            res = mix(E, p, step(1.5, fp.x + fp.y));\n"
"        }\n"
"    } else if (fp.x < 0.5 && fp.y >= 0.5) {\n"
"        float e = df(E, A) + df(E, I) + df(G, H5) + df(G, D0) + 4.0 * df(H, D);\n"
"        float i = df(H, F) + df(H, G5) + df(D, G0) + df(D, B)  + 4.0 * df(E, G);\n"
"        if (e < i) {\n"
"            vec3 p = (df(E, D) <= df(E, H)) ? D : H;\n"
"            res = mix(E, p, step(1.5, (1.0 - fp.x) + fp.y));\n"
"        }\n"
"    } else if (fp.x >= 0.5 && fp.y < 0.5) {\n"
"        float e = df(E, I) + df(E, A) + df(C, B1) + df(C, F4) + 4.0 * df(B, F);\n"
"        float i = df(B, D) + df(B, C1) + df(F, C4) + df(F, H)  + 4.0 * df(E, C);\n"
"        if (e < i) {\n"
"            vec3 p = (df(E, F) <= df(E, B)) ? F : B;\n"
"            res = mix(E, p, step(1.5, fp.x + (1.0 - fp.y)));\n"
"        }\n"
"    } else {\n"
"        float e = df(E, G) + df(E, C) + df(A, B1) + df(A, D0) + 4.0 * df(B, D);\n"
"        float i = df(B, F) + df(B, A1) + df(D, A0) + df(D, H)  + 4.0 * df(E, A);\n"
"        if (e < i) {\n"
"            vec3 p = (df(E, D) <= df(E, B)) ? D : B;\n"
"            res = mix(E, p, step(1.5, (1.0 - fp.x) + (1.0 - fp.y)));\n"
"        }\n"
"    }\n"
"\n"
"    gl_FragColor = vec4(res, 1.0);\n"
"}\n";

typedef struct {
    GLuint prog[FILTER_COUNT];
    GLint loc_tex[FILTER_COUNT];
    GLint loc_tex_size[FILTER_COUNT];
    GLint loc_out_size[FILTER_COUNT];
    FilterMode mode;
} GLFilterSet;

static GLuint compile_shader(GLenum type, const char* src) {
    GLuint s = p_glCreateShader(type);
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    GLint ok = 0;
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        p_glGetShaderInfoLog(s, sizeof(log), NULL, log);
        fprintf(stderr, "GLSL Compile Error:\n%s\n", log);
        p_glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint build_program(const char* frag_src) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, COMMON_VERT_SRC);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, frag_src);
    if (!vs || !fs) return 0;

    GLuint prog = p_glCreateProgram();
    p_glAttachShader(prog, vs);
    p_glAttachShader(prog, fs);
    p_glLinkProgram(prog);
    p_glDeleteShader(vs);
    p_glDeleteShader(fs);

    GLint ok = 0;
    p_glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        p_glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

static void gl_init_filters(GLFilterSet* fs) {
    for (int i = 0; i < FILTER_COUNT; i++) {
        fs->prog[i] = 0;
        fs->loc_tex[i] = -1;
        fs->loc_tex_size[i] = -1;
        fs->loc_out_size[i] = -1;
    }
    fs->mode = FILTER_LCD_GRID; // 기본값: 글자가 가장 뚜렷한 LCD Grid

    if (!gl_load_shader_funcs()) {
        fs->mode = FILTER_NEAREST;
        return;
    }

    fs->prog[FILTER_SHARP_BILINEAR] = build_program(SHARP_BILINEAR_FRAG_SRC);
    fs->prog[FILTER_LCD_GRID] = build_program(LCD_GRID_FRAG_SRC);
    fs->prog[FILTER_XBR] = build_program(XBR_FRAG_SRC);

    for (int i = 1; i < FILTER_COUNT; i++) {
        if (fs->prog[i]) {
            fs->loc_tex[i] = p_glGetUniformLocation(fs->prog[i], "u_tex");
            fs->loc_tex_size[i] = p_glGetUniformLocation(fs->prog[i], "u_texSize");
            fs->loc_out_size[i] = p_glGetUniformLocation(fs->prog[i], "u_outSize");
        }
    }
}

static void gl_apply_filter(const GLFilterSet* fs, int tex_w, int tex_h, int win_w, int win_h) {
    GLenum tex_filter = (fs->mode == FILTER_SHARP_BILINEAR) ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, tex_filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, tex_filter);

    GLuint p = fs->prog[fs->mode];
    if (p && p_glUseProgram) {
        p_glUseProgram(p);
        if (fs->loc_tex[fs->mode] >= 0)      p_glUniform1i(fs->loc_tex[fs->mode], 0);
        if (fs->loc_tex_size[fs->mode] >= 0) p_glUniform2f(fs->loc_tex_size[fs->mode], (float)tex_w, (float)tex_h);
        if (fs->loc_out_size[fs->mode] >= 0) p_glUniform2f(fs->loc_out_size[fs->mode], (float)win_w, (float)win_h);
    }
    else if (p_glUseProgram) {
        p_glUseProgram(0);
    }
}

static void gl_destroy_filters(GLFilterSet* fs) {
    if (!p_glDeleteProgram) return;
    for (int i = 1; i < FILTER_COUNT; i++) {
        if (fs->prog[i]) {
            p_glDeleteProgram(fs->prog[i]);
            fs->prog[i] = 0;
        }
    }
}

#endif