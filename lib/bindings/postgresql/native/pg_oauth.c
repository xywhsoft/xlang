#include "pg_oauth.h"
#include "pg_hook_scope.h"

#include <libpq-fe.h>
#include <limits.h>

#ifdef _WIN32
typedef uintptr_t oauth_socket;
#define OAUTH_SOCKET_MAX (UINTPTR_MAX - 1)
#else
typedef int oauth_socket;
#define OAUTH_SOCKET_MAX INT_MAX
#endif

_Static_assert(PQAUTHDATA_PROMPT_OAUTH_DEVICE == 0 && PQAUTHDATA_OAUTH_BEARER_TOKEN == 1,
               "libpq authentication data enum");

typedef struct {
    xl_pg_hook_scope base;
    xl_pg_oauth_handler handler;
} auth_scope;

typedef struct {
    char *token;
    size_t token_length;
    xl_pg_oauth_flow flow;
    xl_pg_callback_owner owner;
    void *user;
} managed_request;

enum { OAUTH_INITIAL, OAUTH_POLL, OAUTH_CLEANUP };

struct xl_pg_oauth_view {
    PGauthData kind;
    PGconn *connection;
    void *data;
    int phase;
    oauth_socket poll_socket;
    bool has_poll_socket;
    bool used_default;
};

static int dispatch_auth_data(PGauthData kind, PGconn *connection, void *data);
static void release_request(PGconn *connection, PGoauthBearerRequest *request);

static xl_pg_hook_address get_auth_hook(void)
{
    return (xl_pg_hook_address)PQgetAuthDataHook();
}

static void set_auth_hook(xl_pg_hook_address value)
{
    PQsetAuthDataHook((PQauthDataHook_type)value);
}

static xl_pg_hook_registry scopes = {
    .lock = ATOMIC_FLAG_INIT,
    .get = get_auth_hook,
    .set = set_auth_hook,
    .dispatch = (xl_pg_hook_address)dispatch_auth_data,
};

static PGpromptOAuthDevice *prompt_for(xl_pg_oauth_view *view)
{
    return view->kind == PQAUTHDATA_PROMPT_OAUTH_DEVICE ? view->data : NULL;
}

static PGoauthBearerRequest *request_for(xl_pg_oauth_view *view)
{
    return view->kind == PQAUTHDATA_OAUTH_BEARER_TOKEN ? view->data : NULL;
}

static void free_token(managed_request *managed)
{
    if (!managed->token)
        return;
    volatile char *data = managed->token;
    for (size_t i = 0; i < managed->token_length; ++i)
        data[i] = 0;
    free(managed->token);
}

static void release_request(PGconn *connection, PGoauthBearerRequest *request)
{
    managed_request *managed = request->user;
    if (managed->flow) {
        xl_pg_oauth_view view = {
            .kind = PQAUTHDATA_OAUTH_BEARER_TOKEN, .connection = connection,
            .data = request, .phase = OAUTH_CLEANUP,
        };
        managed->flow(&view, 1, managed->user);
        managed->owner.Drop(managed->user);
    }
    free_token(managed);
    free(managed);
    request->token = NULL;
    request->async = NULL;
    request->cleanup = NULL;
    request->user = NULL;
}

static managed_request *own_request(PGoauthBearerRequest *request)
{
    if (request->cleanup == release_request)
        return request->user;
    if (request->user || request->async || request->cleanup || request->token)
        return NULL;
    managed_request *managed = calloc(1, sizeof(*managed));
    if (managed) {
        request->user = managed;
        request->cleanup = release_request;
    }
    return managed;
}

static PostgresPollingStatusType poll_request(PGconn *connection, PGoauthBearerRequest *request,
                                              oauth_socket *socket)
{
    managed_request *managed = request->user;
    xl_pg_oauth_view view = {.kind = PQAUTHDATA_OAUTH_BEARER_TOKEN, .connection = connection,
                              .data = request, .phase = OAUTH_POLL};
    int status = managed->flow(&view, 0, managed->user);
    switch (status) {
    case PGRES_POLLING_READING:
    case PGRES_POLLING_WRITING:
        if (!view.has_poll_socket)
            return PGRES_POLLING_FAILED;
        *socket = view.poll_socket;
        return (PostgresPollingStatusType)status;
    case PGRES_POLLING_OK:
        return request->token ? PGRES_POLLING_OK : PGRES_POLLING_FAILED;
    default:
        return PGRES_POLLING_FAILED;
    }
}

static int invoke_auth_scope(auth_scope *scope, PGauthData kind, PGconn *connection, void *data)
{
    xl_pg_oauth_view view = {.kind = kind, .connection = connection, .data = data};
    int status = scope->handler(&view, scope->base.user);
    if (status != 0)
        return status;

    PGoauthBearerRequest *request = request_for(&view);
    if (request && request->cleanup == release_request)
        release_request(connection, request);
    if (view.used_default)
        return status;

    PQauthDataHook_type previous = (PQauthDataHook_type)scope->base.previous_hook;
    if (previous == dispatch_auth_data) {
        auth_scope *parent = (auth_scope *)scope->base.previous;
        return parent ? invoke_auth_scope(parent, kind, connection, data)
                      : PQdefaultAuthDataHook(kind, connection, data);
    }
    return previous ? previous(kind, connection, data) : PQdefaultAuthDataHook(kind, connection, data);
}

