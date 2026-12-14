#ifndef XL6_XMAIL_COMPOSE_REFERENCE_H
#define XL6_XMAIL_COMPOSE_REFERENCE_H

#include "reference.h"
#include <string.h>

/* Same seven-part message as the xlang branch. Keep all five tables alive
 * for the entire batch, including callbacks. Only XRT constructs the wire. */
typedef struct MailBenchMessage {
    xmailmessage Message;
    xmailaddress To[2], Cc[1], Bcc[1];
    xmailattachment Attachments[2];
    xmailheaderview Headers[2];
} MailBenchMessage;

static inline void xmailBenchMessageInit(MailBenchMessage* storage)
{
    xmailmessage* m = &storage->Message;
    xrtMailMessageInit(m);
    m->From = (xmailaddress){XRT_STR_LITERAL("Sender"), XRT_STR_LITERAL("sender@example.org")};
    m->ReplyTo = (xmailaddress){XRT_STR_LITERAL("Replies"), XRT_STR_LITERAL("support@example.org")};
    storage->To[0] = (xmailaddress){XRT_STR_LITERAL("Bob"), XRT_STR_LITERAL("bob@example.org")};
    storage->To[1] = (xmailaddress){XRT_STR_LITERAL("Lily"), XRT_STR_LITERAL("lily@example.org")};
    storage->Cc[0] = (xmailaddress){XRT_STR_LITERAL("Copy"), XRT_STR_LITERAL("copy@example.org")};
    storage->Bcc[0] = (xmailaddress){XRT_STR_LITERAL("Hidden"), XRT_STR_LITERAL("hidden@example.org")};
    m->To = storage->To;
    m->ToCount = 2;
    m->Cc = storage->Cc;
    m->CcCount = 1;
    m->Bcc = storage->Bcc;
    m->BccCount = 1;
    m->Subject = XRT_STR_LITERAL("Hello \xe4\xb8\xad\xe6\x96\x87");
    m->Text = XRT_STR_LITERAL("plain \xe4\xb8\xad\xe6\x96\x87");
    m->Html = XRT_STR_LITERAL("<p>hello</p>");
    storage->Attachments[0] = (xmailattachment){XRT_STR_LITERAL("logo.png"), XRT_STR_LITERAL("image/png"),
        XRT_STR_LITERAL("logo@example.org"), {(cbytes)"img", 3}, true};
    storage->Attachments[1] = (xmailattachment){XRT_STR_LITERAL("\xe6\x8a\xa5\xe5\x91\x8a 1.bin"),
        XRT_STR_LITERAL("application/octet-stream"), XRT_STR_LITERAL(""), {(cbytes)"\x00\xff\x01", 3}, false};
    m->Attachments = storage->Attachments;
    m->AttachmentCount = 2;
    storage->Headers[0] = (xmailheaderview){XRT_STR_LITERAL("X-Tag"), XRT_STR_LITERAL("first")};
    storage->Headers[1] = (xmailheaderview){XRT_STR_LITERAL("X-Tag"), XRT_STR_LITERAL("second")};
    m->Headers = storage->Headers;
    m->HeaderCount = 2;
    m->Date = XRT_STR_LITERAL("Tue, 02 Jan 2024 03:04:05 +0800");
    m->MessageId = XRT_STR_LITERAL("<fixed@example.org>");
    m->MessageIdDomain = XRT_STR_LITERAL("example.org");
    m->MixedBoundary = XRT_STR_LITERAL("mix-fixed");
    m->AlternativeBoundary = XRT_STR_LITERAL("alt-fixed");
    m->RelatedBoundary = XRT_STR_LITERAL("rel-fixed");
}

static inline bool xmailBenchValidateMessage(int count)
{
    MailBenchMessage storage;
    xmailBenchMessageInit(&storage);
    for (int i = 0; i < count; ++i) {
        if (!xrtMailMessageValid(&storage.Message)) return false;
    }
    return true;
}

static inline bool xmailBenchCompose(int count)
{
    MailBenchMessage storage;
    xmailBenchMessageInit(&storage);
    for (int i = 0; i < count; ++i) {
        size_t size;
        str wire = xrtMailCompose(&storage.Message, &size);
        if (!wire) return false;
        xrtFree(wire);
        if (size != 1194) return false;
    }
    return true;
}

static inline bool xmailBenchComposeCount(xbytesview data, void* context)
{
    *(size_t*)context += data.Size;
    return true;
}

static inline bool xmailBenchComposeWrite(int count)
{
    MailBenchMessage storage;
    xmailBenchMessageInit(&storage);
    for (int i = 0; i < count; ++i) {
        size_t total = 0, size;
        if (!xrtMailComposeWrite(&storage.Message, xmailBenchComposeCount, &total, &size) ||
            total != size || size != 1194) return false;
    }
    return true;
}

/* Outside the timer, check the two messages byte for byte in the same image. */
static inline bool xmailBenchWireEqual(xbytesview other)
{
    MailBenchMessage storage;
    xmailBenchMessageInit(&storage);
    size_t size;
    str wire = xrtMailCompose(&storage.Message, &size);
    if (!wire) return false;
    bool ok = size == other.Size && !memcmp(wire, other.Data, size);
    xrtFree(wire);
    return ok;
}

#endif
