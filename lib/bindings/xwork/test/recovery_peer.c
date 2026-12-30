#include "recovery_peer.h"
#include <string.h>

/* Feed transport evidence to the installed route inside its callback.
 * No external service, timer or billable generation is involved. */
unsigned int xl6WorkRecoveryProbe(xwork_model_route* route, xllm_error* error, int scenario,
                                 bool exchanged, unsigned int expectedLimit)
{
    if (!route || !route->pLease || !route->OnFailure || !error) return UINT32_MAX;
    xllmErrorInit(error);
    xllm_diagnostics* d = &error->tDiagnostics;
    d->uRequestBytes = 42;
    d->uRequestSentMs = 1;
    error->tCause.eDomain = XLLM_ERROR_DOMAIN_TRANSPORT;
    error->tCause.eStage = XLLM_ERROR_STAGE_HTTP;
    if (scenario < 5) {
        error->eCode = XLLM_ERROR_NETWORK;
        strcpy(d->sTransportPhase, "headers");
        strcpy(d->sTransportError, "unexpected_eof");
        if (scenario == 1) d->uRequestSentMs = 0;
        if (scenario == 2) d->uFirstByteMs = 2;
        if (scenario == 3) d->bIdempotencyKeyPresent = true;
        if (scenario == 4) error->iHttpStatus = 403;
    } else if (scenario == 5 || scenario == 6) {
        error->eCode = XLLM_ERROR_UPSTREAM;
        d->uResponseStatus = 200;
        d->bOpenDraft = d->bModelDataDelivered = true;
        strcpy(error->tCause.sOperation, XLLM_SSE_TOOL_DRAFT);
        if (scenario == 6) d->bIdempotencyKeyPresent = true;
    } else if (scenario == 7 || scenario == 8) {
        error->eCode = XLLM_ERROR_TIMEOUT;
        d->uResponseStatus = 200;
        strcpy(d->sTransportPhase, "receive");
        strcpy(d->sTransportError, "deadline_exceeded");
        if (scenario == 8) d->uLastProgressKind = 1;
    } else if (scenario == 9 || scenario == 10) {
        error->eCode = XLLM_ERROR_NETWORK;
        d->uResponseStatus = 200;
        strcpy(d->sTransportPhase, "body");
        strcpy(d->sTransportError, "http_protocol");
        if (scenario == 10) strcpy(error->sProviderCode, "refused");
    } else {
        error->eCode = XLLM_ERROR_TOOL_ARGUMENTS;
    }
    xwork_model_failure failure = {0};
    route->OnFailure(route->pLease, error, exchanged, &failure);
    if (failure.uStreamRetryLimit != expectedLimit) return UINT32_MAX;
    return failure.eMode;
}
