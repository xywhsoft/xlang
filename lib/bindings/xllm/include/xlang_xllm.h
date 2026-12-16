#ifndef XLANG_XLLM_H
#define XLANG_XLLM_H

#include <xrt.h>
#define XLLM_MODULE_ALL
#include "../vendor/xllm.h"

bool xl6XllmCopyInput(const xllm_request* request, size_t index, xllm_message* output);
bool xl6XllmReplyCopy(xllm_response** output, const xllm_message* message,
                      const xllm_usage* usage, unsigned int finish);

#endif
