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

static int arb_only;
#ifdef GL_ARB_debug_output
static int allow_query;
static void (*glfwGetProcAddress(const char *name))(void)
{
    assert(current && !strcmp(name, "glGetPointerv"));
    return allow_query ? (void (*)(void))get_pointer : NULL;
}
#endif

static GLboolean GLAD_API_PTR state(GLenum key)
{
    assert(!arb_only || key == GL_DEBUG_OUTPUT_SYNCHRONOUS);
    return key == GL_DEBUG_OUTPUT ? enabled : synchronous;
}

static void GLAD_API_PTR enable(GLenum key)
{
    assert(!arb_only || key == GL_DEBUG_OUTPUT_SYNCHRONOUS);
    if (key == GL_DEBUG_OUTPUT) enabled = GL_TRUE;
    else synchronous = GL_TRUE;
}

static void GLAD_API_PTR disable(GLenum key)
{
    assert(!arb_only || key == GL_DEBUG_OUTPUT_SYNCHRONOUS);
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
static GLint values[7];
static int reads;
/* The capture fixture simulates this driver extension independently of
 * whether the generated header includes the Mesa extension set. */
#ifndef GL_PACK_INVERT_MESA
#define GL_PACK_INVERT_MESA 0x8758
#endif
static const GLenum params[] = { GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS,
                                 GL_PACK_SKIP_PIXELS, GL_PACK_IMAGE_HEIGHT, GL_PACK_SKIP_IMAGES,
                                 GL_PACK_INVERT_MESA };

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
        for (int i = 0; i < 7; ++i)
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
    for (int i = 0; i < 7; ++i)
        if (key == params[i]) { values[i] = value; return; }
    assert(0);
}

