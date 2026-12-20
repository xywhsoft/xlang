#include "xlang_xoauth2_client.h"
#include <string.h>
#include <__xl_runtime/xl_foreign_error.h>

typedef struct XL6Xoauth2Client {
    xoauth2client client;
    xoauth2httpxrt* http;
    char* text;
    size_t capacity;
    size_t used;
    XL6Xoauth2HttpOwner callback;
    XL6Xoauth2HttpHandler handler;
    void* data;
    bool inCallback;
} XL6Xoauth2Client;
/* A synchronous handler must not reconfigure, recursively call, or free the
 * client while native code is using its configuration and login state. */
static bool beginClientCall(void* raw, void* storage)
{
    XL6Xoauth2Client* owner = raw;
    if (owner->inCallback) {
        xrtSetErrorKind(XERR_STATE);
        return false;
    }
    ((XL6Xoauth2ClientScope*)storage)->admitted = true;
    return true;
}

static bool endClientCall(void* storage)
{
    return ((XL6Xoauth2ClientScope*)storage)->admitted;
}

static bool traceClient(const void* raw, XL6_ModuleOwnershipVisit visit, void* context)
{
    const XL6Xoauth2Client* owner = raw;
    return !owner->handler || visit(owner->callback.reference, context);
}

static void clearHandler(XL6Xoauth2Client* owner)
{
    if (!owner->handler) return;
    XL6Xoauth2HttpOwner saved = owner->callback;
    owner->client.Config.Http = NULL;
    owner->client.Config.HttpContext = NULL;
    owner->handler = NULL;
    owner->data = NULL;
    owner->callback = (XL6Xoauth2HttpOwner){0};
    (void)saved.Drop(saved.reference.Data);
}

bool xl6Xoauth2Reply(XL6Xoauth2HttpRequest* request, int status, xstrview body)
{
    if (request->response || status < 100 || status > 599 || body.Size == SIZE_MAX ||
        (body.Size && memchr(body.Data, 0, body.Size))) return false;
    char* response = xrtMalloc(body.Size + 1);
    if (!response) return false;
    if (body.Size) memcpy(response, body.Data, body.Size);
    response[body.Size] = 0;
    request->response = response;
    request->status = status;
    return true;
}

static bool invokeHttp(const char* method, const char* url, const char* body, const char* authorization,
                       char** response, int* status, void* raw)
{
    XL6Xoauth2Client* owner = raw;
    XL6Xoauth2HttpRequest request = {method, url, body, authorization, NULL, 0};
    *response = NULL;
    *status = 0;
    xl6_error_scope scope = {0};
    if (!xl6ErrorScopeBegin(&scope)) return false;
    owner->inCallback = true;
    owner->handler(&request, owner->data);
    owner->inCallback = false;
    xl6_error_result result = xl6ErrorScopeEnd(&scope);
    if (!result.ok || !request.response) {
        if (request.response) {
            xrtSecureZero(request.response, strlen(request.response));
            xrtFree(request.response);
        }
        if (result.error) xrtSetErrorTake(result.error);
        return false;
    }
    *response = request.response;
    *status = request.status;
    return true;
}

bool xl6Xoauth2UseHttp(xoauth2client* client, XL6Xoauth2HttpHandler handler, void* data,
                       const XL6Xoauth2HttpOwner* callback)
{
    XL6Xoauth2Client* owner = (XL6Xoauth2Client*)client;
    if (!handler || !callback || !callback->Hold(callback->reference.Data)) return false;
    if (!xl6Xoauth2DetachHttp(client)) {
        (void)callback->Drop(callback->reference.Data);
        return false;
    }
    clearHandler(owner);
    owner->callback = *callback;
    owner->handler = handler;
    owner->data = data;
    client->Config.Http = invokeHttp;
    client->Config.HttpContext = owner;
    return true;
}

bool xl6Xoauth2StopHttp(xoauth2client* client)
{
    clearHandler((XL6Xoauth2Client*)client);
    return xl6Xoauth2DetachHttp(client);
}

void xl6Xoauth2ClientUnit(xoauth2client* client)
{
    XL6Xoauth2Client* owner = (XL6Xoauth2Client*)client;
    clearHandler(owner);
    xoauth2ClientUnit(client);
    if (owner->used) xrtSecureZero(owner->text, owner->used);
    owner->used = 0;
}

