#ifndef XL6_XWORK_RECOVERY_PEER_H
#define XL6_XWORK_RECOVERY_PEER_H

#include "xlang_xwork.h"

unsigned int xl6WorkRecoveryProbe(xwork_model_route* route, xllm_error* error, int scenario,
                                 bool exchanged, unsigned int expectedLimit);

#endif
