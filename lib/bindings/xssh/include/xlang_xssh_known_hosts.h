#ifndef XLANG_XSSH_KNOWN_HOSTS_H
#define XLANG_XSSH_KNOWN_HOSTS_H

#include "xlang_xssh_hostkey.h"

typedef struct XL6SshKnownHostLine {
    XL6SshRange Marker;
    uint32 MarkerKind;
    XL6SshRange Hosts;
    XL6SshRange Algorithm;
    XL6SshRange Base64;
    XL6SshRange Comment;
    size_t BlobSize;
    bool Hashed;
} XL6SshKnownHostLine;

typedef struct XL6SshKnownHostDb {
    size_t SourceSize;
    size_t Position;
    size_t LineNumber;
    uint32 Flags;
} XL6SshKnownHostDb;

typedef struct XL6SshKnownHostEntry {
    XL6SshRange Source;
    size_t LineNumber;
    bool Valid;
    XL6SshKnownHostLine KnownHost;
} XL6SshKnownHostEntry;

typedef struct XL6SshKnownHostCheck {
    uint32 Trust;
    XL6SshKnownHostEntry Entry;
} XL6SshKnownHostCheck;

/* All text offsets, including fields inside a database entry, are absolute
 * byte ranges in the caller's original source. */
static inline XL6SshKnownHostLine xl6SshKnownHostFields(xstrview source, const xsshknownhostline* value)
{
    return (XL6SshKnownHostLine){
        xl6SshTextRange(source, value->Marker), (uint32)value->MarkerKind,
        xl6SshTextRange(source, value->Hosts), xl6SshTextRange(source, value->Algorithm),
        xl6SshTextRange(source, value->Base64), xl6SshTextRange(source, value->Comment),
        value->BlobSize, value->Hashed
    };
}

static inline bool xl6SshKnownHostRebase(xstrview source, const XL6SshKnownHostLine* fields,
                                          xsshknownhostline* value)
{
    if (fields->MarkerKind > XSSH_KNOWN_HOST_MARKER_UNKNOWN) return false;
    value->MarkerKind = (xsshknownhostmarker)fields->MarkerKind;
    value->Hashed = fields->Hashed;
    value->BlobSize = fields->BlobSize;
    return xl6SshTextField(source, fields->Marker, &value->Marker) &&
           xl6SshTextField(source, fields->Hosts, &value->Hosts) &&
           xl6SshTextField(source, fields->Algorithm, &value->Algorithm) &&
           xl6SshTextField(source, fields->Base64, &value->Base64) &&
           xl6SshTextField(source, fields->Comment, &value->Comment);
}

static inline int xl6SshKnownHostLineRead(xstrview line, XL6SshKnownHostLine* result)
{
    xsshknownhostline value;
    int code = xrtSshKnownHostLineRead(line, &value);
    *result = code == XSSH_OK ? xl6SshKnownHostFields(line, &value) : (XL6SshKnownHostLine){0};
    return code;
}

static inline int xl6SshKnownHostLineDecode(xstrview source, const XL6SshKnownHostLine* fields,
                                            void* output, size_t capacity, XL6SshPublicKeyView* result)
{
    xsshknownhostline value;
    xsshpublickey key;
    *result = (XL6SshPublicKeyView){0};
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshKnownHostLineDecode(&value, output, capacity, &key);
    if (code == XSSH_OK) *result = xl6SshKeyView(output, key);
    return code;
}

static inline int xl6SshKnownHostLineKeyMatch(xstrview source, const XL6SshKnownHostLine* fields,
                                              const void* blob, size_t length, bool* match)
{
    xsshknownhostline value;
    *match = false;
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    return xrtSshKnownHostLineKeyMatch(&value, (xbytesview){blob, length}, match);
}

static inline int xl6SshKnownHostPatternsMatch(xstrview patterns, xstrview host, uint32 port, uint32* match)
{
    xsshknownhostmatch result = XSSH_KNOWN_HOST_NO_MATCH;
    int code = xrtSshKnownHostPatternsMatch(patterns, host, port, &result);
    *match = (uint32)result;
    return code;
}

static inline int xl6SshKnownHostLineMatch(xstrview source, const XL6SshKnownHostLine* fields,
                                           xstrview host, uint32 port, uint32* match)
{
    xsshknownhostline value;
    xsshknownhostmatch result = XSSH_KNOWN_HOST_NO_MATCH;
    *match = XSSH_KNOWN_HOST_NO_MATCH;
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    int code = xrtSshKnownHostLineMatch(&value, host, port, &result);
    *match = (uint32)result;
    return code;
}

