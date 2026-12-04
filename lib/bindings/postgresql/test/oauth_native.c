#include "pg_oauth.h"

#include <libpq-fe.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
typedef uintptr_t native_socket;
static const uint64_t alternate = UINT64_C(0x100000087);
#else
typedef int native_socket;
static const uint64_t alternate = 135;
#endif

typedef struct {
    unsigned holds;
    unsigned drops;
    unsigned polls;
    unsigned cleanups;
    bool reject_hold;
    bool missing_socket;
} test_state;

static bool hold(const void *user)
{
    test_state *state = (test_state *)user;
    if (state->reject_hold)
        return false;
    ++state->holds;
    return true;
}

static bool drop(const void *user)
{
    test_state *state = (test_state *)user;
    ++state->drops;
    return true;
}

static const xl_pg_callback_owner owner = {{0}, hold, drop};

static int previous_hook(PGauthData kind, PGconn *connection, void *data)
{
    (void)connection;
    (void)data;
    assert(kind == PQAUTHDATA_PROMPT_OAUTH_DEVICE);
    return 7;
}

static int prompt_hook(xl_pg_oauth_view *view, void *user)
{
    (void)user;
    assert(xl_pg_oauth_kind(view) == PQAUTHDATA_PROMPT_OAUTH_DEVICE);
    assert(strcmp(xl_pg_oauth_verification_uri(view), "https://issuer.invalid/verify") == 0);
    assert(strcmp(xl_pg_oauth_user_code(view), "TEST-CODE") == 0);
    assert(xl_pg_oauth_expires_in(view) == 600);
    assert(xl_pg_oauth_openid_configuration(view) == NULL);
    assert(xl_pg_oauth_scope(view) == NULL);
    assert(!xl_pg_oauth_set_token(view, "unused", 6));
    if (xl_pg_oauth_verification_uri_complete(view)) {
        assert(strcmp(xl_pg_oauth_verification_uri_complete(view),
                      "https://issuer.invalid/verify?code=TEST-CODE") == 0);
        return xl_pg_oauth_use_default(view);
    }
    return 0;
}

static int flow(xl_pg_oauth_view *view, int cleanup, void *user)
{
    test_state *state = user;
    assert(xl_pg_oauth_kind(view) == PQAUTHDATA_OAUTH_BEARER_TOKEN);
    if (cleanup) {
        ++state->cleanups;
        assert(!xl_pg_oauth_set_token(view, "unused", 6));
        assert(!xl_pg_oauth_set_poll_socket(view, alternate));
        return 0;
    }
    ++state->polls;
    assert(xl_pg_oauth_use_default(view) == -1);
    if (state->missing_socket)
        return PGRES_POLLING_READING;
    if (state->polls == 2) {
        assert(!xl_pg_oauth_set_poll_socket(view, UINT64_MAX));
        assert(xl_pg_oauth_set_poll_socket(view, alternate));
        return PGRES_POLLING_WRITING;
    }
    assert(xl_pg_oauth_set_token(view, "fixture", 7));
    return PGRES_POLLING_OK;
}

static int token_hook(xl_pg_oauth_view *view, void *user)
{
    test_state *state = user;
    assert(xl_pg_oauth_kind(view) == PQAUTHDATA_OAUTH_BEARER_TOKEN);
    assert(strcmp(xl_pg_oauth_openid_configuration(view), "https://issuer.invalid/discover") == 0);
    assert(strcmp(xl_pg_oauth_scope(view), "fixture") == 0);
    assert(xl_pg_oauth_verification_uri(view) == NULL);
    assert(xl_pg_oauth_expires_in(view) == -1);
    assert(!xl_pg_oauth_set_token(view, "fixture\0extra", 13));
    assert(!xl_pg_oauth_set_poll_socket(view, alternate));
    state->reject_hold = true;
    assert(!xl_pg_oauth_start_flow(view, flow, state, &owner));
    state->reject_hold = false;
    assert(xl_pg_oauth_start_flow(view, flow, state, &owner));
    assert(!xl_pg_oauth_start_flow(view, flow, state, &owner));
    return 1;
}

static void *hook_pointer(PQauthDataHook_type hook)
{
    void *opaque = NULL;
    _Static_assert(sizeof(opaque) == sizeof(hook), "libpq hook pointer width");
    memcpy(&opaque, &hook, sizeof(opaque));
    return opaque;
}

int main(void)
{
    void *original = xl_pg_get_auth_data_hook();
    void *previous = hook_pointer(previous_hook);
    assert(xl_pg_default_auth_data_hook(PQAUTHDATA_PROMPT_OAUTH_DEVICE, NULL, NULL) == 0);
    assert(xl_pg_set_auth_data_hook(previous) && PQgetAuthDataHook() == previous_hook);
    assert(xl_pg_get_auth_data_hook() == previous);
    test_state prompt_state = {0};
    void *scope = NULL;
    assert(xl_pg_begin_auth_data_scope(prompt_hook, &prompt_state, &owner, &scope));
    assert(!xl_pg_set_auth_data_hook(original));
    PGpromptOAuthDevice prompt = {
        .verification_uri = "https://issuer.invalid/verify",
        .user_code = "TEST-CODE",
        .expires_in = 600,
    };
    PQauthDataHook_type dispatch = PQgetAuthDataHook();
    assert(dispatch(PQAUTHDATA_PROMPT_OAUTH_DEVICE, NULL, &prompt) == 7);
    prompt.verification_uri_complete = "https://issuer.invalid/verify?code=TEST-CODE";
    assert(dispatch(PQAUTHDATA_PROMPT_OAUTH_DEVICE, NULL, &prompt) == 0);
    assert(xl_pg_end_auth_data_scope(scope));
    assert(prompt_state.holds == 1 && prompt_state.drops == 1 && PQgetAuthDataHook() == previous_hook);

    test_state bearer_state = {.missing_socket = true};
    assert(xl_pg_begin_auth_data_scope(token_hook, &bearer_state, &owner, &scope));
    PGoauthBearerRequest request = {
        .openid_configuration = "https://issuer.invalid/discover",
        .scope = "fixture",
    };
    assert(dispatch(PQAUTHDATA_OAUTH_BEARER_TOKEN, NULL, &request) == 1);
    assert(xl_pg_end_auth_data_scope(scope));
    assert(bearer_state.holds == 2 && bearer_state.drops == 1 && PQgetAuthDataHook() == previous_hook);
    native_socket socket = 42;
    assert(request.async(NULL, &request, &socket) == PGRES_POLLING_FAILED && socket == 42);
    bearer_state.missing_socket = false;
    assert(request.async(NULL, &request, &socket) == PGRES_POLLING_WRITING);
    assert((uint64_t)socket == alternate);
    assert(request.async(NULL, &request, &socket) == PGRES_POLLING_OK);
    assert(strcmp(request.token, "fixture") == 0);
    request.cleanup(NULL, &request);
    assert(bearer_state.drops == 2 && bearer_state.cleanups == 1);
    assert(!request.token && !request.user && !request.cleanup && !request.async);
    assert(xl_pg_set_auth_data_hook(original) && xl_pg_get_auth_data_hook() == original);
    puts("PostgreSQL native OAuth callback ownership ok");
    return 0;
}
