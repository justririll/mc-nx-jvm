// Host Mesa/OpenGL visual reference for the shared synthetic chunk scene. Renders offscreen with EGL
// (surfaceless/llvmpipe when LIBGL_ALWAYS_SOFTWARE=1) and writes a top-down PPM for comparison.
#define GL_GLEXT_PROTOTYPES 1
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include "../source/chunk_scene.h"

static const char *vsrc =
    "#version 330 core\n"
    "layout(location=0) in vec3 inPos;\n"
    "layout(location=1) in vec2 inUV;\n"
    "layout(location=2) in float inShade;\n"
    "out vec2 vUV; out float vShade;\n"
    "uniform mat4 mvp;\n"
    "void main(){ gl_Position = mvp * vec4(inPos,1.0); vUV=inUV; vShade=inShade; }\n";

static const char *fsrc =
    "#version 330 core\n"
    "in vec2 vUV; in float vShade;\n"
    "uniform sampler2D tex0;\n"
    "out vec4 outColor;\n"
    "void main(){ vec4 c=texture(tex0,vUV); if(c.a<0.5) discard; outColor=vec4(c.rgb*vShade,1.0); }\n";

static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "shader compile failed: %s\n", log);
        exit(1);
    }
    return s;
}

int main(int argc, char **argv) {
    const char *outpath = argc > 1 ? argv[1] : "mesa_reference.ppm";
    static SceneData scene;
    scene_build(&scene);
    if (scene.vertex_count > SCENE_MAX_VERTS || scene.index_count > SCENE_MAX_INDICES) {
        fprintf(stderr, "scene overflow\n");
        return 1;
    }

    EGLDisplay dpy = EGL_NO_DISPLAY;
    PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (get_platform) dpy = get_platform(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (dpy == EGL_NO_DISPLAY) dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, NULL, NULL)) {
        fprintf(stderr, "eglInitialize failed %#x\n", eglGetError());
        return 1;
    }
    EGLint cfg_attrs[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
                           EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
                           EGL_DEPTH_SIZE, 24, EGL_NONE };
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(dpy, cfg_attrs, &cfg, 1, &n) || !n) {
        fprintf(stderr, "eglChooseConfig failed %#x\n", eglGetError());
        return 1;
    }
    EGLint pb_attrs[] = { EGL_WIDTH, SCENE_W, EGL_HEIGHT, SCENE_H, EGL_NONE };
    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pb_attrs);
    if (surf == EGL_NO_SURFACE) { fprintf(stderr, "eglCreatePbufferSurface failed %#x\n", eglGetError()); return 1; }
    eglBindAPI(EGL_OPENGL_API);
    EGLint ctx_attrs[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
                           EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attrs);
    if (ctx == EGL_NO_CONTEXT) { fprintf(stderr, "eglCreateContext failed %#x\n", eglGetError()); return 1; }
    if (!eglMakeCurrent(dpy, surf, surf, ctx)) { fprintf(stderr, "eglMakeCurrent failed %#x\n", eglGetError()); return 1; }
    printf("mesa_reference: GL_RENDERER=%s GL_VERSION=%s\n", (const char *)glGetString(GL_RENDERER),
           (const char *)glGetString(GL_VERSION));

    GLuint vs = compile(GL_VERTEX_SHADER, vsrc);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsrc);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs); glAttachShader(prog, fs); glLinkProgram(prog);
    GLint linked = 0; glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) { char log[2048]; glGetProgramInfoLog(prog, sizeof log, NULL, log); fprintf(stderr, "link failed: %s\n", log); return 1; }

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SCENE_ATLAS_SIZE, SCENE_ATLAS_SIZE, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, scene.atlas);

    GLuint vao = 0, vbo = 0, ebo = 0;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(scene.vertex_count * sizeof(SceneVertex)), scene.verts, GL_STATIC_DRAW);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(scene.index_count * sizeof(uint16_t)), scene.indices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SceneVertex), (void *)offsetof(SceneVertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(SceneVertex), (void *)offsetof(SceneVertex, uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(SceneVertex), (void *)offsetof(SceneVertex, shade));

    glViewport(0, 0, SCENE_W, SCENE_H);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glUseProgram(prog);
    glUniformMatrix4fv(glGetUniformLocation(prog, "mvp"), 1, GL_FALSE, scene.mvp);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(glGetUniformLocation(prog, "tex0"), 0);
    glClearColor(0.42f, 0.62f, 0.86f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDrawElements(GL_TRIANGLES, scene.index_count, GL_UNSIGNED_SHORT, 0);
    glFinish();
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) { fprintf(stderr, "GL error %#x\n", err); return 1; }

    unsigned char *rgba = malloc((size_t)SCENE_W * SCENE_H * 4);
    if (!rgba) return 1;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, SCENE_W, SCENE_H, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    unsigned long non_bg = 0, greenish = 0;
    const unsigned char bg_r = (unsigned char)(0.42f * 255.0f + 0.5f);
    const unsigned char bg_g = (unsigned char)(0.62f * 255.0f + 0.5f);
    const unsigned char bg_b = (unsigned char)(0.86f * 255.0f + 0.5f);
    for (int i = 0; i < SCENE_W * SCENE_H; i++) {
        const unsigned char *p = &rgba[i * 4];
        int bg = abs((int)p[0] - bg_r) <= 1 && abs((int)p[1] - bg_g) <= 1 && abs((int)p[2] - bg_b) <= 1;
        if (!bg) non_bg++;
        if (p[1] > p[0] + 15 && p[1] > p[2] + 10) greenish++;
    }
    FILE *f = fopen(outpath, "wb");
    if (!f) { perror(outpath); return 1; }
    fprintf(f, "P6\n%d %d\n255\n", SCENE_W, SCENE_H);
    for (int y = SCENE_H - 1; y >= 0; y--) {
        for (int x = 0; x < SCENE_W; x++) {
            const unsigned char *p = &rgba[(y * SCENE_W + x) * 4];
            fwrite(p, 1, 3, f);
        }
    }
    if (fclose(f) != 0) { perror("fclose"); return 1; }
    printf("mesa_reference: scene=%d verts %d indices, non_background=%lu greenish=%lu, wrote %s\n",
           scene.vertex_count, scene.index_count, non_bg, greenish, outpath);

    free(rgba);
    glDeleteBuffers(1, &vbo); glDeleteBuffers(1, &ebo); glDeleteVertexArrays(1, &vao);
    glDeleteTextures(1, &tex); glDeleteProgram(prog); glDeleteShader(vs); glDeleteShader(fs);
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(dpy, ctx); eglDestroySurface(dpy, surf); eglTerminate(dpy);
    return 0;
}
