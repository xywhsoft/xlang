#ifndef XLANG_XJWT_RESULTS_H
#define XLANG_XJWT_RESULTS_H

#include "xlang_xjwt.h"

#ifdef __cplusplus
extern "C" {
#endif

int xl6XjwtSignText(const xjwtconfig* config, const xvalue* claims,
    char** token, size_t* length);
int xl6XjwtDecodeClaims(const char* token, xvalue** claims, int* algorithm);
int xl6XjwtDecodeHeader(const char* token, xvalue** header, int* algorithm,
    xvalue** kid);

#ifdef __cplusplus
}
#endif

#define xl6XjwtDecodeHeaderWithAlgorithm xl6XjwtDecodeHeader
#define xl6XjwtDecodeHeaderWithKid xl6XjwtDecodeHeader

#endif