static inline int xl6SshKnownHostHash(xstrview host, uint32 port, xbytesview salt, void* output, size_t capacity)
{
    if (capacity < XSSH_KNOWN_HOST_HASH_SIZE) return XSSH_ERROR_SPACE;
    return xrtSshKnownHostHash(host, port, salt, output);
}

static inline int xl6SshKnownHostHashWrite(xstrview host, uint32 port, xbytesview salt,
                                           void* output, size_t capacity, size_t* written)
{
    *written = 0;
    if (!capacity) return XSSH_ERROR_SPACE;
    return xrtSshKnownHostHashWrite(host, port, salt, output, capacity, written);
}

static inline int xl6SshKnownHostHashWriteSize(xstrview host, uint32 port, xbytesview salt, size_t* required)
{
    *required = 0;
    return xrtSshKnownHostHashWrite(host, port, salt, NULL, 0, required);
}

static inline int xl6SshKnownHostHashMatch(xstrview token, xstrview host, uint32 port, bool* match)
{
    *match = false;
    return xrtSshKnownHostHashMatch(token, host, port, match);
}

static inline int xl6SshKnownHostLineHashMatch(xstrview source, const XL6SshKnownHostLine* fields,
                                               xstrview host, uint32 port, bool* match)
{
    xsshknownhostline value;
    *match = false;
    if (!xl6SshKnownHostRebase(source, fields, &value)) return XSSH_ERROR_ARGUMENT;
    return xrtSshKnownHostLineHashMatch(&value, host, port, match);
}

static inline XL6SshKnownHostEntry xl6SshKnownHostEntryView(xstrview source, const xsshknownhostentry* entry)
{
    XL6SshKnownHostEntry view = {0};
    view.Source = xl6SshTextRange(source, entry->Source);
    view.LineNumber = entry->LineNumber;
    view.Valid = entry->Valid;
    if (entry->Valid) view.KnownHost = xl6SshKnownHostFields(source, &entry->KnownHost);
    return view;
}

static inline int xl6SshKnownHostDbInit(xstrview source, uint32 flags, XL6SshKnownHostDb* result)
{
    xsshknownhostdb cursor;
    *result = (XL6SshKnownHostDb){0};
    int code = xrtSshKnownHostDbInit(&cursor, source, flags);
    if (code == XSSH_OK)
        *result = (XL6SshKnownHostDb){source.Size, cursor.Position, cursor.LineNumber, cursor.Flags};
    return code;
}

static inline int xl6SshKnownHostDbNext(xstrview source, const XL6SshKnownHostDb* state,
                                        XL6SshKnownHostDb* next, XL6SshKnownHostEntry* result)
{
    *next = *state;
    *result = (XL6SshKnownHostEntry){0};
    if (source.Size != state->SourceSize) return XSSH_ERROR_ARGUMENT;
    xsshknownhostdb cursor = {source, state->Position, state->LineNumber, state->Flags};
    xsshknownhostentry entry;
    int code = xrtSshKnownHostDbNext(&cursor, &entry);
    if (code == XSSH_OK || code == XSSH_NEED_MORE) {
        next->Position = cursor.Position;
        next->LineNumber = cursor.LineNumber;
    }
    if (code == XSSH_OK) *result = xl6SshKnownHostEntryView(source, &entry);
    return code;
}

/* Trust decisions always scan the complete source, never projected line
 * fields or a caller-controlled cursor. Failed checks default to INVALID. */
static inline int xl6SshKnownHostDbCheck(xstrview source, xstrview host, uint32 port, const void* blob,
                                         size_t length, uint32 flags, XL6SshKnownHostCheck* result)
{
    xsshknownhostcheck value;
    *result = (XL6SshKnownHostCheck){.Trust = XSSH_KNOWN_HOST_TRUST_INVALID};
    int code = xrtSshKnownHostDbCheck(source, host, port, (xbytesview){blob, length}, flags, &value);
    if (code == XSSH_OK) {
        result->Trust = (uint32)value.Trust;
        result->Entry = xl6SshKnownHostEntryView(source, &value.Entry);
    }
    return code;
}

#endif
