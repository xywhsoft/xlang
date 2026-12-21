#ifndef _WIN32
#define _GNU_SOURCE
#include <dlfcn.h>
#else
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "../include/glad_binding_abi.h"

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT __declspec(dllexport)
#else
#define XL_EXPORT __attribute__((visibility("default")))
#endif

static int lookup_gl_name(const char *name, const char *const *items, int count)
{
    int low = 0;
    while (low < count) {
        int mid = low + (count - low) / 2;
        int order = strcmp(name, items[mid]);
        if (!order) return mid;
        if (order < 0) count = mid;
        else low = mid + 1;
    }
    return -1;
}

#include "glad_core.inc"

typedef struct xl_gl_context {
    struct xl_gl_context *next;
    GLFWwindow *window;
    GladGLContext gl;
    int version;
    int compatibility;
    struct xl_debug_queue *debug;
} xl_gl_context;

static unsigned int windows;
/* GLFW window creation, event processing and destruction are GUI-thread
 * operations. Reserve the library through the last actual destruction,
 * including windows whose last table reference was dropped by a worker. */
static atomic_bool claimed;
static _Thread_local int gui_thread;
static _Atomic(xl_gl_context *) retired;

XL_EXPORT int xl_gl_window_access(void)
{
    return gui_thread || !atomic_load(&claimed);
}

static int claim_windows(void)
{
    if (gui_thread) return 1;
    if (atomic_exchange(&claimed, true)) return 0;
    gui_thread = 1;
    return 1;
}

static void release_windows(void)
{
    gui_thread = 0;
    atomic_store(&claimed, false);
}

XL_EXPORT void xl_gl_destroy(xl_gl_context *context)
{
    if (!context) return;
    if (context->window) {
        if (!gui_thread) {
            xl_gl_context *head = atomic_load(&retired);
            do {
                context->next = head;
            } while (!atomic_compare_exchange_weak(&retired, &head, context));
            return;
        }
        xl_gl_debug_stop(context);
        glfwDestroyWindow(context->window);
        if (--windows == 0) {
            glfwTerminate();
            release_windows();
        }
    }
    free(context);
}

XL_EXPORT int xl_gl_collect(void)
{
    if (!gui_thread) return xl_gl_window_access() ? 0 : -1;
    xl_gl_context *pending = atomic_exchange(&retired, NULL);
    int count = 0;
    while (pending) {
        xl_gl_context *next = pending->next;
        xl_gl_destroy(pending);
        pending = next;
        ++count;
    }
    return count;
}

XL_EXPORT xl_gl_context *xl_gl_create_profile(int width, int height, const char *title, int visible,
                                              xl_gl_context *shared, int major, int minor, int debug,
                                              int compatibility)
{
    if (compatibility && !XL_GL_COMPATIBILITY) return NULL;
    xl_gl_context *context = calloc(1, sizeof(*context));
    if (!context) return NULL;
    if (!claim_windows()) {
        free(context);
        return NULL;
    }
    if (windows == 0 && !glfwInit()) {
        release_windows();
        free(context);
        return NULL;
    }
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, major);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, minor);
    glfwWindowHint(GLFW_OPENGL_PROFILE, compatibility ? GLFW_OPENGL_COMPAT_PROFILE : GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, debug ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_VISIBLE, visible ? GLFW_TRUE : GLFW_FALSE);
    GLFWwindow *previous = glfwGetCurrentContext();
    context->window = glfwCreateWindow(width, height, title, NULL, shared ? shared->window : NULL);
    if (!context->window) {
        if (windows == 0) {
            glfwTerminate();
            release_windows();
        }
        free(context);
        return NULL;
    }
    ++windows;
    glfwMakeContextCurrent(context->window);
    if (glfwGetCurrentContext() == context->window)
        context->version = gladLoadGLContext(&context->gl, glfwGetProcAddress);
    if (context->gl.VERSION_3_3) context->compatibility = filter_profile(&context->gl);
    if (context->version < GLAD_MAKE_VERSION(major, minor) || !context->gl.VERSION_3_3 ||
        context->compatibility != !!compatibility || missing_command(&context->gl, context->compatibility)) {
        xl_gl_destroy(context);
        if (previous && gui_thread) glfwMakeContextCurrent(previous);
        return NULL;
    }
    return context;
}

