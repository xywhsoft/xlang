/* Build standalone with the 4.6 MX header. Exercise late worker notifications
 * and allocation failures independently of a particular graphics driver. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif
#include <glad/gl.h>
#include <assert.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../include/glad_binding_abi.h"

typedef struct { int id; } GLFWwindow;
typedef struct {
    GLFWwindow *window;
    GladGLContext gl;
    struct xl_debug_queue *debug;
} xl_gl_context;

static GLDEBUGPROC callback;
static const void *cookie;
static GLboolean enabled, synchronous;
static GLFWwindow *current;
static int fail_after, provider = 1;

static int pin_debug_provider(void) { return provider; }
static GLFWwindow *glfwGetCurrentContext(void) { return current; }
static void glfwMakeContextCurrent(GLFWwindow *w) { current = w; }
static GladGLContext *xl_gl_table(xl_gl_context *c) { current = c->window; return &c->gl; }

static void glfwGetFramebufferSize(GLFWwindow *w, int *width, int *height)
{
    assert(w);
    *width = 32;
    *height = 16;
}

static int glfwExtensionSupported(const char *name)
{
    return !strcmp(name, "GL_MESA_pack_invert");
}

static void GLAD_API_PTR install(GLDEBUGPROC func, const void *user)
{
    callback = func;
    cookie = user;
}

static void GLAD_API_PTR get_pointer(GLenum key, void **out)
{
    *out = key == GL_DEBUG_CALLBACK_FUNCTION ? (void *)callback : (void *)cookie;
}

static GLboolean GLAD_API_PTR state(GLenum key)
{
    return key == GL_DEBUG_OUTPUT ? enabled : synchronous;
}

static void GLAD_API_PTR enable(GLenum key)
{
    if (key == GL_DEBUG_OUTPUT) enabled = GL_TRUE;
    else synchronous = GL_TRUE;
}

static void GLAD_API_PTR disable(GLenum key)
{
    if (key == GL_DEBUG_OUTPUT) enabled = GL_FALSE;
    else synchronous = GL_FALSE;
}

static void *allocate(size_t n, size_t size)
{
    if (fail_after && --fail_after == 0) return NULL;
    return calloc(n, size);
}

#define XL_EXPORT
#define malloc(n) allocate(1, (n))
#define calloc(n, size) allocate((n), (size))
#include "glad_capture.inc"
#include "glad_debug.inc"
#undef calloc
#undef malloc

static GLenum error;
static GLint fbo, source, pack;
static GLint values[5];
static int reads;
static const GLenum params[] = { GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS,
                                 GL_PACK_SKIP_PIXELS, GL_PACK_INVERT_MESA };

static GLenum GLAD_API_PTR take_error(void)
{
    GLenum value = error;
    error = GL_NO_ERROR;
    return value;
}

static void GLAD_API_PTR get_integer(GLenum key, GLint *value)
{
    if (key == GL_READ_FRAMEBUFFER_BINDING) *value = fbo;
    else if (key == GL_PIXEL_PACK_BUFFER_BINDING) *value = pack;
    else if (key == GL_READ_BUFFER) {
        assert(fbo == 0);
        *value = source;
    } else {
        for (int i = 0; i < 5; ++i)
            if (key == params[i]) { *value = values[i]; return; }
        assert(0);
    }
}

static void GLAD_API_PTR bind_framebuffer(GLenum key, GLuint name)
{
    assert(key == GL_READ_FRAMEBUFFER);
    fbo = (GLint)name;
}

static void GLAD_API_PTR bind_buffer(GLenum key, GLuint name)
{
    assert(key == GL_PIXEL_PACK_BUFFER);
    pack = (GLint)name;
}

static void GLAD_API_PTR set_source(GLenum value)
{
    assert(!fbo);
    source = (GLint)value;
}

static void GLAD_API_PTR pixel_store(GLenum key, GLint value)
{
    for (int i = 0; i < 5; ++i)
        if (key == params[i]) { values[i] = value; return; }
    assert(0);
}

static void GLAD_API_PTR read_pixels(GLint x, GLint y, GLsizei w, GLsizei h,
                                     GLenum format, GLenum type, void *ptr)
{
    assert(x == 1 && y == 2 && w == 1 && h == 2 && ptr);
    assert(format == GL_RGBA && type == GL_UNSIGNED_BYTE);
    assert(!fbo && !pack && source == GL_BACK && values[0] == 1);
    for (int i = 1; i < 5; ++i) assert(!values[i]);
    if (++reads == 1) error = GL_INVALID_OPERATION;
    else memcpy(ptr, "abcdEFGH", 8);
}

static void check_capture(xl_gl_context *c)
{
    GladGLContext *gl = &c->gl;
    gl->GetError = take_error;
    gl->GetIntegerv = get_integer;
    gl->BindFramebuffer = bind_framebuffer;
    gl->BindBuffer = bind_buffer;
    gl->ReadBuffer = set_source;
    gl->PixelStorei = pixel_store;
    gl->ReadPixels = read_pixels;
    const GLint original[] = {8, 99, 3, 2, 1};
    fbo = 10; source = GL_FRONT; pack = 20;
    memcpy(values, original, sizeof(values));
    void *pixels = c;
    assert(xl_gl_back_rgba(c, 1, 2, INT_MAX, 2, 1, &pixels) == -1 && !pixels);
    fail_after = 1;
    assert(xl_gl_back_rgba(c, 1, 2, 1, 2, 1, &pixels) == 0 && !pixels && !fail_after && !reads);
    for (int i = 0; i < 2; ++i) {
        int status = xl_gl_back_rgba(c, 1, 2, 1, 2, 1, &pixels);
        assert(reads == i + 1 && fbo == 10 && pack == 20 && source == GL_FRONT);
        assert(!memcmp(values, original, sizeof(values)));
        if (!i) assert(status == -3 && !pixels);
        else assert(status == 1 && pixels && !memcmp(pixels, "EFGHabcd", 8));
    }
    free(pixels);
}

static atomic_int phase;
static GLDEBUGPROC delayed;
static const void *delayed_user;

#ifdef _WIN32
static DWORD WINAPI producer(void *ignored)
#else
static void *producer(void *ignored)
#endif
{
    (void)ignored;
    delayed(1, 2, 3, 4, 3, "x\0y", delayed_user);
    atomic_store(&phase, 1);
    while (atomic_load(&phase) == 1)
        delayed(1, 2, 5, 4, 3, "old", delayed_user);
    for (int i = 0; i < 4096; ++i)
        delayed(1, 2, 6, 4, 3, "old", delayed_user);
    return 0;
}

int main(void)
{
    GLFWwindow window = {1}, other = {2};
    xl_gl_context c = {.window = &window};
    check_capture(&c);
    c.gl.DebugMessageCallback = install;
    c.gl.GetPointerv = get_pointer;
    c.gl.IsEnabled = state;
    c.gl.Enable = enable;
    c.gl.Disable = disable;
    assert(xl_gl_debug_start(&c, 2, 8, 0) == -1);
    c.gl.VERSION_4_3 = 1;
    for (int i = 1; i <= 3; ++i) {
        fail_after = i;
        assert(!xl_gl_debug_start(&c, 2, 8, 0) && !fail_after && !queues && !callback);
    }
    provider = 0;
    assert(!xl_gl_debug_start(&c, 2, 8, 0) && !queues && !callback);
    provider = 1;
    install(receive_debug, &other);
    assert(xl_gl_debug_start(&c, 2, 8, 0) == -2 && cookie == &other);
    install(NULL, NULL);
    assert(xl_gl_debug_start(&c, 2, 8, 0) == 1);
    delayed = callback;
    delayed_user = cookie;
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, producer, NULL, 0, NULL);
    assert(thread);
#else
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, producer, NULL));
#endif
    while (atomic_load(&phase) == 0) {}
    void *data;
    unsigned int source, type, id, severity;
    int original, length;
    fail_after = 1;
    xl_gl_debug_pop(&c, &data, &source, &type, &id, &severity, &original, &length);
    assert(!data && length == -1 && !fail_after);
    xl_gl_debug_pop(&c, &data, &source, &type, &id, &severity, &original, &length);
    assert(id == 3 && length == 3 && !memcmp(data, "x\0y", 3));
    free(data);
    glfwMakeContextCurrent(&other);
    xl_gl_debug_stop(&c);
    assert(current == &other && !callback && !enabled && !synchronous);
    assert(xl_gl_debug_start(&c, 2, 8, 1) == 1 && cookie != delayed_user);
    atomic_store(&phase, 2);
#ifdef _WIN32
    assert(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
    CloseHandle(thread);
#else
    assert(!pthread_join(thread, NULL));
#endif
    assert(!xl_gl_debug_count(&c, 0) && !xl_gl_debug_count(&c, 1));
    install(receive_debug, &other);
    xl_gl_debug_stop(&c);
    assert(cookie == &other && !queues && !c.debug);
    puts("GLAD capture rollback and late debug notifications ok");
    return 0;
}
