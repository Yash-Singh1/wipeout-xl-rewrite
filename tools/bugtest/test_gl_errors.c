/* OpenGL keeps an error until it is asked for. One that an earlier call left (a window without pixels, an overlay in
   the swap) must not fail the valid allocation, upload or readback after it: v0.0.9 stopped at the next menu's first
   upload (issue 24). A failure of the operation's own must still be found, and a fatal one say what to report. The
   real device runs here over entry points that keep errors as a driver does; no GPU is needed. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static GLenum pending, allocationError, uploadError, readError;
static int polls, lost; /* lost: a context that is gone reports errors without end */

static void Raise(GLenum error)
{
    if (error && !pending) {
        pending = error;
    }
}
static GLenum TestGetError(void)
{
    GLenum error = pending;

    polls++;
    if (!lost) {
        pending = GL_NO_ERROR;
    }
    return error;
}
static void TestReadPixels(void *pixels, int w, int h)
{
    Raise(readError);
    if (!readError) {
        memset(pixels, 77, (size_t)w * h * 4);
    }
}

static void APIENTRY Nothing(void) {}
static GLuint APIENTRY Created(void) { return 1; }
static void APIENTRY Status(GLuint id, GLenum what, GLint *value) { *value = 1; }
static void APIENTRY Allocate3D(void) { Raise(allocationError); }
static void APIENTRY Upload3D(void) { Raise(uploadError); }
static SDL_FunctionPointer Entry(const char *name)
{
    return !strcmp(name, "glCreateShader") || !strcmp(name, "glCreateProgram") ? (SDL_FunctionPointer)Created :
           !strcmp(name, "glGetShaderiv") || !strcmp(name, "glGetProgramiv")   ? (SDL_FunctionPointer)Status :
           !strcmp(name, "glTexImage3D")                                       ? (SDL_FunctionPointer)Allocate3D :
           !strcmp(name, "glTexSubImage3D")                                    ? (SDL_FunctionPointer)Upload3D :
                                                                                 (SDL_FunctionPointer)Nothing;
}

#define SDL_GL_GetProcAddress Entry
#define glGetError TestGetError
#define glGetString(what) (const GLubyte *)((what) == GL_VERSION ? "3.3.0 test driver" : "test card")
#define glGetIntegerv(what, value) (*(value) = 16384)
#define glGenTextures(n, names) (*(names) = 1)
#define glTexImage2D(...) Raise(allocationError)
#define glTexSubImage2D(...) Raise(uploadError)
#define glReadPixels(x, y, w, h, format, type, pixels) TestReadPixels(pixels, w, h)
#define glBindTexture(...) ((void)0)
#define glClear(...) ((void)0)
#define glClearColor(...) ((void)0)
#define glColorMask(...) ((void)0)
#define glDeleteTextures(...) ((void)0)
#define glDepthFunc(...) ((void)0)
#define glDepthMask(...) ((void)0)
#define glDisable(...) ((void)0)
#define glDrawArrays(...) ((void)0)
#define glDrawElements(...) ((void)0)
#define glEnable(...) ((void)0)
#define glFinish() ((void)0)
#define glFlush() ((void)0)
#define glPixelStorei(...) ((void)0)
#define glReadBuffer(...) ((void)0)
#define glScissor(...) ((void)0)
#define glTexParameteri(...) ((void)0)
#define glViewport(...) ((void)0)
/* (both files name their state Image, Buffer, ...) */
#define Image GlImageOf
#define Buffer GlNewBuffer
#define Target GlBindTarget
#include "../../platform/render/device_gl.c"
#undef Image
#undef Buffer
#undef Target
#include "../../platform/render/state.c"

static char lines[4096];
static void SDLCALL Log(void *user, int category, SDL_LogPriority priority, const char *message)
{
    SDL_strlcat(lines, message, sizeof(lines));
    SDL_strlcat(lines, "\n", sizeof(lines));
    fprintf(stderr, "%s\n", message);
}

static uint8_t texels[8 * 8 * 4], got[8 * 8 * 4];