/* Preserve the original core-only entry for existing AOT callers. */
XL_EXPORT xl_gl_context *xl_gl_create_version(int width, int height, const char *title, int visible,
                                              xl_gl_context *shared, int major, int minor, int debug)
{
    return xl_gl_create_profile(width, height, title, visible, shared, major, minor, debug, 0);
}

XL_EXPORT xl_gl_context *xl_gl_create_shared(int width, int height, const char *title, int visible,
                                             xl_gl_context *shared)
{
    return xl_gl_create_version(width, height, title, visible, shared, 3, 3, 0);
}

XL_EXPORT xl_gl_context *xl_gl_create(int width, int height, const char *title, int visible)
{
    return xl_gl_create_shared(width, height, title, visible, NULL);
}

/* External tables never initialize, switch or destroy the host's context. */
XL_EXPORT void *xl_gl_empty(void) { return calloc(1, sizeof(xl_gl_context)); }
XL_EXPORT const char *xl_gl_proc_name(const char *name) { return name; }

typedef struct {
    xl_gl_resolver callback;
    void *user;
} Resolver;

static GLADapiproc resolve(void *opaque, const char *name)
{
    Resolver *resolver = opaque;
    return (GLADapiproc)resolver->callback(resolver->user, name);
}

static int validate(xl_gl_context *context, int version)
{
    if (!version || !context->gl.VERSION_3_3) return 0;
    context->compatibility = filter_profile(&context->gl);
    if (missing_command(&context->gl, context->compatibility)) return 0;
    context->version = version;
    return 1;
}

XL_EXPORT int xl_gl_load(void *handle, xl_gl_resolver resolver, void *user)
{
    xl_gl_context *context = handle;
    Resolver local = {resolver, user};
    return validate(context, gladLoadGLContextUserPtr(&context->gl, resolve, &local));
}

XL_EXPORT int xl_gl_load_native(xl_gl_context *context, GLADloadfunc load)
{
    return validate(context, gladLoadGLContext(&context->gl, load));
}

XL_EXPORT int xl_gl_load_native_user(xl_gl_context *context, GLADuserptrloadfunc load, void *user)
{
    return validate(context, gladLoadGLContextUserPtr(&context->gl, load, user));
}

XL_EXPORT const char *xl_gl_missing(xl_gl_context *context)
{
    const char *name = missing_command(&context->gl, context->compatibility);
    return name ? name : "OpenGL 3.3";
}

XL_EXPORT void *xl_gl_table(xl_gl_context *context)
{
    if (context->window && glfwGetCurrentContext() != context->window) {
        glfwMakeContextCurrent(context->window);
        if (glfwGetCurrentContext() != context->window) return NULL;
    }
    return &context->gl;
}

#ifdef GL_VERSION_4_3
/* A driver can already have queued a call on a worker thread at detach.
 * Leave callback code mapped if an embedded host retires the extension. */
static int pin_debug_provider(void)
{
    static const char anchor;
#ifdef _WIN32
    HMODULE module;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                              (LPCSTR)&anchor, &module) != 0;
#else
    Dl_info info;
    if (!dladdr(&anchor, &info)) return 0;
    void *provider = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE);
    if (!provider) return 0;
    dlclose(provider);
    return 1;
#endif
}
#endif

#include "glad_debug.inc"

static GladGLContext *current(xl_gl_context *context)
{
    if (glfwGetCurrentContext() != context->window) glfwMakeContextCurrent(context->window);
    return &context->gl;
}

XL_EXPORT void xl_gl_current(xl_gl_context *context) { current(context); }
XL_EXPORT int xl_gl_version(xl_gl_context *context) { return context->version; }
XL_EXPORT GLFWglproc xl_gl_procedure(xl_gl_context *context, const char *name)
{
    current(context);
    return glfwGetProcAddress(name);
}

XL_EXPORT const char *xl_gl_renderer(xl_gl_context *context)
{
    const GLubyte *renderer = current(context)->GetString(GL_RENDERER);
    return renderer ? (const char *)renderer : "";
}

XL_EXPORT void xl_gl_clear(xl_gl_context *context, float red, float green, float blue, float alpha)
{
    GladGLContext *gl = current(context);
    gl->ClearColor(red, green, blue, alpha);
    gl->Clear(GL_COLOR_BUFFER_BIT);
}

