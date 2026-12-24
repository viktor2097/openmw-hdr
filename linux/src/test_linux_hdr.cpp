#include <GL/gl.h>
#include <GL/glx.h>
#include <X11/Xlib.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_RGBA8 0x8058
#define GL_RGBA16F 0x881A
#define GL_TEXTURE_INTERNAL_FORMAT 0x1003
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#endif

static void* Proc(const char* n)
{
    return reinterpret_cast<void*>(glXGetProcAddress(reinterpret_cast<const GLubyte*>(n)));
}

int main()
{
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy)
    {
        std::fprintf(stderr, "No X11 DISPLAY available.\n");
        return 1;
    }

    int attribs[] = { GLX_RGBA, GLX_DOUBLEBUFFER, GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, None };
    XVisualInfo* vi = glXChooseVisual(dpy, DefaultScreen(dpy), attribs);
    if (!vi)
    {
        std::fprintf(stderr, "glXChooseVisual failed.\n");
        return 1;
    }

    Window root = RootWindow(dpy, vi->screen);
    XSetWindowAttributes swa{};
    swa.colormap = XCreateColormap(dpy, root, vi->visual, AllocNone);
    Window win = XCreateWindow(dpy, root, 0, 0, 640, 360, 0, vi->depth, InputOutput, vi->visual, CWColormap, &swa);
    XMapWindow(dpy, win);
    XFlush(dpy);

    GLXContext ctx = glXCreateContext(dpy, vi, nullptr, GL_TRUE);
    if (!ctx || !glXMakeCurrent(dpy, win, ctx))
    {
        std::fprintf(stderr, "glXMakeCurrent failed.\n");
        return 1;
    }

    auto glGenFramebuffers = reinterpret_cast<void(*)(GLsizei, GLuint*)>(Proc("glGenFramebuffers"));
    auto glBindFramebuffer = reinterpret_cast<void(*)(GLenum, GLuint)>(Proc("glBindFramebuffer"));
    auto glFramebufferTexture2D = reinterpret_cast<void(*)(GLenum, GLenum, GLenum, GLuint, GLint)>(Proc("glFramebufferTexture2D"));
    auto glCreateShader = reinterpret_cast<GLuint(*)(GLenum)>(Proc("glCreateShader"));
    auto glShaderSource = reinterpret_cast<void(*)(GLuint, GLsizei, const char* const*, const GLint*)>(Proc("glShaderSource"));
    auto glCompileShader = reinterpret_cast<void(*)(GLuint)>(Proc("glCompileShader"));
    auto glGetShaderiv = reinterpret_cast<void(*)(GLuint, GLenum, GLint*)>(Proc("glGetShaderiv"));
    auto glCreateProgram = reinterpret_cast<GLuint(*)()>(Proc("glCreateProgram"));
    auto glAttachShader = reinterpret_cast<void(*)(GLuint, GLuint)>(Proc("glAttachShader"));
    auto glLinkProgram = reinterpret_cast<void(*)(GLuint)>(Proc("glLinkProgram"));
    auto glUseProgram = reinterpret_cast<void(*)(GLuint)>(Proc("glUseProgram"));

    // 1. Verify full-screen RGBA8 -> RGBA16F upgrade
    GLuint tex = 0, fbo = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 640, 360, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    GLint internalFmt = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &internalFmt);
    std::printf("Scene texture internal format: 0x%X (expected GL_RGBA16F=0x881A)\n", internalFmt);

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);

    // 2. Compile a true_hdr-style shader with OPENMW_TRUE_HDR_OUTPUT_PASS + uHdrEmissiveBoost
    const char* vsSrc =
        "#version 130\n"
        "void main() {\n"
        "  vec2 p = vec2((gl_VertexID == 2) ? 3.0 : -1.0, (gl_VertexID == 1) ? 3.0 : -1.0);\n"
        "  gl_Position = vec4(p, 0.0, 1.0);\n"
        "}\n";
    const char* fsSrc =
        "#version 130\n"
        "uniform bool uHdrEmissiveBoost;\n"
        "out vec4 outCol;\n"
        "void main() {\n"
        "  const float OPENMW_TRUE_HDR_OUTPUT_PASS = 1.0;\n"
        "  vec3 scRgb = vec3(5.0, 2.5, 0.5) * OPENMW_TRUE_HDR_OUTPUT_PASS * mix(1.0, 1.000001, float(uHdrEmissiveBoost));\n"
        "  outCol = vec4(scRgb, 200.0);\n"
        "}\n";

    auto compile = [&](GLenum type, const char* s) {
        GLuint sh = glCreateShader(type);
        glShaderSource(sh, 1, &s, nullptr);
        glCompileShader(sh);
        GLint ok = 0;
        glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) std::fprintf(stderr, "Shader compile failed (type=0x%X)\n", type);
        return sh;
    };
    GLuint vs = compile(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fsSrc);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    for (int f = 0; f < 5; ++f)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, 640, 360);
        glUseProgram(prog);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glXSwapBuffers(dpy, win);
    }

    std::printf("Completed 5 frames, glGetError=0x%X\n", glGetError());
    glXMakeCurrent(dpy, None, nullptr);
    glXDestroyContext(dpy, ctx);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    return (internalFmt == GL_RGBA16F) ? 0 : 2;
}