static void GLAD_API_PTR read_pixels(GLint x, GLint y, GLsizei w, GLsizei h,
                                     GLenum format, GLenum type, void *ptr)
{
    assert(x == 1 && y == 2 && w == 1 && h == 2 && ptr);
    assert(format == GL_RGBA && type == GL_UNSIGNED_BYTE);
    assert(!fbo && !pack && source == GL_BACK && values[0] == 1);
    for (int i = 1; i < 7; ++i) assert(!values[i]);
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
    const GLint original[] = {8, 99, 3, 2, 21, 7, 1};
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

static const GLenum unpack_keys[] = {GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH,
                                      GL_UNPACK_SKIP_ROWS, GL_UNPACK_SKIP_PIXELS};
static GLint unpack_values[4], unpack_buffer, texture;
static int deleted, uploads, fail_bind;

static void GLAD_API_PTR upload_query(GLenum key, GLint *out)
{
    if (key == GL_MAX_TEXTURE_SIZE) *out = 1024;
    else if (key == GL_TEXTURE_BINDING_2D) *out = texture;
    else if (key == GL_PIXEL_UNPACK_BUFFER_BINDING) *out = unpack_buffer;
    else {
        for (int i = 0; i < 4; ++i)
            if (unpack_keys[i] == key) { *out = unpack_values[i]; return; }
        assert(0);
    }
}

static void GLAD_API_PTR unpack_store(GLenum key, GLint value)
{
    for (int i = 0; i < 4; ++i)
        if (unpack_keys[i] == key) { unpack_values[i] = value; return; }
    assert(0);
}

static void GLAD_API_PTR unpack_bind(GLenum key, GLuint name)
{
    assert(key == GL_PIXEL_UNPACK_BUFFER);
    unpack_buffer = (GLint)name;
}

static void GLAD_API_PTR make_texture(GLsizei count, GLuint *out)
{
    assert(count == 1);
    *out = 77;
}

static void GLAD_API_PTR bind_texture(GLenum key, GLuint name)
{
    assert(key == GL_TEXTURE_2D);
    if (fail_bind && name == 77) error = GL_INVALID_OPERATION;
    else texture = (GLint)name;
}

static void GLAD_API_PTR delete_texture(GLsizei count, const GLuint *names)
{
    assert(texture == 9 && count == 1 && names[0] == 77);
    ++deleted;
}

static void GLAD_API_PTR configure_texture(GLenum target, GLenum key, GLint value)
{
    assert(texture == 77 && target == GL_TEXTURE_2D);
    if (key == GL_TEXTURE_MIN_FILTER || key == GL_TEXTURE_MAG_FILTER) assert(value == GL_NEAREST);
    else assert(value == GL_CLAMP_TO_EDGE);
}

static void GLAD_API_PTR upload_pixels(GLenum target, GLint level, GLint internal, GLsizei w,
                                      GLsizei h, GLint border, GLenum format, GLenum type, const void *data)
{
    assert(target == GL_TEXTURE_2D && !level && internal == GL_RGBA8 && !border);
    assert(w == 1 && h == 2 && format == GL_RGBA && type == GL_UNSIGNED_BYTE);
    assert(texture == 77 && !unpack_buffer);
    assert(unpack_values[0] == 1 && !unpack_values[1] && !unpack_values[2] && !unpack_values[3]);
    assert(!memcmp(data, "EFGHabcd", 8));
    if (!uploads++) error = GL_OUT_OF_MEMORY;
}

static void check_upload(xl_gl_context *c)
{
    GladGLContext *gl = &c->gl;
    gl->GetError = take_error;
    gl->GetIntegerv = upload_query;
    gl->GenTextures = make_texture;
    gl->DeleteTextures = delete_texture;
    gl->BindTexture = bind_texture;
    gl->TexParameteri = configure_texture;
    gl->TexImage2D = upload_pixels;
    gl->BindBuffer = unpack_bind;
    gl->PixelStorei = unpack_store;
    const GLint original[] = {8, 7, 6, 5};
    memcpy(unpack_values, original, sizeof(original));
    unpack_buffer = 20;
    texture = 9;
    GLuint id = 21;
    const uint8_t data[] = "abcd:EFGH";
    assert(xl_gl_texture_rgba(c, 1, 2, 5, 1, data, 8, &id) == -1 && !id);
    const uint8_t tall[4100] = {0};
    assert(xl_gl_texture_rgba(c, 1, 1025, 4, 1, tall, sizeof(tall), &id) == -1 && !id);
    fail_after = 1;
    assert(xl_gl_texture_rgba(c, 1, 2, 5, 1, data, 9, &id) == 0 && !id && !fail_after);
    for (int i = 0; i < 3; ++i) {
        fail_bind = i == 0;
        int result = xl_gl_texture_rgba(c, 1, 2, 5, 1, data, 9, &id);
        assert(texture == 9 && unpack_buffer == 20 && !memcmp(original, unpack_values, sizeof(original)));
        assert(uploads == i && !error);
        if (i < 2) assert(result == -3 && !id && deleted == i + 1);
        else assert(result == 1 && id == 77 && deleted == 2);
    }
}

static int read_mode, texture_reads;
static GLboolean GLAD_API_PTR is_texture(GLuint value) { return value == 77; }

static void GLAD_API_PTR texture_query(GLenum key, GLint *out)
{
    if (key == GL_TEXTURE_BINDING_2D) *out = texture;
    else get_integer(key, out);
}

static void GLAD_API_PTR texture_size(GLenum key, GLint level, GLenum field, GLint *out)
{
    assert(key == GL_TEXTURE_2D && level == 1 && texture == 77);
    if (read_mode == 1) error = GL_INVALID_OPERATION;
    if (field == GL_TEXTURE_WIDTH) *out = read_mode == 2 ? INT_MAX : 1;
    else if (field == GL_TEXTURE_HEIGHT) *out = 2;
    else {
        assert(field == GL_TEXTURE_INTERNAL_FORMAT);
        *out = read_mode == 3 ? GL_R8 : GL_RGBA8;
    }
}

static int patches;

static void GLAD_API_PTR patch_pixels(GLenum target, GLint level, GLint x, GLint y, GLsizei w,
                                     GLsizei h, GLenum format, GLenum type, const void *data)
{
    assert(texture == 77 && target == GL_TEXTURE_2D && level == 1);
    assert(x == 0 && y == 0 && w == 1 && h == 2);
    assert(format == GL_RGBA && type == GL_UNSIGNED_BYTE && !memcmp(data, "EFGHabcd", 8));
    assert(!unpack_buffer && unpack_values[0] == 1);
    assert(!unpack_values[1] && !unpack_values[2] && !unpack_values[3]);
    if (!patches++) error = GL_OUT_OF_MEMORY;
}

/* Reuse the unpack state and borrowed name from check_upload. Never delete it,
 * even when staging, target binding, level lookup or the driver write fails. */
static void check_update(xl_gl_context *c)
{
    c->gl.IsTexture = is_texture;
    c->gl.GetTexLevelParameteriv = texture_size;
    c->gl.TexSubImage2D = patch_pixels;
    const uint8_t data[] = "abcd:EFGH";
    const GLint original[] = {8, 7, 6, 5};
    const int results[] = {-3, -3, -1, -1, 0, -3, 1};
    for (read_mode = 0; read_mode < 7; ++read_mode) {
        fail_bind = read_mode == 0;
        fail_after = read_mode == 4;
        GLint x = read_mode == 2 ? INT_MAX : 0;
        int result = xl_gl_update_texture_rgba(c, 77, 1, x, 0, 1, 2, 5, 1, data, 9);
        assert(result == results[read_mode] && !error && !fail_after);
        assert(texture == 9 && unpack_buffer == 20 && !memcmp(original, unpack_values, sizeof(original)));
        assert(deleted == 2 && uploads == 2 && patches == (read_mode < 5 ? 0 : read_mode - 4));
    }
}

static void GLAD_API_PTR texture_data(GLenum target, GLint level, GLenum format, GLenum type, void *out)
{
    assert(target == GL_TEXTURE_2D && texture == 77 && level == 1);
    assert(format == GL_RGBA && type == GL_UNSIGNED_BYTE && out && !pack);
    assert(fbo == 10 && source == GL_FRONT && values[0] == 1);
    for (int i = 1; i < 7; ++i) assert(!values[i]);
    ++texture_reads;
    if (read_mode == 5) error = GL_INVALID_OPERATION;
    else memcpy(out, "abcdEFGH", 8);
}

static void check_texture_read(xl_gl_context *c)
{
    GladGLContext *gl = &c->gl;
    gl->IsTexture = is_texture;
    gl->GetIntegerv = texture_query;
    gl->GetTexLevelParameteriv = texture_size;
    gl->GetTexImage = texture_data;
    gl->BindBuffer = bind_buffer;
    gl->PixelStorei = pixel_store;
    const GLint original[] = {8, 99, 3, 2, 21, 7, 1};
    int w = 1, h = 2;
    void *pixels = c;
    assert(xl_gl_read_texture_rgba(c, 17, 1, 8, 1, &w, &h, &pixels) == -1);
    const int results[] = {-3, -3, -1, -1, 0, -3, 1};
    for (read_mode = 0; read_mode < 7; ++read_mode) {
        fail_bind = read_mode == 0;
        fail_after = read_mode == 4;
        assert(xl_gl_read_texture_rgba(c, 77, 1, 8, 1, &w, &h, &pixels) == results[read_mode]);
        assert(texture == 9 && pack == 20 && fbo == 10 && source == GL_FRONT);
        assert(!error && !fail_after && !memcmp(values, original, sizeof(values)));
        if (read_mode < 6) assert(!pixels && !w && !h);
    }
    assert(texture_reads == 2 && pixels && w == 1 && h == 2 && !memcmp(pixels, "EFGHabcd", 8));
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

#ifdef GL_ARB_debug_output
static void GLAD_API_PTR debug_limits(GLenum key, GLint *value)
{
    assert(key == GL_MAX_DEBUG_MESSAGE_LENGTH_ARB);
    *value = 5;
}

static void GLAD_API_PTR insert_arb(GLenum source, GLenum type, GLuint id, GLenum severity,
                                    GLsizei size, const GLchar *text)
{
    assert(source == GL_DEBUG_SOURCE_APPLICATION_ARB && type == GL_DEBUG_TYPE_OTHER_ARB);
    assert(severity == GL_DEBUG_SEVERITY_MEDIUM_ARB && size >= 0 && size < 5 && text);
    callback(source, type, id, severity, size, text, cookie);
}

static void check_arb_queue(GLFWwindow *window)
{
    xl_gl_context c = {.window = window};
    c.gl.ARB_debug_output = 1;
    c.gl.GetIntegerv = debug_limits;
    c.gl.Enable = enable;
    c.gl.Disable = disable;
    c.gl.IsEnabled = state;
    arb_only = 1;
    assert(xl_gl_debug_start(&c, 8, 3, 1) == -1);
    c.gl.DebugMessageCallbackARB = install;
    assert(xl_gl_debug_start(&c, 8, 3, 1) == -1);
    allow_query = 1;
    install(receive_debug, window);
    assert(xl_gl_debug_start(&c, 8, 3, 1) == -2 && cookie == window);
    install(NULL, NULL);
    assert(xl_gl_debug_start(&c, 8, 3, 1) == 1 && callback && synchronous);
    assert(xl_gl_debug_note(&c, 7, NULL, 0) == -1);
    c.gl.DebugMessageInsertARB = insert_arb;
    const uint8_t msg[] = {1, 0, 2, 3, 4};
    assert(xl_gl_debug_note(&c, 7, msg, 5) == -2);
    assert(xl_gl_debug_note(&c, 7, NULL, 1) == -2);
    assert(xl_gl_debug_note(&c, 8, msg, 4) == 1);
    assert(xl_gl_debug_note(&c, 9, NULL, 0) == 1);
    assert(xl_gl_debug_count(&c, 0) == 2);
    void *data;
    unsigned int source, type, id, severity;
    int original, length;
    xl_gl_debug_pop(&c, &data, &source, &type, &id, &severity, &original, &length);
    assert(id == 8 && original == 4 && length == 3 && !memcmp(data, msg, 3));
    free(data);
    xl_gl_debug_pop(&c, &data, &source, &type, &id, &severity, &original, &length);
    assert(id == 9 && original == 0 && length == 0 && data);
    free(data);
    GLDEBUGPROC late = callback;
    const void *user = cookie;
    xl_gl_debug_stop(&c);
    assert(!synchronous && !callback && !cookie);
    assert(xl_gl_debug_note(&c, 8, msg, 4) == -1);
    synchronous = GL_TRUE;
    assert(xl_gl_debug_start(&c, 8, 3, 0) == 1 && !synchronous);
    late(1, 2, 3, 4, 3, "old", user);
    assert(!xl_gl_debug_count(&c, 0));
    xl_gl_debug_stop(&c);
    assert(synchronous && !callback && !queues);
    synchronous = GL_FALSE;
    allow_query = arb_only = 0;
    puts("GLAD ARB-only debug queue and state restoration ok");
}
#endif

// Exercise the failure paths that a healthy driver rarely returns.
static struct {
    GLuint bound;
    unsigned maps, unmaps;
    int test;
    uint8_t data[4];
} range;

static GLboolean GLAD_API_PTR range_exists(GLuint id) { return id == 17; }

static void GLAD_API_PTR range_binding(GLenum target, GLint *out)
{
    assert(target == GL_COPY_READ_BUFFER || target == GL_COPY_WRITE_BUFFER);
    *out = (GLint)range.bound;
}

static void GLAD_API_PTR range_bind(GLenum target, GLuint name)
{
    assert(target == GL_COPY_READ_BUFFER || target == GL_COPY_WRITE_BUFFER);
    if (range.test == 6 && name == 17) error = GL_INVALID_OPERATION;
    else range.bound = name;
}

static void GLAD_API_PTR range_capacity(GLenum target, GLenum key, GLint64 *size)
{
    assert(target == GL_COPY_READ_BUFFER || target == GL_COPY_WRITE_BUFFER);
    assert(range.bound == 17 && key == GL_BUFFER_SIZE);
    *size = ((GLint64)1 << 33) + 4;
    if (range.test == 5) error = GL_INVALID_OPERATION;
}

static void GLAD_API_PTR range_mapped(GLenum target, GLenum key, GLint *busy)
{
    assert(target == GL_COPY_READ_BUFFER || target == GL_COPY_WRITE_BUFFER);
    assert(range.bound == 17 && key == GL_BUFFER_MAPPED);
    *busy = range.test == 4;
}

static void *GLAD_API_PTR range_map(GLenum target, GLintptr offset, GLsizeiptr size, GLbitfield flags)
{
    assert(range.bound == 17 && offset == ((GLintptr)1 << 33) && size == 4);
    assert(flags == (target == GL_COPY_READ_BUFFER ? GL_MAP_READ_BIT : GL_MAP_WRITE_BIT));
    range.maps++;
    if (range.test == 2) {
        error = GL_OUT_OF_MEMORY;
        return NULL;
    }
    return range.data;
}

static GLboolean GLAD_API_PTR range_unmap(GLenum target)
{
    assert(target == GL_COPY_READ_BUFFER || target == GL_COPY_WRITE_BUFFER);
    assert(range.bound == 17);
    range.unmaps++;
    if (range.test == 7) error = GL_INVALID_OPERATION;
    return range.test == 3 ? GL_FALSE : GL_TRUE;
}

static void check_mapped_bytes(void)
{
    GladGLContext gl = {0};
    gl.GetError = take_error;
    gl.IsBuffer = range_exists;
    gl.GetIntegerv = range_binding;
    gl.BindBuffer = range_bind;
    gl.GetBufferParameteri64v = range_capacity;
    gl.GetBufferParameteriv = range_mapped;
    gl.MapBufferRange = range_map;
    gl.UnmapBuffer = range_unmap;
    const int64_t offset = (int64_t)1 << 33;
    const int expected[] = {1, 0, -3, -5, -4, -3, -3, -5};
    range.bound = 49;
    for (int i = 0; i < 8; ++i) {
        void *bytes = &gl;
        range.test = i;
        range.maps = range.unmaps = 0;
        memcpy(range.data, "A\0BC", 4);
        fail_after = i == 1;
        int rc = xl_gl_map_read(&gl, 17, offset, 4, &bytes);
        assert(rc == expected[i] && !fail_after && range.bound == 49 && !error);
        assert(range.maps == (i == 0 || i == 2 || i == 3 || i == 7));
        assert(range.unmaps == (i == 0 || i == 3 || i == 7));
        if (rc == 1) {
            assert(bytes && bytes != range.data && !memcmp(bytes, range.data, 4));
            assert(xl_gl_map_write(&gl, 17, offset, (const uint8_t *)"done", 4) == 1);
            assert(!memcmp(range.data, "done", 4) && !memcmp(bytes, "A\0BC", 4));
            free(bytes);
        } else assert(!bytes);
    }
    range.test = 3;
    assert(xl_gl_map_write(&gl, 17, offset, (const uint8_t *)"test", 4) == -5);
    assert(range.bound == 49 && !error);
    range.test = 0;
    void *bytes = &gl;
    assert(xl_gl_map_read(&gl, 17, INT64_MAX, 1, &bytes) == -1 && !bytes);
    assert(xl_gl_map_write(&gl, 17, 0, NULL, 1) == -1);
    assert(xl_gl_map_write(&gl, 17, 0, NULL, 0) == 1);
    gl.UnmapBuffer = NULL;
    assert(xl_gl_map_read(&gl, 17, offset, 4, &bytes) == -3 && !bytes);
    assert(range.bound == 49 && !error);
}

/* Exercise framebuffer setup and cleanup without asking the real driver to
 * fail resource allocation. Keep distinct caller read and draw bindings. */
static GLint target_read, target_draw, target_box[4];
static int target_mode, target_deletes, target_attaches;

static void GLAD_API_PTR target_integer(GLenum key, GLint *out)
{
    if (key == GL_MAX_VIEWPORT_DIMS) out[0] = out[1] = 1024;
    else if (key == GL_DRAW_FRAMEBUFFER_BINDING) *out = target_draw;
    else if (key == GL_READ_FRAMEBUFFER_BINDING) *out = target_read;
    else if (key == GL_TEXTURE_BINDING_2D) *out = texture;
    else {
        assert(key == GL_VIEWPORT);
        if (target_mode == 2) error = GL_INVALID_OPERATION;
        memcpy(out, target_box, sizeof(target_box));
    }
}

static void GLAD_API_PTR target_generate(GLsizei count, GLuint *out)
{
    assert(count == 1);
    if (target_mode == 3) error = GL_OUT_OF_MEMORY;
    else *out = 55;
}

static void GLAD_API_PTR target_bind(GLenum key, GLuint name)
{
    if (key == GL_FRAMEBUFFER) {
        assert(name == 55);
        if (target_mode == 4) error = GL_INVALID_OPERATION;
        else target_read = target_draw = 55;
    } else if (key == GL_READ_FRAMEBUFFER) target_read = (GLint)name;
    else {
        assert(key == GL_DRAW_FRAMEBUFFER);
        target_draw = (GLint)name;
    }
}

static void GLAD_API_PTR target_attach(GLenum key, GLenum where, GLenum kind, GLuint tex, GLint level)
{
    assert(target_read == 55 && target_draw == 55 && texture == 9);
    assert(key == GL_FRAMEBUFFER && where == GL_COLOR_ATTACHMENT0);
    assert(kind == GL_TEXTURE_2D && tex == 77 && level == 1);
    ++target_attaches;
    if (target_mode == 5) error = GL_INVALID_OPERATION;
}

static GLenum GLAD_API_PTR target_status(GLenum key)
{
    assert(key == GL_FRAMEBUFFER && target_draw == 55);
    return target_mode == 6 ? GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT : GL_FRAMEBUFFER_COMPLETE;
}

static void GLAD_API_PTR target_viewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
    if (target_mode == 7 && !x) error = GL_INVALID_VALUE;
    target_box[0] = x;
    target_box[1] = y;
    target_box[2] = w;
    target_box[3] = h;
}

static void GLAD_API_PTR target_delete(GLsizei count, const GLuint *names)
{
    assert(count == 1 && *names == 55 && target_draw == 17 && target_read == 29);
    ++target_deletes;
    if (target_mode == 8) error = GL_INVALID_OPERATION;
}

static void check_targets(xl_gl_context *owner)
{
    xl_gl_context local = {.window = owner->window};
    GladGLContext *gl = &local.gl;
    gl->GetError = take_error;
    gl->GetIntegerv = target_integer;
    gl->IsTexture = is_texture;
    gl->BindTexture = bind_texture;
    gl->GetTexLevelParameteriv = texture_size;
    gl->GenFramebuffers = target_generate;
    gl->BindFramebuffer = target_bind;
    gl->FramebufferTexture2D = target_attach;
    gl->CheckFramebufferStatus = target_status;
    gl->Viewport = target_viewport;
    gl->DeleteFramebuffers = target_delete;
    const GLint original[] = {3, 4, 5, 6};
    memcpy(target_box, original, sizeof(original));
    texture = 9;
    target_draw = 17;
    target_read = 29;
    for (target_mode = 0; target_mode <= 11; ++target_mode) {
        void *pass = NULL;
        int width = -1, height = -1;
        target_deletes = target_attaches = 0;
        fail_after = target_mode == 1;
        read_mode = target_mode == 11 ? 2 : 0;
        if (target_mode == 0) error = GL_INVALID_ENUM;
        int code = xl_gl_target_begin(&local, 77, 1, &pass, &width, &height);
        if (target_mode >= 8 && target_mode <= 10) {
            assert(code == 1 && pass && width == 1 && height == 2);
            assert(target_draw == 55 && target_read == 55 && !target_box[0] && !target_box[1]);
            assert(target_box[2] == 1 && target_box[3] == 2);
            current = NULL;
            if (target_mode == 9) error = GL_INVALID_OPERATION;
            assert(xl_gl_target_end(pass) == (target_mode == 10));
            assert(current == owner->window);
        } else {
            assert(!pass && !width && !height);
            assert(code == (!target_mode ? -2 : target_mode == 1 ? 0 : target_mode == 11 ? -1 : -3));
        }
        assert(target_deletes == (target_mode >= 4 && target_mode <= 10));
        assert(target_attaches == (target_mode >= 5 && target_mode <= 10));
        assert(!fail_after && !error && texture == 9 && target_read == 29 && target_draw == 17);
        assert(!memcmp(target_box, original, sizeof(original)));
    }
}

/* The mock texture is INT_MAX by 2. Only the final two texels fit the budget. */
static int region_mode, region_attaches, region_deletes, region_reads;

static void GLAD_API_PTR region_bind(GLenum key, GLuint name)
{
    assert(key == GL_READ_FRAMEBUFFER);
    if (name == 55 && region_mode == 1) error = GL_INVALID_OPERATION;
    else fbo = (GLint)name;
}

static void GLAD_API_PTR region_attach(GLenum key, GLenum where, GLenum kind, GLuint name, GLint level)
{
    assert(key == GL_READ_FRAMEBUFFER && fbo == 55 && where == GL_COLOR_ATTACHMENT0);
    assert(kind == GL_TEXTURE_2D && name == 77 && level == 1);
    ++region_attaches;
    if (region_mode == 2) error = GL_INVALID_OPERATION;
}

static GLenum GLAD_API_PTR region_status(GLenum key)
{
    assert(key == GL_READ_FRAMEBUFFER && fbo == 55);
    return region_mode == 3 ? GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT : GL_FRAMEBUFFER_COMPLETE;
}

static void GLAD_API_PTR region_delete(GLsizei count, const GLuint *names)
{
    assert(count == 1 && *names == 55 && fbo == 10);
    ++region_deletes;
    if (region_mode == 4) error = GL_INVALID_OPERATION;
}

static void GLAD_API_PTR region_pixels(GLint x, GLint y, GLsizei w, GLsizei h,
                                       GLenum format, GLenum type, void *ptr)
{
    assert(x == INT_MAX - 1 && !y && w == 1 && h == 2 && ptr);
    assert(type == GL_UNSIGNED_BYTE && format == GL_RGBA && texture == 77);
    assert(!pack && source == GL_FRONT && values[0] == 1);
    for (int i = 1; i < 7; ++i) assert(!values[i]);
    ++region_reads;
    if (region_mode == 5) error = GL_INVALID_OPERATION;
    else memcpy(ptr, "abcdEFGH", 8);
}

#if defined(GL_VERSION_4_5) || defined(GL_ARB_get_texture_sub_image)
static void GLAD_API_PTR region_direct(GLuint name, GLint level, GLint x, GLint y, GLint z,
                                       GLsizei w, GLsizei h, GLsizei depth, GLenum format, GLenum type,
                                       GLsizei size, void *ptr)
{
    assert(name == 77 && level == 1 && !z && depth == 1 && size == 8 && fbo == 10);
    region_pixels(x, y, w, h, format, type, ptr);
}
#endif

static void check_regions(xl_gl_context *c)
{
    GladGLContext *gl = &c->gl;
    gl->GenFramebuffers = target_generate;
    gl->BindFramebuffer = region_bind;
    gl->FramebufferTexture2D = region_attach;
    gl->CheckFramebufferStatus = region_status;
    gl->ReadPixels = region_pixels;
    gl->DeleteFramebuffers = region_delete;
    const GLint original[] = {8, 99, 3, 2, 21, 7, 1};
    read_mode = 2;
    void *pixels = c;
    assert(xl_gl_read_region_rgba(c, 77, 1, INT_MAX, 0, 1, 2, 8, 1, &pixels) == -1 && !pixels);
    assert(xl_gl_read_region_rgba(c, 77, 1, 0, 0, 1, 2, 7, 1, &pixels) == -1 && !pixels);
    assert(xl_gl_read_region_rgba(c, 77, 1, 0, 0, INT_MAX, 2, INT_MAX, 1, &pixels) == -1 && !pixels);
    assert(xl_gl_read_region_rgba(c, 77, 1, 0, 0, 0, 2, 8, 1, &pixels) == -1 && !pixels);
    assert(!region_reads && !region_attaches && !region_deletes);
    for (int direct = 0; direct <= 1; ++direct) {
#if defined(GL_VERSION_4_5) || defined(GL_ARB_get_texture_sub_image)
        gl->GetTextureSubImage = direct ? region_direct : NULL;
#else
        if (direct) break;
#endif
        for (region_mode = 0; region_mode <= 8; ++region_mode) {
            if (direct && region_mode < 5) continue;
            target_mode = region_mode == 0 ? 3 : 0;
            fail_after = region_mode == 6;
            region_attaches = region_deletes = region_reads = 0;
            int status = xl_gl_read_region_rgba(c, 77, 1, INT_MAX - 1, 0, 1, 2, 8, region_mode == 7, &pixels);
            assert(status == (region_mode < 6 ? -3 : region_mode == 6 ? 0 : 1));
            assert(!error && !fail_after && texture == 9 && fbo == 10 && pack == 20);
            assert(source == GL_FRONT && !memcmp(original, values, sizeof(values)));
            assert(region_deletes == (!direct && region_mode >= 1 && region_mode != 6));
            assert(region_attaches == (!direct && region_mode >= 2 && region_mode != 6));
            assert(region_reads == (region_mode >= 4 && region_mode != 6));
            if (status == 1) {
                assert(pixels && !memcmp(pixels, region_mode == 7 ? "EFGHabcd" : "abcdEFGH", 8));
                free(pixels);
            } else assert(!pixels);
        }
    }
}

int main(void)
{
    GLFWwindow window = {1}, other = {2};
    xl_gl_context c = {.window = &window};
#ifdef GL_ARB_debug_output
    check_arb_queue(&window);
#endif
    check_mapped_bytes();
    check_capture(&c);
    check_upload(&c);
    check_update(&c);
    check_targets(&c);
    check_texture_read(&c);
    check_regions(&c);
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
    puts("GLAD capture, texture upload and read recovery, late debug notifications ok");
    return 0;
}
