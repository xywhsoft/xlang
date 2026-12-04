#include "pg_credentials.h"

#include <libpq-fe.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *password;
    size_t length;
    unsigned holds;
    unsigned drops;
    unsigned calls;
    bool reject_hold;
    bool mismatch;
    bool close_during_call;
    void *scope;
} hook_state;

static bool hold(const void *user)
{
    hook_state *state = (hook_state *)user;
    if (state->reject_hold)
        return false;
    ++state->holds;
    return true;
}

static bool drop(const void *user)
{
    hook_state *state = (hook_state *)user;
    ++state->drops;
    return true;
}

static int foreign_hook(char *buffer, int capacity, PGconn *connection)
{
    (void)connection;
    if (capacity < 2)
        return 0;
    buffer[0] = 'R';
    buffer[1] = '\0';
    return 1;
}

static void *opaque_hook(PQsslKeyPassHook_OpenSSL_type hook)
{
    void *opaque = NULL;
    _Static_assert(sizeof(opaque) == sizeof(hook), "libpq SSL hook pointer width");
    memcpy(&opaque, &hook, sizeof(opaque));
    return opaque;
}

static int managed_hook(xl_pg_ssl_password_view *view, void *user)
{
    hook_state *state = user;
    ++state->calls;
    assert(xl_pg_ssl_password_capacity(view) > 0);
    if (state->close_during_call) {
        assert(xl_pg_end_ssl_password_scope(state->scope) == 1);
        assert(state->drops == 0);
    }
    int written = xl_pg_ssl_password_write(view, state->password, state->length);
    return state->mismatch ? written + 1 : written;
}

int main(void)
{
    const xl_pg_callback_owner owner = {{0}, hold, drop};
    void *original = xl_pg_get_ssl_password_hook();
    void *raw = opaque_hook(foreign_hook);
    assert(xl_pg_set_ssl_password_hook(raw) == 1);
    assert(xl_pg_get_ssl_password_hook() == raw);
    assert(PQgetSSLKeyPassHook_OpenSSL() == foreign_hook);

    hook_state refused = {.reject_hold = true};
    void *scope = raw;
    assert(xl_pg_begin_ssl_password_scope(managed_hook, &refused, &owner, &scope) == 0);
    assert(scope == NULL && refused.holds == 0 && refused.drops == 0);
    assert(xl_pg_get_ssl_password_hook() == raw);

    hook_state outer = {.password = "abc", .length = 3};
    hook_state inner = {.password = "xy", .length = 2};
    assert(xl_pg_begin_ssl_password_scope(managed_hook, &outer, &owner, &outer.scope) == 1);
    PQsslKeyPassHook_OpenSSL_type call = PQgetSSLKeyPassHook_OpenSSL();
    assert(call && call != foreign_hook);
    assert(xl_pg_set_ssl_password_hook(original) == 0);
    char buffer[5] = {'_', '_', '_', '_', 'Z'};
    assert(call(buffer, 4, NULL) == 3);
    assert(memcmp(buffer, "abc\0Z", 5) == 0);
    assert(call(buffer, 1, NULL) == 0 && buffer[0] == '\0' && buffer[1] == 'b');
    assert(call(buffer, 0, NULL) == 0);
    assert(outer.calls == 2);

    assert(xl_pg_begin_ssl_password_scope(managed_hook, &inner, &owner, &inner.scope) == 1);
    assert(PQgetSSLKeyPassHook_OpenSSL() == call);
    assert(xl_pg_end_ssl_password_scope(outer.scope) == 0 && outer.drops == 0);
    assert(call(buffer, 4, NULL) == 2 && strcmp(buffer, "xy") == 0);
    inner.mismatch = true;
    assert(call(buffer, 4, NULL) == 0 && buffer[0] == '\0');
    inner.mismatch = false;
    inner.password = "a\0b";
    inner.length = 3;
    assert(call(buffer, 4, NULL) == 0 && buffer[0] == '\0');
    assert(inner.calls == 3 && buffer[4] == 'Z');
    assert(xl_pg_end_ssl_password_scope(inner.scope) == 1);
    assert(inner.holds == 1 && inner.drops == 1);

    outer.close_during_call = true;
    assert(call(buffer, 4, NULL) == 3 && strcmp(buffer, "abc") == 0);
    assert(outer.calls == 3 && outer.holds == 1 && outer.drops == 1);
    assert(xl_pg_get_ssl_password_hook() == raw);
    assert(PQgetSSLKeyPassHook_OpenSSL()(buffer, 4, NULL) == 1 && strcmp(buffer, "R") == 0);
    assert(xl_pg_set_ssl_password_hook(original) == 1);
    assert(xl_pg_get_ssl_password_hook() == original);

    assert(xl_pg_default_ssl_password(NULL, buffer, 0) == 0 && buffer[0] == 'R');
    assert(xl_pg_default_ssl_password(NULL, buffer, 1) == 0 && buffer[0] == '\0');
    assert(buffer[4] == 'Z');
    puts("PostgreSQL native credential hook ownership ok");
    return 0;
}
