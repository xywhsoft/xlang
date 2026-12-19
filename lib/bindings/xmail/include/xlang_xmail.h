#ifndef XLANG_XMAIL_H
#define XLANG_XMAIL_H

#include <xrt.h>
/* Absolute-deadline operations used by the matched XMail transport. */
XRT_API xnetstream* __xrtNetConnect(
	xnetengine* pEngine,
	xnetresolver* pResolver,
	cstr sHost,
	uint16 iPort,
	const xnetdialconfig* pConfig,
	const xnetstreamevents* pStreamEvents,
	ptr pStreamData,
	double iDeadline,
	xcancel* pCancel
);
XRT_API xnetbytes* __xrtNetStreamRecv(
	xnetstream* pStream,
	size_t iMaxBytes,
	double iDeadline,
	xcancel* pCancel
);
XRT_API bool __xrtNetStreamWait(
	xnetstream* pStream,
	xnetstreamwait Wait,
	double iDeadline,
	xcancel* pCancel
);

#define XMAIL_MODULE_ALL
#include "../vendor/xmail.h"

/* Store scalars before xlang unwinds a failed @c_output. The original XRT
 * diagnostic stays with the caller. No borrowed pointers escape the call. */
typedef struct XL6MailWriteReport {
    size_t Size;
    int Status;
    bool Ok;
    bool HasSize;
} XL6MailWriteReport;

static inline int xl6MailRecordWrite(XL6MailWriteReport* report, int status, size_t length)
{
    if (report) {
        report->Status = status;
        report->Ok = status == 1;
        report->HasSize = length != SIZE_MAX;
        report->Size = report->HasSize ? length : 0;
    }
    return status;
}

/* XRT returns an allocation plus a length. Present the two outputs to the
 * compiler's xrt ownership contract without a second scan or payload copy. */
static inline int xl6MailCrlf(xstrview text, char** output, size_t* length)
{
    *output = xrtMailCrlf(text, length);
    return *output ? 0 : -1;
}

static inline int xl6MailCharsetToUtf8(xstrview charset, xbytesview source, char** output, size_t* length)
{
    *output = xrtMailCharsetToUtf8(charset, source, length);
    return *output ? 0 : -1;
}

static inline int xl6MailBase64(const void* data, size_t size, size_t lineSize, char** output, size_t* length)
{
    *output = xrtMailBase64(data, size, lineSize, length);
    return *output ? 0 : -1;
}

static inline int xl6MailBase64Decode(xstrview text, unsigned char** output, size_t* length)
{
    *output = xrtMailBase64Decode(text, length);
    return *output ? 0 : -1;
}

static inline int xl6MailQp(const void* data, size_t size, size_t lineSize, uint32 flags, char** output, size_t* length)
{
    *output = xrtMailQp(data, size, lineSize, flags, length);
    return *output ? 0 : -1;
}

static inline int xl6MailQpDecode(xstrview text, uint32 flags, unsigned char** output, size_t* length)
{
    *output = xrtMailQpDecode(text, flags, length);
    return *output ? 0 : -1;
}

static inline int xl6MailHeaderUnfold(xstrview value, char** output, size_t* length)
{
    *output = xrtMailHeaderUnfold(value, length);
    return *output ? 0 : -1;
}

static inline int xl6MailHeader(xstrview name, xstrview value, size_t lineSize, char** output, size_t* length)
{
    *output = xrtMailHeader(name, value, lineSize, length);
    return *output ? 0 : -1;
}

static inline int xl6MailCrlfWrite(xstrview text, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailCrlfWrite(text, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6MailCharsetToUtf8Write(xstrview charset, xbytesview source, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailCharsetToUtf8Write(charset, source, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6MailBase64Write(const void* data, size_t size, size_t lineSize, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailBase64Write(data, size, lineSize, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6MailBase64DecodeWrite(xstrview text, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailBase64DecodeWrite(text, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6MailQpWrite(const void* data, size_t size, size_t lineSize, uint32 flags,
    void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailQpWrite(data, size, lineSize, flags, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6MailQpDecodeWrite(xstrview text, uint32 flags, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailQpDecodeWrite(text, flags, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6MailHeaderUnfoldWrite(xstrview value, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailHeaderUnfoldWrite(value, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

static inline int xl6MailHeaderWrite(xstrview name, xstrview value, size_t lineSize, void* output, size_t capacity, XL6MailWriteReport* report, size_t* length)
{
    *length = SIZE_MAX;
    int ok = xrtMailHeaderWrite(name, value, lineSize, output, capacity, length);
    return xl6MailRecordWrite(report, ok, *length);
}

#endif
