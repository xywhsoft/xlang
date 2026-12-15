#ifndef XLANG_XTP_READER_H
#define XLANG_XTP_READER_H

#include "xlang_xtp_codec.h"
#include <__xl_runtime/xl6_foreign_view.h>

/* Public XRT allocation only. Do not expose the allocator or its raw userdata. */
typedef struct XL6XtpReaderConfig {
    xtpcodecconfig Codec;
    unsigned int Mode;
    size_t RetainBytes, MaxStorageBytes, MaxWorkBytes, MaxFrames;
    unsigned int MaxConsecutiveBad, MaxBad;
    uint64_t ReceiveTimeoutUs;
} XL6XtpReaderConfig;

static inline XL6XtpReaderConfig xl6XtpReaderOptions(xtpreaderconfig c)
{
    return (XL6XtpReaderConfig){c.Codec, c.Mode, c.RetainBytes, c.MaxStorageBytes, c.MaxWorkBytes,
        c.MaxFrames, c.MaxConsecutiveBad, c.MaxBad, c.ReceiveTimeoutUs};
}

static inline xtpreaderconfig xl6XtpReaderNativeOptions(const XL6XtpReaderConfig* c)
{
    return (xtpreaderconfig){c->Codec, (xtpinputmode)c->Mode, c->RetainBytes, c->MaxStorageBytes,
        c->MaxWorkBytes, c->MaxFrames, c->MaxConsecutiveBad, c->MaxBad, c->ReceiveTimeoutUs, NULL, NULL};
}

typedef struct XL6XtpReaderOwner {
    xrtownershipref reference;
    bool (*Hold)(const void*);
    bool (*Drop)(const void*);
} XL6XtpReaderOwner;

typedef struct XL6XtpReaderEvents {
    xtpflow (*Frame)(xtpreader*, const xtpframeview*, void*);
    void (*Drop)(xtpreader*, xtpresult, void*);
    void* Data;
} XL6XtpReaderEvents;

typedef struct XL6XtpReader {
    xtpreader* Native;
    XL6XtpReaderOwner Owner;
    xtpreadprogress LastProgress;
    bool Dispatching;
} XL6XtpReader;

extern const XL6_ForeignViewDescriptorV1 xl6XtpReaderPolicy;
void xl6XtpReaderConfigInit(XL6XtpReaderConfig*);
int xl6XtpReaderCreate(const XL6XtpReaderConfig*, const XL6XtpReaderEvents*,
                       const XL6XtpReaderOwner*, XL6XtpReader**);
void xl6XtpReaderRollback(XL6XtpReader*);

static inline int xl6XtpReaderInput(XL6XtpReader* reader, const void* input, size_t size,
    bool recordEnd, uint64_t nowUs, xtpreadprogress* progress)
{
    if (reader->Dispatching) return XTP_E_ARGUMENT;
    reader->Dispatching = true;
    int result = xtpReaderInput(reader->Native, (xbytesview){input, size}, recordEnd, nowUs, progress);
    /* The checked call may throw on OOM or a callback error, hiding its tuple.
     * Invalid arguments leave the previous completed input unchanged. */
    if (result != XTP_E_ARGUMENT) reader->LastProgress = *progress;
    reader->Dispatching = false;
    return result;
}

static inline int xl6XtpReaderRange(XL6XtpReader* reader, const void* input, size_t size,
    size_t offset, size_t count, bool recordEnd, uint64_t nowUs, xtpreadprogress* progress)
{
    if (offset > size || count > size - offset) return XTP_E_ARGUMENT;
    const uint8_t* first = count ? (const uint8_t*)input + offset : NULL;
    return xl6XtpReaderInput(reader, first, count, recordEnd, nowUs, progress);
}

static inline int xl6XtpReaderDrive(XL6XtpReader* reader, uint64_t nowUs, uint64_t* due)
{
    if (reader->Dispatching) return XTP_E_ARGUMENT;
    reader->Dispatching = true;
    int result = xtpReaderDrive(reader->Native, nowUs, due);
    reader->Dispatching = false;
    return result;
}

static inline int xl6XtpReaderResume(XL6XtpReader* reader) { return xtpReaderResume(reader->Native); }
static inline int xl6XtpReaderReset(XL6XtpReader* reader)
{
    int result = xtpReaderReset(reader->Native);
    if (result == XTP_OK) reader->LastProgress = (xtpreadprogress){0};
    return result;
}

static inline void xl6XtpReaderProgress(const XL6XtpReader* reader, xtpreadprogress* progress)
{
    *progress = reader->LastProgress;
}

static inline int xl6XtpReaderEnd(XL6XtpReader* reader, uint64_t nowUs)
{
    return xtpReaderEnd(reader->Native, nowUs);
}

static inline int xl6XtpReaderInfo(const XL6XtpReader* reader, xtpreaderinfo* info)
{
    return xtpReaderInfo(reader->Native, info);
}

static inline int xl6XtpReaderViewInfo(const xtpreader* reader, xtpreaderinfo* info)
{
    return xtpReaderInfo(reader, info);
}

#endif