static void xl6Xoauth2FreeClient(XL6Xoauth2Client* owner)
{
    xl6Xoauth2ClientUnit(&owner->client);
    if (owner->text && owner->text != (char*)(owner + 1)) xrtFree(owner->text);
    xrtFree(owner);
}

bool xl6Xoauth2DetachHttp(xoauth2client* client)
{
    XL6Xoauth2Client* owner = (XL6Xoauth2Client*)client;
    if (owner->http == NULL) return true;
    /* Once retirement begins, XRT permits only cleanup on that transport. */
    client->Config.Http = NULL;
    client->Config.HttpContext = NULL;
    if (!xoauth2HttpXrtCleanup(owner->http)) return false;
    xoauth2HttpXrtDestroy(owner->http);
    owner->http = NULL;
    return true;
}

static bool xl6Xoauth2DestroyClient(void* raw)
{
    XL6Xoauth2Client* owner = raw;
    if (!xl6Xoauth2DetachHttp(&owner->client)) return false;
    xl6Xoauth2FreeClient(owner);
    return true;
}

static bool xl6Xoauth2DestroyToken(void* raw)
{
    xoauth2TokenFree(raw);
    return true;
}

const XL6_ForeignViewDescriptorV1 xl6Xoauth2ClientPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xoauth2.client",
    .watchAlignment = 1,
    .callBytes = sizeof(XL6Xoauth2ClientScope),
    .callAlignment = _Alignof(XL6Xoauth2ClientScope),
    .CallBegin = beginClientCall,
    .CallEnd = endClientCall,
    .TraceRaw = traceClient,
    .flags = XL6_FOREIGN_VIEW_DEFER_ACTIVE_DESTROY,
    .Destroy = xl6Xoauth2DestroyClient
};

const XL6_ForeignViewDescriptorV1 xl6Xoauth2TokenPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1),
    .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xoauth2.token",
    .watchAlignment = 1,
    .callAlignment = 1,
    .Destroy = xl6Xoauth2DestroyToken,
    .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

/* All source strings come from the current xlang call, never from the
 * client. Only the native preset may refer to previously owned endpoints.
 * Reserve space before changing a published owner so OOM keeps it usable. */
static XL6Xoauth2Client* xl6Xoauth2KeepText(XL6Xoauth2Client* owner, const char*** fields, size_t count)
{
    size_t lengths[9] = {0};
    size_t bytes = 0;
    if (count > sizeof(lengths) / sizeof(lengths[0])) return NULL;
    for (size_t i = 0; i < count; ++i) {
        if (*fields[i] == NULL) continue;
        size_t length = strlen(*fields[i]);
        if (length >= SIZE_MAX - sizeof(*owner) - bytes) {
            xrtSetErrorInfo(XERR_RANGE, "xrt.oauth2", XOAUTH2_ERROR_ARGUMENT,
                "OAuth2 configuration strings exceed the allocation range");
            return NULL;
        }
        lengths[i] = length + 1;
        bytes += lengths[i];
    }
    if (!owner) {
        owner = xrtCalloc(1, sizeof(*owner) + bytes);
        if (!owner) return NULL;
        owner->text = (char*)(owner + 1);
        owner->capacity = bytes;
    } else {
        char* text = owner->text;
        if (bytes > owner->capacity) {
            text = xrtMalloc(bytes);
            if (!text) return NULL;
        }
        if (owner->used) xrtSecureZero(owner->text, owner->used);
        if (text != owner->text) {
            if (owner->text && owner->text != (char*)(owner + 1)) xrtFree(owner->text);
            owner->text = text;
            owner->capacity = bytes;
        }
    }
    clearHandler(owner);
    owner->used = bytes;
    char* text = owner->text;
    for (size_t i = 0; i < count; ++i) {
        if (lengths[i] == 0) continue;
        memcpy(text, *fields[i], lengths[i]);
        *fields[i] = text;
        text += lengths[i];
    }
    return owner;
}

static XL6Xoauth2Client* xl6Xoauth2Configure(XL6Xoauth2Client* owner, const xoauth2config* config)
{
    xoauth2config owned = *config;
    const char** fields[] = {
        &owned.AuthorizeUrl, &owned.TokenUrl, &owned.UserInfoUrl, &owned.JwksUrl,
        &owned.Issuer, &owned.ClientId, &owned.ClientSecret, &owned.RedirectUri,
        &owned.Scope
    };
    owner = xl6Xoauth2KeepText(owner, fields, sizeof(fields) / sizeof(fields[0]));
    if (owner) xoauth2UseCustom(&owner->client, &owned);
    return owner;
}

