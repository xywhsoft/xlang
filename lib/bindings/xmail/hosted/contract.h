#ifndef XL6_XMAIL_CONTRACT_H
#define XL6_XMAIL_CONTRACT_H

#include "xlang_xmail.h"
#include "xmail_host_sha.h"
#include <__xl_runtime/xl6_host_xrt.h>

#if defined(_WIN64) && defined(__x86_64__)
#define XL6_XMAIL_TARGET 1u
#elif defined(__linux__) && defined(__x86_64__)
#define XL6_XMAIL_TARGET 2u
#else
#error "xmail requires a qualified target ABI"
#endif

#define MAIL_TYPE(Type) sizeof(Type), _Alignof(Type)
#define MAIL_FIELD(Type, Field) offsetof(Type, Field), sizeof(((Type*)0)->Field)
static const uint32 xl6MailLayout[] = {
    MAIL_TYPE(xstrview), MAIL_FIELD(xstrview, Data), MAIL_FIELD(xstrview, Size),
    MAIL_TYPE(xbytesview), MAIL_FIELD(xbytesview, Data), MAIL_FIELD(xbytesview, Size),
#include "xmail_layout.inc"
};
#undef MAIL_TYPE
#undef MAIL_FIELD

typedef struct XmailContract {
    size_t size;
    uint32 revision, platform;
    size_t layoutSize;
    const uint32* layout;
    const char* xrtSha256;
    const char* mailSha256;
} XmailContract;

#define XL6_XMAIL_CONTRACT_INIT {sizeof(XmailContract), 1u, XL6_XMAIL_TARGET, \
    sizeof(xl6MailLayout), xl6MailLayout, XL6_XMAIL_XRT_SHA256, \
    XL6_XMAIL_SHA256}

enum {
    XMAIL_HOST_OK = 0,
    XMAIL_HOST_CONTRACT = 1,
    XMAIL_HOST_SYMBOL = 2,
    XMAIL_HOST_RUNTIME = 3,
    XMAIL_HOST_BUSY = 4
};

int xl6XmailNativeBindV1(const XmailContract*, XL6_HostXrtFunctionV1 (*)(const char*), const char**);
int xl6XmailRuntimeBindV1(void);
#endif
