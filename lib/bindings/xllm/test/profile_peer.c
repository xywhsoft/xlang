#include "profile_peer.h"
#include <string.h>

/* One synthetic response per flag. Vary each field independently of the
 * language getter implementation. This translation unit is test-only. */
unsigned int xl6ModelErrorFixture(xllm_error* e, int mode)
{
    xllmErrorInit(e);
    e->eCode = XLLM_ERROR_RATE_LIMIT;
    e->iHttpStatus = 429;
    e->iTransportStatus = -37;
    memcpy(e->sMessage, "field-0", sizeof("field-0"));
    memcpy(e->sProviderMessage, "field-1", sizeof("field-1"));
    memcpy(e->sProviderCode, "field-2", sizeof("field-2"));
    memcpy(e->sProviderType, "field-3", sizeof("field-3"));
    memcpy(e->sRequestId, "field-4", sizeof("field-4"));
    e->tCause.eDomain = XLLM_ERROR_DOMAIN_PROVIDER;
    e->tCause.eStage = XLLM_ERROR_STAGE_HTTP;
    e->tCause.iRuntimeKind = -89;
    e->tCause.iRuntimeCode = -90;
    e->tCause.iSystemCode = -91;
    memcpy(e->tCause.sOperation, "field-12", sizeof("field-12"));
    memcpy(e->tCause.sMessage, "field-13", sizeof("field-13"));
    e->tDiagnostics.uAttemptCount = 94;
    e->tDiagnostics.uMaxAttempts = 95;
    e->tDiagnostics.uRetryAfterMs = 96;
    e->tDiagnostics.bRetryable = mode == 1;
    e->tDiagnostics.bRetryExhausted = mode == 2;
    e->tDiagnostics.bResponseStarted = mode == 3;
    e->tDiagnostics.bModelDataDelivered = mode == 4;
    e->tDiagnostics.bReusedConnection = mode == 5;
    e->tDiagnostics.bContextAttached = mode == 6;
    e->tDiagnostics.bToolCallDropped = mode == 7;
    e->tDiagnostics.iTransportStatus = -104;
    e->tDiagnostics.iSystemError = -105;
    e->tDiagnostics.uStartedMs = 4294967326ull;
    e->tDiagnostics.uConnectedMs = 4294967327ull;
    e->tDiagnostics.uRequestSentMs = 4294967328ull;
    e->tDiagnostics.uFirstByteMs = 4294967329ull;
    e->tDiagnostics.uFirstTokenMs = 4294967330ull;
    e->tDiagnostics.uHeadersMs = 4294967331ull;
    e->tDiagnostics.uCompletedMs = 4294967332ull;
    e->tDiagnostics.uConnectDurationMs = 4294967333ull;
    e->tDiagnostics.uTimeToFirstByteMs = 4294967334ull;
    e->tDiagnostics.uTransferDurationMs = 4294967335ull;
    e->tDiagnostics.uTotalDurationMs = 4294967336ull;
    e->tDiagnostics.uRequestBytes = 4294967337ull;
    e->tDiagnostics.uResponseBodyBytes = 4294967338ull;
    e->tDiagnostics.uContextDeadlineMs = 4294967339ull;
    e->tDiagnostics.uEffectiveTimeoutMs = 4294967340ull;
    memcpy(e->tDiagnostics.sTransportError, "field-41", sizeof("field-41"));
    memcpy(e->tDiagnostics.sTransportPhase, "field-42", sizeof("field-42"));
    memcpy(e->tDiagnostics.sContextStatus, "field-43", sizeof("field-43"));
    memcpy(e->tDiagnostics.sDialect, "field-44", sizeof("field-44"));
    e->tDiagnostics.bIdempotencyKeyPresent = mode == 8;
    if (mode == -1) memcpy(e->sProviderCode, "1313", 5);
    if (mode == -2) {
        e->tCause.eDomain = XLLM_ERROR_DOMAIN_RESOURCE;
        e->tCause.eStage = XLLM_ERROR_STAGE_WRITE;
    }
    return (unsigned int)sizeof(e->tCause);
}
