#ifndef XLANG_XOAUTH2_CLIENT_H
#define XLANG_XOAUTH2_CLIENT_H

#include "xlang_xoauth2.h"
#include <__xl_runtime/xl6_foreign_view.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const XL6_ForeignViewDescriptorV1 xl6Xoauth2ClientPolicy;
extern const XL6_ForeignViewDescriptorV1 xl6Xoauth2TokenPolicy;

typedef struct XL6Xoauth2Preset {
    const char* id;
    const char* secret;
    const char* redirect;
    const char* tenant;
} XL6Xoauth2Preset;

int xl6Xoauth2NewClient(xoauth2client** output);
void xl6Xoauth2ClientUnit(xoauth2client* client);
bool xl6Xoauth2UseGithub(xoauth2client* client, const XL6Xoauth2Preset* preset);
bool xl6Xoauth2UseGoogle(xoauth2client* client, const XL6Xoauth2Preset* preset);
bool xl6Xoauth2UseWechat(xoauth2client* client, const XL6Xoauth2Preset* preset);
bool xl6Xoauth2UseMicrosoft(xoauth2client* client, const XL6Xoauth2Preset* preset);
bool xl6Xoauth2UseCustom(xoauth2client* client, const xoauth2config* config);
int xl6Xoauth2CreateClient(const xoauth2config* config, xoauth2client** output);
void xl6Xoauth2RollbackClient(xoauth2client* client);
int xl6Xoauth2AttachHttp(xoauth2client* client, const char* caPem, int64_t timeoutMs);
bool xl6Xoauth2DetachHttp(xoauth2client* client);
int xl6Xoauth2CompleteLogin(xoauth2client* client, const char* code,
    const char* state, xoauth2token** output);
int xl6Xoauth2Refresh(xoauth2client* client, const char* refreshToken, xoauth2token** output);
int xl6Xoauth2HttpGet(xoauth2client* client, const char* url, const char* auth,
    char** body, size_t* length, int* status);

#ifdef __cplusplus
}
#endif

#define xl6Xoauth2AttachHttpWithCa xl6Xoauth2AttachHttp
#define xl6Xoauth2HttpGetWithAuth xl6Xoauth2HttpGet

#endif
