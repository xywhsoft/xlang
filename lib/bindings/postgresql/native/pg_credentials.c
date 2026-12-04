#include "pg_credentials.h"

#include <libpq-fe.h>
#include <limits.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

struct xl_pg_ssl_password_view {
    PGconn *connection;
    char *buffer;
    int capacity;
    int written;
};

typedef struct key_scope {
    struct key_scope *previous;
    PQsslKeyPassHook_OpenSSL_type previous_hook;
    const void *thread;
    size_t references;
    xl_pg_ssl_password_handler handler;
    xl_pg_callback_owner owner;
    void *user;
} key_scope;

static atomic_flag scopes_lock = ATOMIC_FLAG_INIT;
static key_scope *active_scope;
static _Thread_local unsigned char scope_thread;

static void lock_scopes(void)
{
    while (atomic_flag_test_and_set_explicit(&scopes_lock, memory_order_acquire)) {
    }
}

static void unlock_scopes(void)
{
    atomic_flag_clear_explicit(&scopes_lock, memory_order_release);
}

static void destroy_scope(key_scope *scope)
{
    scope->owner.Drop(scope->user);
    free(scope);
}

static int dispatch_ssl_password(char *buffer, int capacity, PGconn *connection)
{
    if (!buffer || capacity <= 0)
        return 0;
    lock_scopes();
    key_scope *scope = active_scope;
    if (scope)
        ++scope->references;
    unlock_scopes();
    if (!scope)
        return PQdefaultSSLKeyPassHook_OpenSSL(buffer, capacity, connection);

    buffer[0] = '\0';
    xl_pg_ssl_password_view view = {connection, buffer, capacity, 0};
    int written = scope->handler(&view, scope->user);
    if (written <= 0 || written != view.written) {
        buffer[0] = '\0';
        written = 0;
    }

    lock_scopes();
    bool last = --scope->references == 0;
    unlock_scopes();
    if (last)
        destroy_scope(scope);
    return written;
}

int xl_pg_begin_ssl_password_scope(xl_pg_ssl_password_handler handler, void *user,
                                   const xl_pg_callback_owner *owner, void **result)
{
    *result = NULL;
    if (!handler || !user || !owner || !owner->Hold || !owner->Drop)
        return 0;
    key_scope *scope = malloc(sizeof(*scope));
    if (!scope)
        return 0;
    if (!owner->Hold(user)) {
        free(scope);
        return 0;
    }
    *scope = (key_scope){.thread = &scope_thread, .references = 1,
                        .handler = handler, .owner = *owner, .user = user};

    lock_scopes();
    if (active_scope && active_scope->thread != &scope_thread) {
        unlock_scopes();
        destroy_scope(scope);
        return 0;
    }
    scope->previous = active_scope;
    scope->previous_hook = PQgetSSLKeyPassHook_OpenSSL();
    active_scope = scope;
    if (scope->previous_hook != dispatch_ssl_password)
        PQsetSSLKeyPassHook_OpenSSL(dispatch_ssl_password);
    unlock_scopes();
    *result = scope;
    return 1;
}

int xl_pg_end_ssl_password_scope(void *value)
{
    key_scope *scope = value;
    lock_scopes();
    if (!scope || scope != active_scope || scope->thread != &scope_thread) {
        unlock_scopes();
        return 0;
    }
    active_scope = scope->previous;
    if (scope->previous_hook != dispatch_ssl_password && PQgetSSLKeyPassHook_OpenSSL() == dispatch_ssl_password)
        PQsetSSLKeyPassHook_OpenSSL(scope->previous_hook);
    bool last = --scope->references == 0;
    unlock_scopes();
    if (last)
        destroy_scope(scope);
    return 1;
}

void *xl_pg_get_ssl_password_hook(void)
{
    lock_scopes();
    PQsslKeyPassHook_OpenSSL_type hook = PQgetSSLKeyPassHook_OpenSSL();
    unlock_scopes();
    void *opaque = NULL;
    _Static_assert(sizeof(hook) == sizeof(opaque), "libpq SSL hook pointer width");
    memcpy(&opaque, &hook, sizeof(opaque));
    return opaque;
}

int xl_pg_set_ssl_password_hook(void *opaque)
{
    PQsslKeyPassHook_OpenSSL_type hook = NULL;
    _Static_assert(sizeof(hook) == sizeof(opaque), "libpq SSL hook pointer width");
    memcpy(&hook, &opaque, sizeof(hook));
    lock_scopes();
    if (active_scope) {
        unlock_scopes();
        return 0;
    }
    PQsetSSLKeyPassHook_OpenSSL(hook);
    unlock_scopes();
    return 1;
}

int xl_pg_default_ssl_password(void *connection, char *buffer, size_t capacity)
{
    if (!buffer || capacity == 0 || capacity > INT_MAX)
        return 0;
    return PQdefaultSSLKeyPassHook_OpenSSL(buffer, (int)capacity, connection);
}

int xl_pg_ssl_password_capacity(xl_pg_ssl_password_view *view)
{
    return view->capacity;
}

int xl_pg_ssl_password_write(xl_pg_ssl_password_view *view, const char *data, size_t length)
{
    view->written = 0;
    if (!data || length == 0 || length >= (size_t)view->capacity || memchr(data, '\0', length)) {
        view->buffer[0] = '\0';
        return 0;
    }
    memcpy(view->buffer, data, length);
    view->buffer[length] = '\0';
    view->written = (int)length;
    return view->written;
}

int xl_pg_ssl_password_use_default(xl_pg_ssl_password_view *view)
{
    view->written = PQdefaultSSLKeyPassHook_OpenSSL(view->buffer, view->capacity, view->connection);
    return view->written;
}

void *xl_pg_ssl_password_conninfo(xl_pg_ssl_password_view *view)
{
    return PQconninfo(view->connection);
}

void *xl_pg_encrypt_password(void *connection, const char *password,
                             const char *user, const char *algorithm, int has_algorithm)
{
    return PQencryptPasswordConn(connection, password, user, has_algorithm ? algorithm : NULL);
}
