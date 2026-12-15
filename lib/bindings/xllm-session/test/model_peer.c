#include "xlang_xllm_session.h"
#include <string.h>

/* Exercise the packaged C APIs without opening a connection. */
int xl6ModelContract(void)
{
    xllm_executor executor;
    memset(&executor, 0xff, sizeof(executor));
    xllmExecutorInit(&executor);
    if (executor.uAbiVersion != XLLM_EXECUTOR_ABI_VERSION ||
        executor.uStructSize != sizeof(executor) || executor.pExecuteBatch ||
        executor.pBatchResultsUnit || executor.uReserved[0] || executor.uReserved[1]) return 1;

    xllm_client_config config;
    xllm_error error;
    xllmClientConfigInit(&config);
    config.sBaseUrl = "https://example.invalid/v1";
    config.sModel = "offline";
    xllm_client* client = xllmClientCreate(&config, &error);
    if (!client) return 2;
    xllm_request request;
    xllmRequestInit(&request);
    request.bHasTemperature = true;
    request.fTemperature = 0.125;
    int result = 3;
    if (xllmRequestAddTextMessage(&request, XLLM_ROLE_USER, "a\001b")) {
        char* json = xllmClientBuildRequestJson(client, &request, &error);
        result = json && strstr(json, "a\\u0001b") && strstr(json, "\"temperature\":0.125") ? 0 : 4;
        if (json) xllmFree(json);
    }
    xllmRequestUnit(&request);
    xllmClientDestroy(client);
    if (result) return result;

    xllm_session_config options;
    xllmSessionConfigInit(&options);
    xllm_session* session = xllmSessionCreate(&options, &error);
    if (!session) return 5;
    result = 6;
    if (!xllmSessionBeginModelCall(session, &error) &&
        strstr(error.sMessage, "begin model call requires state user_appended (current: idle)")) {
        uint64_t turn = xllmSessionBeginTurn(session);
        if (turn && xllmSessionAddText(session, turn, XLLM_ROLE_USER, "hello", 0) &&
            xllmSessionEntryCount(session) == 1 && xllmSessionBeginModelCall(session, &error) &&
            xllmSessionGetState(session) == XLLM_SESSION_STATE_MODEL_IN_FLIGHT &&
            xllmSessionAbortModelCall(session, &error) &&
            xllmSessionGetState(session) == XLLM_SESSION_STATE_USER_APPENDED &&
            xllmSessionClear(session, &error) && !xllmSessionEntryCount(session)) result = 0;
        else result = 7;
    }
    xllmSessionDestroy(session);
    return result;
}
