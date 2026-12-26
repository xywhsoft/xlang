#include "exchange_peer.h"
#include <string.h>

/* An upstream consumer can schedule a completion without entering the
 * xlang Run API. The wrapper must deny dispatch on the worker itself. */
typedef struct ExchangeProbe {
    xllm_client* client;
    bool refused;
} ExchangeProbe;

static int32 completeOnWorker(ptr raw)
{
    ExchangeProbe* probe = raw;
    xllm_request request;
    xllm_error issue;
    xllm_response* response = NULL;
    xllmRequestInit(&request);
    request.bStream = false;
    if (xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "test")) {
        xllm_result result = xllmClientComplete(probe->client, &request, NULL, &response, &issue);
        probe->refused = result == XLLM_RESULT_ERROR && !response && issue.eCode == XLLM_ERROR_HOOK &&
                         !strcmp(issue.sMessage, "exchange requires creator thread");
    }
    if (response) xllmResponseDestroy(response);
    xllmRequestUnit(&request);
    return 0;
}

bool xl6WorkProbeExchangeThread(const XL6XllmClient* owner)
{
    ExchangeProbe probe = {owner->native, false};
    xthread* worker = xrtThreadCreate(completeOnWorker, &probe, 0);
    if (!worker) return false;
    bool joined = xrtThreadWait(worker) == XWAIT_OK;
    xrtThreadDestroy(worker);
    return joined && probe.refused;
}