static void Allocate(void)
{
    RgTexImage2D(RG_TEXTURE_2D, 0, RG_RGBA8, 640, 256, 0, RG_RGBA, RG_UNSIGNED_BYTE, NULL);
}
static void Send(void)
{
    RgTexSubImage2D(RG_TEXTURE_2D, 0, 0, 0, 8, 8, RG_RGBA, RG_UNSIGNED_BYTE, texels);
}
static void Read8(void)
{
    memset(got, 1, sizeof(got));
    RgReadPixels(0, 0, 8, 8, RG_RGBA, RG_UNSIGNED_BYTE, got);
}

/* An allocation of this error's: the game stops, and its last words are what a player can send. */
static void Fatally(GLenum error, int gone, const char *code)
{
    int status, ends[2];
    char said[4096] = "";
    pid_t child;

    assert(!pipe(ends));
    child = fork();
    assert(child >= 0);
    if (!child) {
        dup2(ends[1], 2);
        allocationError = error;
        lost = gone;
        Allocate();
        _exit(0);
    }
    close(ends[1]);
    for (size_t n = 0; n < sizeof(said) - 1;) {
        ssize_t more = read(ends[0], said + n, sizeof(said) - 1 - n);
        if (more <= 0) break;
        n += (size_t)more;
    }
    close(ends[0]);
    assert(waitpid(child, &status, 0) == child);
    assert(WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT);
    assert(strstr(said, "texture allocation") && strstr(said, code) && strstr(said, "640x256"));
    assert(strstr(said, "OpenGL on test card") && strstr(said, "3.3.0 test driver"));
}

int main(void)
{
    const GLenum stale[] = {GL_INVALID_ENUM, GL_INVALID_VALUE, GL_INVALID_OPERATION, GL_OUT_OF_MEMORY,
                            0x0506 /* GL_INVALID_FRAMEBUFFER_OPERATION */};
    RgHandle image, array;

    SDL_SetLogOutputFunction(Log, NULL);
    assert(RenderStartBackend(NULL, RENDER_OPENGL));
    RgGenTextures(1, &array);
    RgBindTexture(RG_TEXTURE_2D_ARRAY, array);
    RgTexImage3D(RG_TEXTURE_2D_ARRAY, 0, RG_R16UI, 8, 8, 2, 0, RG_RED_INTEGER, RG_UNSIGNED_SHORT, NULL);
    RgGenTextures(1, &image);
    RgBindTexture(RG_TEXTURE_2D, image);
    Allocate();

    for (size_t i = 0; i < SDL_arraysize(stale); i++) {
        Raise(stale[i]);
        Allocate();
        Raise(stale[i]);
        Send();
        Raise(stale[i]);
        RgTexSubImage3D(RG_TEXTURE_2D_ARRAY, 0, 0, 0, 1, 8, 8, 1, RG_RED_INTEGER, RG_UNSIGNED_SHORT, texels);
        Raise(stale[i]);
        Read8();
        assert(got[0] == 77 && got[sizeof(got) - 1] == 77);
        assert(!RenderBackendError()[0]);
        assert(!pending);
    }
    assert(strstr(lines, "0x0506")); /* (but a report shows there was one) */

    /* the usual upload asks the driver once, as before */
    polls = 0;
    Send();
    assert(polls == 1);

    /* failures of their own: found, and the game goes on */
    uploadError = GL_OUT_OF_MEMORY;
    Send();
    assert(strstr(RenderBackendError(), "texture upload: OpenGL error 0x0505"));
    uploadError = GL_NO_ERROR;
    readError = GL_INVALID_OPERATION;
    Read8();
    assert(strstr(RenderBackendError(), "readback: OpenGL error 0x0502"));
    assert(!got[0] && !got[sizeof(got) - 1]);
    readError = GL_NO_ERROR;
    Read8();
    assert(got[0] == 77);

    Fatally(GL_OUT_OF_MEMORY, 0, "0x0505");
    Fatally(GL_INVALID_OPERATION, 1, "0x0502");
    RenderStop();
    puts("stale OpenGL errors fail no valid operation, real failures are found and say what to report: OK");
    return 0;
}
