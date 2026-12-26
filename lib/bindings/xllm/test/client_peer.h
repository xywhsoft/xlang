#ifndef XLANG_XLLM_CLIENT_PEER_H
#define XLANG_XLLM_CLIENT_PEER_H

#include "xlang_xllm.h"

bool xl6XllmConfigDefaults(const xllm_client_config* settings);
bool xl6XllmReferenceBody(unsigned int provider, const xllm_request* request, const char* actual, unsigned int maxOutputTokens);

#endif
