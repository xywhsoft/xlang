#include "client_peer.h"
#include <string.h>

bool xl6XllmConfigDefaults(const xllm_client_config* settings)
{
    xllm_client_config original;
    xllmClientConfigInit(&original);
    return !settings->pNetEngine && !settings->pX509Store && !settings->pModelProfile &&
           !settings->sBaseUrl && !settings->sModel && !settings->sApiKey && !settings->sCaPem &&
           !settings->sProxyHost && !settings->sProxyUser && !settings->sProxyPass && !settings->sProxyBypass &&
           !settings->OnExchange && !settings->pExchangeData &&
           !settings->sReasoningEffort && !original.sReasoningEffort &&
           settings->sUserAgent && !strcmp(settings->sUserAgent, original.sUserAgent) &&
           settings->uMaxOutputTokens == original.uMaxOutputTokens &&
           settings->uTimeoutMs == original.uTimeoutMs &&
           settings->uIdleTimeoutMs == original.uIdleTimeoutMs &&
           settings->uMaxAttempts == original.uMaxAttempts &&
           settings->uRetryBaseDelayMs == original.uRetryBaseDelayMs &&
           settings->uRetryMaxDelayMs == original.uRetryMaxDelayMs &&
           settings->uMaxIdleConnections == original.uMaxIdleConnections &&
           settings->bVerifyPeer == original.bVerifyPeer &&
           settings->eProvider == original.eProvider &&
           settings->eProxyKind == original.eProxyKind &&
           settings->uProxyPort == original.uProxyPort &&
           settings->uMaxHttpHeadBytes == original.uMaxHttpHeadBytes &&
           settings->uMaxResponseBodyBytes == original.uMaxResponseBodyBytes &&
           settings->uMaxSseLineBytes == original.uMaxSseLineBytes &&
           settings->uMaxSseEventBytes == original.uMaxSseEventBytes;
}

/* Rebuild independently with the same header and installed provider. */
bool xl6XllmReferenceBody(unsigned int provider, const xllm_request* request, const char* actual, unsigned int maxOutputTokens)
{
    xllm_client_config config;
    xllm_error issue;
    xllmClientConfigInit(&config);
    config.sBaseUrl = "http://127.0.0.1:1/v1";
    config.sModel = "local";
    config.eProvider = (xllm_provider)provider;
    if (maxOutputTokens) config.uMaxOutputTokens = maxOutputTokens;
    xllm_client* client = xllmClientCreate(&config, &issue);
    if (!client) return false;
    char* expected = xllmClientBuildRequestJson(client, request, &issue);
    bool equal = expected && actual && !strcmp(expected, actual);
    xllmFree(expected);
    xllmClientDestroy(client);
    return equal;
}