int xl6Xoauth2NewClient(xoauth2client** output)
{
    *output = xrtCalloc(1, sizeof(XL6Xoauth2Client));
    return *output ? 0 : -1;
}

int xl6Xoauth2CreateClient(const xoauth2config* config, xoauth2client** output)
{
    XL6Xoauth2Client* owner = xl6Xoauth2Configure(NULL, config);
    *output = owner ? &owner->client : NULL;
    return owner ? 0 : -1;
}

bool xl6Xoauth2UseCustom(xoauth2client* client, const xoauth2config* config)
{
    return xl6Xoauth2Configure((XL6Xoauth2Client*)client, config) != NULL;
}

static bool xl6Xoauth2KeepPreset(xoauth2client* client, XL6Xoauth2Preset* args)
{
    /* The tenant is read synchronously. The other three inputs are borrowed. */
    const char** fields[] = { &args->id, &args->secret, &args->redirect };
    return xl6Xoauth2KeepText((XL6Xoauth2Client*)client, fields, 3) != NULL;
}

bool xl6Xoauth2UseGithub(xoauth2client* client, const XL6Xoauth2Preset* preset)
{
    XL6Xoauth2Preset args = *preset;
    if (!xl6Xoauth2KeepPreset(client, &args)) return false;
    xoauth2UseGithub(client, args.id, args.secret, args.redirect);
    return true;
}

bool xl6Xoauth2UseGoogle(xoauth2client* client, const XL6Xoauth2Preset* preset)
{
    XL6Xoauth2Preset args = *preset;
    if (!xl6Xoauth2KeepPreset(client, &args)) return false;
    xoauth2UseGoogle(client, args.id, args.secret, args.redirect);
    return true;
}

bool xl6Xoauth2UseWechat(xoauth2client* client, const XL6Xoauth2Preset* preset)
{
    XL6Xoauth2Preset args = *preset;
    if (!xl6Xoauth2KeepPreset(client, &args)) return false;
    xoauth2UseWechat(client, args.id, args.secret, args.redirect);
    return true;
}

bool xl6Xoauth2UseMicrosoft(xoauth2client* client, const XL6Xoauth2Preset* preset)
{
    XL6Xoauth2Preset args = *preset;
    if (!xl6Xoauth2KeepPreset(client, &args)) return false;
    xoauth2UseMicrosoft(client, args.id, args.secret, args.redirect, args.tenant);
    return client->Config.AuthorizeUrl != NULL;
}

void xl6Xoauth2RollbackClient(xoauth2client* client)
{
    /* An unpublished constructor result has not acquired an HTTP transport. */
    xl6Xoauth2FreeClient((XL6Xoauth2Client*)client);
}

int xl6Xoauth2AttachHttp(xoauth2client* client, const char* caPem, int64_t timeoutMs)
{
    XL6Xoauth2Client* owner = (XL6Xoauth2Client*)client;
    if (!xl6Xoauth2DetachHttp(client)) return -1;
    owner->http = xoauth2HttpXrtCreate(NULL, caPem, timeoutMs);
    if (owner->http == NULL) return -1;
    clearHandler(owner);
    client->Config.Http = xoauth2HttpXrt;
    client->Config.HttpContext = owner->http;
    return 0;
}

int xl6Xoauth2CompleteLogin(xoauth2client* client, const char* code,
    const char* state, xoauth2token** output)
{
    *output = xoauth2CompleteLogin(client, code, state);
    return *output != NULL ? 0 : -1;
}

int xl6Xoauth2Refresh(xoauth2client* client, const char* refreshToken, xoauth2token** output)
{
    *output = xoauth2Refresh(client, refreshToken);
    return *output != NULL ? 0 : -1;
}

int xl6Xoauth2HttpGet(xoauth2client* client, const char* url, const char* auth,
    char** body, size_t* length, int* status)
{
    *body = xoauth2HttpGet(client, url, auth, status);
    *length = *body != NULL ? strlen(*body) : 0;
    return *body != NULL ? 0 : -1;
}
