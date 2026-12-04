#include "pg_credentials.h"
#include "pg_hook_scope.h"

#include <libpq-fe.h>
#include <limits.h>

struct xl_pg_ssl_password_view {
    PGconn *connection;
    char *buffer;
    int capacity;
    int written;
};

typedef struct {
    xl_pg_hook_scope base;
    xl_pg_ssl_password_handler handler;
} key_scope;

static int dispatch_ssl_password(char *buffer, int capacity, PGconn *connection);

static xl_pg_hook_address get_ssl_password_hook(void)
{
    return (xl_pg_hook_address)PQgetSSLKeyPassHook_OpenSSL();
}

static void set_ssl_password_hook(xl_pg_hook_address hook)
{
    PQsetSSLKeyPassHook_OpenSSL((PQsslKeyPassHook_OpenSSL_type)hook);
}

static xl_pg_hook_registry scopes = {
    .lock = ATOMIC_FLAG_INIT,
    .get = get_ssl_password_hook,
    .set = set_ssl_password_hook,
    .dispatch = (xl_pg_hook_address)dispatch_ssl_password,
};

static int dispatch_ssl_password(char *buffer, int capacity, PGconn *connection)
{
    if (!buffer || capacity <= 0)
        return 0;
    key_scope *scope = (key_scope *)xl_pg_hook_acquire(&scopes);
    if (!scope)
        return PQdefaultSSLKeyPassHook_OpenSSL(buffer, capacity, connection);

    buffer[0] = '\0';
    xl_pg_ssl_password_view view = {connection, buffer, capacity, 0};
    int written = scope->handler(&view, scope->base.user);
    if (written <= 0 || written != view.written) {
        buffer[0] = '\0';
        written = 0;
    }

    xl_pg_hook_release(&scopes, &scope->base);
    return written;
}

int xl_pg_begin_ssl_password_scope(xl_pg_ssl_password_handler handler, void *user,
                                   const xl_pg_callback_owner *owner, void **result)
{
    *result = NULL;
    if (!handler)
        return 0;
    key_scope *scope = malloc(sizeof(*scope));
    if (!scope)
        return 0;
    scope->handler = handler;
    if (!xl_pg_hook_push(&scopes, &scope->base, owner, user))
        return 0;
    *result = &scope->base;
    return 1;
}

int xl_pg_end_ssl_password_scope(void *value)
{
    return xl_pg_hook_pop(&scopes, value);
}

void *xl_pg_get_ssl_password_hook(void)
{
    return xl_pg_hook_get_raw(&scopes);
}

int xl_pg_set_ssl_password_hook(void *opaque)
{
    return xl_pg_hook_set_raw(&scopes, opaque);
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