XL_EXPORT int xl_gl_pixel(xl_gl_context *context, int x, int y)
{
    int width, height;
    glfwGetFramebufferSize(context->window, &width, &height);
    if (x < 0 || y < 0 || x >= width || y >= height) return -1;
    unsigned char pixel[4] = {0};
    GladGLContext *gl = current(context);
    /* Raw GL calls may have installed a pack buffer or a nonzero write offset. */
    GLint pack = 0, rows = 0, columns = 0;
    gl->GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    gl->GetIntegerv(GL_PACK_SKIP_ROWS, &rows);
    gl->GetIntegerv(GL_PACK_SKIP_PIXELS, &columns);
    if (pack) gl->BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    if (rows) gl->PixelStorei(GL_PACK_SKIP_ROWS, 0);
    if (columns) gl->PixelStorei(GL_PACK_SKIP_PIXELS, 0);
    gl->ReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    if (columns) gl->PixelStorei(GL_PACK_SKIP_PIXELS, columns);
    if (rows) gl->PixelStorei(GL_PACK_SKIP_ROWS, rows);
    if (pack) gl->BindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)pack);
    return (pixel[0] << 16) | (pixel[1] << 8) | pixel[2];
}

#include "glad_capture.inc"

XL_EXPORT void xl_gl_swap(xl_gl_context *context)
{
    current(context);
    glfwSwapBuffers(context->window);
}

XL_EXPORT void xl_gl_poll(void)
{
    if (!gui_thread) return;
    xl_gl_collect();
    if (gui_thread) glfwPollEvents();
}
XL_EXPORT int xl_gl_should_close(xl_gl_context *context) { return glfwWindowShouldClose(context->window); }

XL_EXPORT const char *xl_gl_string(GladGLContext *gl, GLenum name)
{
    return (const char *)gl->GetString(name);
}

XL_EXPORT const char *xl_gl_string_i(GladGLContext *gl, GLenum name, GLuint index)
{
    return (const char *)gl->GetStringi(name, index);
}

XL_EXPORT void *xl_gl_userptr(GladGLContext *gl) { return gl->userptr; }
XL_EXPORT void xl_gl_set_userptr(GladGLContext *gl, void *user) { gl->userptr = user; }
XL_EXPORT void *xl_gl_buffer_offset(uintptr_t offset) { return (void *)offset; }

XL_EXPORT int xl_gl_extension_count(GladGLContext *gl)
{
    GLint count = 0;
    gl->GetIntegerv(GL_NUM_EXTENSIONS, &count);
    return count;
}

XL_EXPORT const char *xl_gl_extension_name(GladGLContext *gl, unsigned int index)
{
    const char *name = (const char *)gl->GetStringi(GL_EXTENSIONS, index);
    return name ? name : "";
}

XL_EXPORT int xl_gl_has_extension(GladGLContext *gl, const char *name)
{
    int count = xl_gl_extension_count(gl);
    for (int i = 0; i < count; ++i) {
        const char *extension = xl_gl_extension_name(gl, (unsigned int)i);
        if (*extension && !strcmp(extension, name)) return 1;
    }
    return 0;
}

XL_EXPORT void xl_gl_shader_source(void *table, unsigned int shader, const char *text, size_t length)
{
    GLint size = (GLint)length;
    if (!text) text = "";
    ((GladGLContext *)table)->ShaderSource(shader, 1, &text, &size);
}

XL_EXPORT void *xl_gl_alloc(size_t size) { return calloc(1, size); }
XL_EXPORT void xl_gl_free(void *data) { free(data); }
XL_EXPORT void *xl_gl_offset(void *data, size_t offset) { return (char *)data + offset; }
XL_EXPORT void xl_gl_write(void *destination, const char *bytes, size_t length)
{
    if (length) memcpy(destination, bytes, length);
}
XL_EXPORT void *xl_gl_read(const void *source, size_t length)
{
    void *result = malloc(length ? length : 1);
    if (result && length) memcpy(result, source, length);
    return result;
}

/* Client memory may be unaligned, including interleaved vertex data. */
#define GL_MEMORY(name, type) \
    XL_EXPORT type xl_gl_read_##name(const void *src) \
    { type value; memcpy(&value, src, sizeof(value)); return value; } \
    XL_EXPORT void xl_gl_write_##name(void *dest, type value) \
    { memcpy(dest, &value, sizeof(value)); }
GL_MEMORY(uint, GLuint)
GL_MEMORY(int, GLint)
GL_MEMORY(float, GLfloat)
GL_MEMORY(double, GLdouble)
GL_MEMORY(uint64, GLuint64)
GL_MEMORY(int64, GLint64)
GL_MEMORY(pointer, void *)
#undef GL_MEMORY
