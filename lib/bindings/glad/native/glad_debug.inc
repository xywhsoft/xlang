/* The driver may notify from another thread and after unregistration.
 * Pass a non-reused number, never a pointer to storage it can outlive.
 * The registry lock covers only queue operations. No OpenGL calls, host
 * callbacks, allocation or destruction are performed with it held. */
#ifdef GL_VERSION_4_3
#include <stdatomic.h>
#include <stdbool.h>

typedef struct {
    unsigned int source, type, id, severity;
    int size;
} xl_debug_record;

typedef struct xl_debug_queue {
    struct xl_debug_queue *next;
    uintptr_t ticket;
    unsigned int capacity, head, count, width;
    uint64_t dropped;
    GLboolean enabled, synchronous;
    bool arb;
    PFNGLGETPOINTERVPROC query;
    PFNGLDEBUGMESSAGECALLBACKPROC install;
    xl_debug_record *entries;
    char *messages;
} xl_debug_queue;

static xl_debug_queue *queues;
static uintptr_t ticket = 1;
static atomic_flag registry = ATOMIC_FLAG_INIT;

static void debug_lock(void)
{
    while (atomic_flag_test_and_set_explicit(&registry, memory_order_acquire)) {}
}

static void debug_unlock(void)
{
    atomic_flag_clear_explicit(&registry, memory_order_release);
}

static void GLAD_API_PTR receive_debug(GLenum source, GLenum type, GLuint id, GLenum severity,
                                       GLsizei size, const GLchar *text, const void *user)
{
    if (size < 0 || (!text && size)) return;
    debug_lock();
    for (xl_debug_queue *q = queues; q; q = q->next) {
        if (q->ticket != (uintptr_t)user) continue;
        if (q->count == q->capacity) {
            if (q->dropped != UINT64_MAX) ++q->dropped;
        } else {
            size_t slot = (q->head + q->count++) % q->capacity;
            q->entries[slot] = (xl_debug_record){source, type, id, severity, size};
            size_t copy = (unsigned int)size > q->width ? q->width : (unsigned int)size;
            if (copy) memcpy(q->messages + slot * q->width, text, copy);
        }
        break;
    }
    debug_unlock();
}

static void free_queue(xl_debug_queue *q)
{
    free(q->messages);
    free(q->entries);
    free(q);
}

static void unlink_debug(xl_gl_context *context)
{
    xl_debug_queue *q = context->debug;
    debug_lock();
    xl_debug_queue **link = &queues;
    while (*link && *link != q) link = &(*link)->next;
    if (*link) *link = q->next;
    context->debug = NULL;
    debug_unlock();
}

static int owns_debug(xl_debug_queue *q)
{
    void *callback = NULL, *user = NULL;
    q->query(GL_DEBUG_CALLBACK_FUNCTION, &callback);
    q->query(GL_DEBUG_CALLBACK_USER_PARAM, &user);
    return callback == (void *)receive_debug && (uintptr_t)user == q->ticket;
}

static void restore_debug(GladGLContext *gl, xl_debug_queue *q)
{
    if (q->synchronous) gl->Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    else gl->Disable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    if (q->arb) return;
    if (q->enabled) gl->Enable(GL_DEBUG_OUTPUT);
    else gl->Disable(GL_DEBUG_OUTPUT);
}
#endif

