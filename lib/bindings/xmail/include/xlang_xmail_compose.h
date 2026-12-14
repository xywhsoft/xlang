#ifndef XLANG_XMAIL_COMPOSE_H
#define XLANG_XMAIL_COMPOSE_H

#include "xlang_xmail_stream.h"

static inline int xl6MailMessageInit(uint32* wordEncoding, uint32* addressFlags, size_t* line)
{
    xmailmessage message;
    xrtMailMessageInit(&message);
    *wordEncoding = message.WordEncoding;
    *addressFlags = message.AddressFlags;
    *line = message.HeaderLineSize;
    return 0;
}

static inline int xl6MailCompose(const xmailmessage* message, unsigned char** output, size_t* size)
{
    *output = (unsigned char*)xrtMailCompose(message, size);
    return *output ? 0 : -1;
}

/* XRT publishes the total only on success. The sink may have consumed a
 * prefix before failure. Do not recompute a count or retry the sink. */
static inline int xl6MailComposeWrite(const xmailmessage* message, XL6MailWrite write, void* context, size_t* written)
{
    XL6MailSink sink = {write, context};
    return xrtMailComposeWrite(message, xl6MailDeliverChunk, &sink, written);
}

#endif
