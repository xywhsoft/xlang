#include "xjwt_native_host.h"
#include <stdio.h>
#include <string.h>

static const XjwtNativeContract contract = XJWT_NATIVE_CONTRACT_INIT;
static size_t lookups;
static int nestedBinding;

static void addressOne(void) { }
static void addressTwo(void) { }

static XL6_HostXrtFunctionV1 resolve(const char* name)
{
    ++lookups;
    return strcmp(name, "xrtVersion") == 0 ? addressTwo : addressOne;
}

static XL6_HostXrtFunctionV1 incomplete(const char* name)
{
    return strcmp(name, "xrtFree") == 0 ? NULL : resolve(name);
}

static XL6_HostXrtFunctionV1 reenter(const char* name)
{
    nestedBinding = xl6XjwtNativeBindV1(&contract, resolve, NULL);
    return resolve(name);
}

static XL6_HostXrtFunctionV1 different(const char* name)
{
    (void)name;
    return addressOne;
}

int main(void)
{
    const char* missing = NULL;
    XjwtNativeContract invalid = contract;
    ++invalid.checkSize;
    if (xl6XjwtNativeBindV1(&invalid, resolve, &missing) != XJWT_HOST_CONTRACT || lookups != 0) return 1;
    invalid = contract;
    invalid.headerSha256 = "wrong-header";
    if (xl6XjwtNativeBindV1(&invalid, resolve, &missing) != XJWT_HOST_CONTRACT || lookups != 0) return 2;
    if (xl6XjwtNativeBindV1(&contract, incomplete, &missing) != XJWT_HOST_SYMBOL ||
        lookups == 0 || missing == NULL || strcmp(missing, "xrtFree") != 0) return 3;
    if (xl6XjwtNativeBindV1(&contract, reenter, &missing) != XJWT_HOST_OK ||
        nestedBinding != XJWT_HOST_BUSY || missing != NULL) return 4;
    if (xl6XjwtNativeBindV1(&contract, resolve, &missing) != XJWT_HOST_OK) return 5;
    if (xl6XjwtNativeBindV1(&contract, different, &missing) != XJWT_HOST_RUNTIME) return 6;
    if (xl6XjwtNativeBindV1(&contract, resolve, &missing) != XJWT_HOST_OK) return 7;
    puts("xjwt native binding contract passed");
    return 0;
}
