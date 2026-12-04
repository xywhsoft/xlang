#include "xlang_xoauth2_client.h"
#include <string.h>

typedef struct XL6Xoauth2Client {
    xoauth2client client;
    xoauth2httpxrt* http;
    size_t textBytes;
} XL6Xoauth2Client;

static void xl6Xoauth2FreeClient(XL6Xoauth2Client* owner)
{
    xoauth2ClientUnit(&owner->client);
    xrtSecureZero(owner + 1, owner->textBytes);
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
    .callAlignment = 1,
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

int xl6Xoauth2CreateClient(const xoauth2config* config, xoauth2client** output)
{
    *output = NULL;
    /* The C client borrows its configuration. Copy each present string once,
     * into the same allocation as the client, and keep null distinct. */
    xoauth2config owned = *config;
    const char** fields[] = {
        &owned.AuthorizeUrl, &owned.TokenUrl, &owned.UserInfoUrl, &owned.JwksUrl,
        &owned.Issuer, &owned.ClientId, &owned.ClientSecret, &owned.RedirectUri,
        &owned.Scope
    };
    size_t lengths[sizeof(fields) / sizeof(fields[0])] = {0};
    size_t bytes = sizeof(XL6Xoauth2Client);
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        if (*fields[i] == NULL) continue;
        size_t length = strlen(*fields[i]);
        if (length >= SIZE_MAX - bytes) {
            xrtSetErrorInfo(XERR_RANGE, "xrt.oauth2", XOAUTH2_ERROR_ARGUMENT,
                "OAuth2 configuration strings exceed the allocation range");
            return -1;
        }
        lengths[i] = length + 1;
        bytes += lengths[i];
    }
    XL6Xoauth2Client* owner = xrtCalloc(1, bytes);
    if (owner == NULL) return -1;
    owner->textBytes = bytes - sizeof(*owner);
    char* text = (char*)(owner + 1);
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        if (lengths[i] == 0) continue;
        memcpy(text, *fields[i], lengths[i]);
        *fields[i] = text;
        text += lengths[i];
    }
    xoauth2UseCustom(&owner->client, &owned);
    *output = &owner->client;
    return 0;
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