static int dispatch_auth_data(PGauthData kind, PGconn *connection, void *data)
{
    auth_scope *scope = (auth_scope *)xl_pg_hook_acquire(&scopes);
    if (!scope)
        return PQdefaultAuthDataHook(kind, connection, data);
    int status = invoke_auth_scope(scope, kind, connection, data);
    xl_pg_hook_release(&scopes, &scope->base);
    return status;
}

void *xl_pg_get_auth_data_hook(void)
{
    return xl_pg_hook_get_raw(&scopes);
}

int xl_pg_set_auth_data_hook(void *hook)
{
    return xl_pg_hook_set_raw(&scopes, hook);
}

int xl_pg_default_auth_data_hook(int kind, void *connection, void *data)
{
    return PQdefaultAuthDataHook((PGauthData)kind, connection, data);
}

int xl_pg_begin_auth_data_scope(xl_pg_oauth_handler handler, void *user,
                                const xl_pg_callback_owner *owner, void **result)
{
    *result = NULL;
    if (!handler)
        return 0;
    auth_scope *scope = malloc(sizeof(*scope));
    if (!scope)
        return 0;
    scope->handler = handler;
    if (!xl_pg_hook_push(&scopes, &scope->base, owner, user))
        return 0;
    *result = &scope->base;
    return 1;
}

int xl_pg_end_auth_data_scope(void *scope)
{
    return xl_pg_hook_pop(&scopes, scope);
}

int xl_pg_oauth_kind(xl_pg_oauth_view *view)
{
    return view->kind;
}

const char *xl_pg_oauth_verification_uri(xl_pg_oauth_view *view)
{
    PGpromptOAuthDevice *prompt = prompt_for(view);
    return prompt ? prompt->verification_uri : NULL;
}

const char *xl_pg_oauth_user_code(xl_pg_oauth_view *view)
{
    PGpromptOAuthDevice *prompt = prompt_for(view);
    return prompt ? prompt->user_code : NULL;
}

const char *xl_pg_oauth_verification_uri_complete(xl_pg_oauth_view *view)
{
    PGpromptOAuthDevice *prompt = prompt_for(view);
    return prompt ? prompt->verification_uri_complete : NULL;
}

int xl_pg_oauth_expires_in(xl_pg_oauth_view *view)
{
    PGpromptOAuthDevice *prompt = prompt_for(view);
    return prompt ? prompt->expires_in : -1;
}

const char *xl_pg_oauth_openid_configuration(xl_pg_oauth_view *view)
{
    PGoauthBearerRequest *request = request_for(view);
    return request ? request->openid_configuration : NULL;
}

const char *xl_pg_oauth_scope(xl_pg_oauth_view *view)
{
    PGoauthBearerRequest *request = request_for(view);
    return request ? request->scope : NULL;
}

void *xl_pg_oauth_conninfo(xl_pg_oauth_view *view)
{
    return PQconninfo(view->connection);
}

int xl_pg_oauth_connection_socket(xl_pg_oauth_view *view)
{
    return PQsocket(view->connection);
}

int xl_pg_oauth_use_default(xl_pg_oauth_view *view)
{
    if (view->phase != OAUTH_INITIAL)
        return -1;
    view->used_default = true;
    return PQdefaultAuthDataHook(view->kind, view->connection, view->data);
}

int xl_pg_oauth_set_token(xl_pg_oauth_view *view, const char *data, size_t length)
{
    PGoauthBearerRequest *request = request_for(view);
    if (!request || view->phase == OAUTH_CLEANUP || !data || !length || length == SIZE_MAX)
        return 0;
    for (size_t i = 0; i < length; ++i)
        if ((unsigned char)data[i] <= 0x20 || (unsigned char)data[i] >= 0x7f)
            return 0;

    char *token = malloc(length + 1);
    if (!token)
        return 0;
    memcpy(token, data, length);
    token[length] = '\0';
    managed_request *managed = own_request(request);
    if (!managed) {
        managed_request temporary = {.token = token, .token_length = length};
        free_token(&temporary);
        return 0;
    }
    free_token(managed);
    managed->token = token;
    managed->token_length = length;
    request->token = token;
    return 1;
}

int xl_pg_oauth_set_poll_socket(xl_pg_oauth_view *view, uint64_t value)
{
    if (view->phase != OAUTH_POLL || value > OAUTH_SOCKET_MAX)
        return 0;
    view->poll_socket = (oauth_socket)value;
    view->has_poll_socket = true;
    return 1;
}

int xl_pg_oauth_start_flow(xl_pg_oauth_view *view, xl_pg_oauth_flow flow,
                           void *user, const xl_pg_callback_owner *owner)
{
    PGoauthBearerRequest *request = request_for(view);
    if (!request || view->phase != OAUTH_INITIAL || request->async || request->token ||
        !flow || !user || !owner || !owner->Hold || !owner->Drop || !owner->Hold(user))
        return 0;
    managed_request *managed = own_request(request);
    if (!managed) {
        owner->Drop(user);
        return 0;
    }
    managed->flow = flow;
    managed->owner = *owner;
    managed->user = user;
    request->async = poll_request;
    return 1;
}
