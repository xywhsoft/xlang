#ifndef XLANG_XMAIL_NET_H
#define XLANG_XMAIL_NET_H

#include "xlang_xmail.h"

/* Package-local XLIR identities with the original XRT layout. */
typedef xnetstreamconfig XL6MailStreamConfig;
typedef xnetdialconfig XL6MailDialConfig;
typedef xtlsstreamconfig XL6MailTlsStreamConfig;

/* A transferable value. None of the borrowed addresses in xmailnetconfig
 * can be retained in the xlang configuration record. */
typedef struct XL6MailNetConfig {
    xmailsecurity Security;
    size_t LineLimit, ReadChunk, WriteChunk;
    xnetdialconfig Dial;
    xtlsstreamconfig TlsStream;
    int64 TlsTimeout;
} XL6MailNetConfig;

static inline int xl6MailNetConfigInit(XL6MailNetConfig* output)
{
    xmailnetconfig cfg;
    xrtMailNetConfigInit(&cfg);
    *output = (XL6MailNetConfig){cfg.Security, cfg.LineLimit, cfg.ReadChunk, cfg.WriteChunk,
        cfg.Dial, cfg.TlsStream, cfg.TlsTimeout};
    return 1;
}

bool xl6MailNetConfigValid(xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    const XL6MailNetConfig* options, xvalue* context);

static inline bool xl6MailNetConfigValidDefault(xvalue* engine, xvalue* resolver, xstrview host, uint16 port,
    const XL6MailNetConfig* options)
{
    return xl6MailNetConfigValid(engine, resolver, host, port, options, NULL);
}

#endif
