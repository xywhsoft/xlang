#ifndef XLANG_XLLM_H
#define XLANG_XLLM_H

#include <xrt.h>
#define XLLM_MODULE_ALL
#include "../vendor/xllm.h"

bool xl6XllmCopyInput(const xllm_request* request, size_t index, xllm_message* output);
bool xl6XllmReplyCopy(xllm_response** output, const xllm_message* message,
                      const xllm_usage* usage, unsigned int finish);

/* Model hooks run on start, wait or complete on the caller thread.
 * Only a wire callback gets a stack shadow. The provider retains the
 * original body and the hook owns any intermediate replacements. */
typedef struct XL6XllmWire {
    xllm_wire value;
    char* original;
} XL6XllmWire;

bool xl6XllmInstallHooks(xllm_client* client, const xllm_hooks* hooks);
const char* xl6XllmHookModel(const xllm_client* client);
unsigned int xl6XllmHookProvider(const xllm_client* client);
bool xl6XllmExchangeReply(xllm_exchange_response* response, unsigned int status, xstrview body, xstrview id);
bool xl6XllmExchangeReport(xllm_error* issue, unsigned int code, const char* message);
bool xl6XllmWireCopy(xllm_wire* wire, xstrview text);
bool xl6XllmToolIdCopy(xllm_tool_call* tool, xstrview text);
bool xl6XllmToolNameCopy(xllm_tool_call* tool, xstrview text);
bool xl6XllmToolArgsCopy(xllm_tool_call* tool, xstrview text);
bool xl6XllmContentCopy(xllm_response* reply, xstrview text);
bool xl6XllmReasoningCopy(xllm_response* reply, xstrview text);
bool xl6XllmRefusalCopy(xllm_response* reply, xstrview text);

#endif
