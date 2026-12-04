#include "xlang_xjwt_results.h"
#include <string.h>

int xl6XjwtSignText(const xjwtconfig* config, const xvalue* claims,
    char** token, size_t* length)
{
    *token = xjwtSign(config, claims);
    *length = *token != NULL ? strlen(*token) : 0;
    return *token != NULL ? 0 : -1;
}

int xl6XjwtDecodeClaims(const char* token, xvalue** claims, int* algorithm)
{
    *claims = xjwtDecode(token, algorithm);
    return *claims != NULL ? 0 : -1;
}

int xl6XjwtDecodeHeader(const char* token, xvalue** header, int* algorithm,
    xvalue** kid)
{
    const char* validatedKid = NULL;
    *header = xjwtDecodeHeader(token, algorithm, kid != NULL ? &validatedKid : NULL);
    bool success = *header != NULL;
    if (kid != NULL) {
        /* Adopt a reference to the validated string already in the header.
         * Its lifetime is independent of the returned header reference. */
        *kid = validatedKid != NULL ?
            xrtValueRetain(xrtValueObjectGet(*header, xrtStrView("kid"))) : NULL;
        success = success && (validatedKid == NULL || *kid != NULL);
    }
    xrtFree((void*)validatedKid);
    return success ? 0 : -1;
}
