// Realistic SDL2 regression & smoke test for libopenmw_true_hdr.so.
// Exercises:
//  - C1/C2: Real SDL2 dynamic GL loading + SDL_GL_SetSwapInterval
//  - C3:    Mid-render resizes & swapInterval toggles across 60 frames
//  - B1:    Closing visible window pushes SDL_QUIT (even with hidden GL window)
//  - B2:    Allocating RGBA8 texture immediately after resize BEFORE swap still upgrades to RGBA16F
//  - M4:    GL_DRAW_FRAMEBUFFER_BINDING == 0, glDrawBuffer/glReadBuffer(GL_BACK) no GL error
#include <SDL2/SDL.h>
#include <GL/gl.h>
#include <cstdio>
#include <cstdlib>

#ifndef GL_DRAW_FRAMEBUFFER_BINDING
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_TEXTURE_INTERNAL_FORMAT
#define GL_TEXTURE_INTERNAL_FORMAT 0x1003
#endif

int main()
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
    {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_Window* win = SDL_CreateWindow(
        "test_linux_hdr",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
        640, 360,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    if (!win)
    {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    if ((SDL_GetWindowFlags(win) & SDL_WINDOW_OPENGL) == 0)
    {
        std::fprintf(stderr, "FAIL: SDL_GetWindowFlags lost SDL_WINDOW_OPENGL\n");
        return 2;
    }

    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx)
    {
        std::fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    if (SDL_GL_MakeCurrent(win, ctx) != 0)
    {
        std::fprintf(stderr, "SDL_GL_MakeCurrent failed: %s\n", SDL_GetError());
        return 1;
    }

    // Exercises C2
    SDL_GL_SetSwapInterval(1);

    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    if (dw < 64 || dh < 64)
    {
        std::fprintf(stderr, "FAIL: SDL_GL_GetDrawableSize returned %dx%d\n", dw, dh);
        return 3;
    }

    // Exercises M4
    glGetError();
    GLint drawFbo = -1;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFbo);
    if (drawFbo != 0)
    {
        std::fprintf(stderr, "FAIL: GL_DRAW_FRAMEBUFFER_BINDING leaked non-zero FBO (%d)\n", drawFbo);
        return 4;
    }
    glDrawBuffer(GL_BACK);
    glReadBuffer(GL_BACK);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR)
    {
        std::fprintf(stderr, "FAIL: glDrawBuffer/glReadBuffer(GL_BACK) raised GL error 0x%x\n", err);
        return 5;
    }

    const bool expectHdrActive =
        (std::getenv("OPENMW_HDR_EXPECT_ACTIVE") != nullptr && std::getenv("OPENMW_HDR_EXPECT_ACTIVE")[0] == '1');

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, dw, dh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    // Render 60 frames with mid-render resizes, allocating new-size texture BEFORE swap (B2 regression test!).
    const int sizes[][2] = { { 640, 360 }, { 800, 450 }, { 512, 320 }, { 720, 400 } };
    for (int f = 0; f < 60; ++f)
    {
        if (f == 15 || f == 30 || f == 45)
        {
            const int idx = f / 15;
            SDL_SetWindowSize(win, sizes[idx][0], sizes[idx][1]);
            SDL_PumpEvents();
            // B2 check: allocate new-size RGBA8 texture BEFORE SwapWindow!
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, sizes[idx][0], sizes[idx][1], 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            if (expectHdrActive)
            {
                GLint internalFmt = 0;
                glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &internalFmt);
                if (internalFmt != GL_RGBA16F)
                {
                    std::fprintf(stderr, "FAIL (B2): Post-resize texture (%dx%d) stayed 0x%x instead of GL_RGBA16F!\n",
                        sizes[idx][0], sizes[idx][1], internalFmt);
                    return 6;
                }
            }
        }
        if (f == 25) SDL_GL_SetSwapInterval(0);
        if (f == 40) SDL_GL_SetSwapInterval(1);

        glClearColor(0.2f + 0.01f * (f % 20), 0.1f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        SDL_GL_SwapWindow(win);
    }

    // B1 regression test: verify SDL_WINDOWEVENT_CLOSE on visible window produces SDL_QUIT!
    if (expectHdrActive)
    {
        SDL_Event closeEv{};
        closeEv.type = SDL_WINDOWEVENT;
        closeEv.window.windowID = SDL_GetWindowID(win);
        closeEv.window.event = SDL_WINDOWEVENT_CLOSE;
        SDL_PushEvent(&closeEv);

        bool sawQuit = false;
        SDL_Event ev{};
        while (SDL_PollEvent(&ev))
        {
            if (ev.type == SDL_QUIT)
                sawQuit = true;
        }
        if (!sawQuit)
        {
            std::fprintf(stderr, "FAIL (B1): Closing visible window did not produce SDL_QUIT!\n");
            return 7;
        }
    }

    glDeleteTextures(1, &tex);
    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    std::printf("SDL2 test_linux_hdr completed all regression checks cleanly!\n");
    return 0;
}