XL_EXPORT int xl_gl_debug_start(void *handle, int capacity, int width, int synchronous)
{
#ifdef GL_VERSION_4_3
    xl_gl_context *context = handle;
    GladGLContext *gl = &context->gl;
    bool supported = gl->VERSION_4_3 != 0;
#ifdef GL_KHR_debug
    supported = supported || gl->KHR_debug;
#endif
    bool arb = false;
    PFNGLDEBUGMESSAGECALLBACKPROC install = supported ? gl->DebugMessageCallback : NULL;
#ifdef GL_ARB_debug_output
    /* ARB shares the callback and synchronous tokens with core, but has
     * no GL_DEBUG_OUTPUT switch. Prefer core or KHR when both exist. */
    _Static_assert(GL_DEBUG_OUTPUT_SYNCHRONOUS_ARB == GL_DEBUG_OUTPUT_SYNCHRONOUS &&
                   GL_DEBUG_CALLBACK_FUNCTION_ARB == GL_DEBUG_CALLBACK_FUNCTION &&
                   GL_DEBUG_CALLBACK_USER_PARAM_ARB == GL_DEBUG_CALLBACK_USER_PARAM,
                   "ARB_debug_output query and sync tokens");
    if (!install && gl->ARB_debug_output) {
        install = gl->DebugMessageCallbackARB;
        arb = true;
    }
#endif
    if (!context->window || !install) return -1;
    if (context->debug) return -2;
    if (capacity <= 0 || capacity > 65536 || width <= 0 || width > 1048576 ||
        (size_t)capacity * (size_t)width > 64 * 1024 * 1024) return -3;
    if (!xl_gl_table(context)) return -1;
    void *callback = NULL;
    PFNGLGETPOINTERVPROC query = gl->GetPointerv;
#ifdef GL_ARB_debug_output
    /* The 3.3 core table may omit the query even when ARB supplies it.
     * Resolve only against this window, never another current context. */
    if (!query && arb) query = (PFNGLGETPOINTERVPROC)glfwGetProcAddress("glGetPointerv");
#endif
    if (!query) return -1;
    query(GL_DEBUG_CALLBACK_FUNCTION, &callback);
    if (callback) return -2;
    xl_debug_queue *q = calloc(1, sizeof(*q));
    if (!q) return 0;
    q->width = (unsigned int)width;
    q->capacity = (unsigned int)capacity;
    q->entries = calloc(q->capacity, sizeof(*q->entries));
    q->messages = malloc((size_t)q->capacity * q->width);
    if (!q->entries || !q->messages || !pin_debug_provider()) {
        free_queue(q);
        return 0;
    }
    q->arb = arb;
    q->query = query;
    q->install = install;
    if (!arb) q->enabled = gl->IsEnabled(GL_DEBUG_OUTPUT);
    q->synchronous = gl->IsEnabled(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    debug_lock();
    if (!ticket) {
        debug_unlock();
        free_queue(q);
        return 0;
    }
    q->ticket = ticket++;
    q->next = queues;
    queues = context->debug = q;
    debug_unlock();
    if (synchronous) gl->Enable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    else gl->Disable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    if (!arb) gl->Enable(GL_DEBUG_OUTPUT);
    install(receive_debug, (void *)q->ticket);
    if (!owns_debug(q)) {
        unlink_debug(context);
        restore_debug(gl, q);
        free_queue(q);
        return -1;
    }
    return 1;
#else
    (void)handle; (void)capacity; (void)width; (void)synchronous;
    return -1;
#endif
}

XL_EXPORT void xl_gl_debug_stop(void *handle)
{
#ifdef GL_VERSION_4_3
    xl_gl_context *context = handle;
    xl_debug_queue *q = context->debug;
    if (!q) return;
    unlink_debug(context);
    GLFWwindow *previous = glfwGetCurrentContext();
    GladGLContext *gl = xl_gl_table(context);
    if (gl && owns_debug(q)) {
        q->install(NULL, NULL);
        restore_debug(gl, q);
    }
    if (previous != context->window) glfwMakeContextCurrent(previous);
    free_queue(q);
#else
    (void)handle;
#endif
}

/* Diagnostic messages from the application use the subset shared by
 * ARB_debug_output and core. Leave filtering and GL errors to the caller. */
XL_EXPORT int xl_gl_debug_note(void *handle, unsigned int id, const uint8_t *data, size_t length)
{
#ifdef GL_VERSION_4_3
    xl_gl_context *context = handle;
    xl_debug_queue *q = context->debug;
    if (!q) return -1;
    GladGLContext *gl = xl_gl_table(context);
    if (!gl || !owns_debug(q)) return -1;
    PFNGLDEBUGMESSAGEINSERTPROC insert = gl->DebugMessageInsert;
#ifdef GL_ARB_debug_output
    _Static_assert(GL_DEBUG_SOURCE_APPLICATION_ARB == GL_DEBUG_SOURCE_APPLICATION &&
                   GL_DEBUG_TYPE_OTHER_ARB == GL_DEBUG_TYPE_OTHER &&
                   GL_DEBUG_SEVERITY_MEDIUM_ARB == GL_DEBUG_SEVERITY_MEDIUM &&
                   GL_MAX_DEBUG_MESSAGE_LENGTH_ARB == GL_MAX_DEBUG_MESSAGE_LENGTH,
                   "ARB_debug_output message tokens");
    if (q->arb) insert = gl->DebugMessageInsertARB;
#endif
    if (!insert) return -1;
    GLint limit = 0;
    gl->GetIntegerv(GL_MAX_DEBUG_MESSAGE_LENGTH, &limit);
    if (limit <= 0) return -1;
    if (length >= (size_t)limit || (length && !data)) return -2;
    insert(GL_DEBUG_SOURCE_APPLICATION, GL_DEBUG_TYPE_OTHER, id, GL_DEBUG_SEVERITY_MEDIUM,
           (GLsizei)length, length ? (const char *)data : "");
    return 1;
#else
    (void)handle; (void)id; (void)data; (void)length;
    return -1;
#endif
}

XL_EXPORT uint64_t xl_gl_debug_count(void *handle, int dropped)
{
#ifdef GL_VERSION_4_3
    xl_debug_queue *q = ((xl_gl_context *)handle)->debug;
    if (!q) return 0;
    debug_lock();
    uint64_t result = dropped ? q->dropped : q->count;
    debug_unlock();
    return result;
#else
    (void)handle; (void)dropped;
    return 0;
#endif
}

XL_EXPORT void xl_gl_debug_pop(void *handle, void **data, unsigned int *source, unsigned int *type,
                               unsigned int *id, unsigned int *severity, int *size, int *length)
{
    *data = NULL;
    *source = *type = *id = *severity = 0;
    *size = *length = 0;
#ifdef GL_VERSION_4_3
    xl_debug_queue *q = ((xl_gl_context *)handle)->debug;
    if (!q) return;
    /* Only the owning thread consumes entries. Producers never overwrite a
     * full queue, so the head stays immutable while the copy is allocated. */
    debug_lock();
    if (!q->count) {
        debug_unlock();
        return;
    }
    size_t slot = q->head;
    xl_debug_record record = q->entries[slot];
    debug_unlock();
    *size = record.size;
    *length = (unsigned int)record.size > q->width ? (int)q->width : record.size;
    *data = malloc(*length ? (size_t)*length : 1);
    if (!*data) {
        *length = -1;
        return;
    }
    if (*length) memcpy(*data, q->messages + slot * q->width, (size_t)*length);
    *source = record.source;
    *type = record.type;
    *id = record.id;
    *severity = record.severity;
    debug_lock();
    q->head = (q->head + 1) % q->capacity;
    --q->count;
    debug_unlock();
#else
    (void)handle;
#endif
}
