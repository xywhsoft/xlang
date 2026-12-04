/* 压缩库的 Reader 配额回归；只用公开接口，不修改流实现。 */
typedef struct {
    xbytesview Data;
    size_t Offset, Limit, Step;
    unsigned Reads, Closes, Finals;
    bool Overread;
    xerror* Cause;
} budget_probe;

static bool budget_source(ptr user, ptr data, size_t request, size_t* count)
{
    budget_probe* p = user;
    ++p->Reads;
    *count = 0;
    if (p->Limit) {
        size_t room = p->Offset < p->Limit ? p->Limit - p->Offset : 1;
        if (request > room) p->Overread = true;
    }
    if (p->Cause && p->Offset == p->Limit) {
        xrtSetError(p->Cause);
        return false;
    }
    size_t n = p->Data.Size - p->Offset;
    if (n > request) n = request;
    if (n > p->Step) n = p->Step;
    if (n) memcpy(data, p->Data.Data + p->Offset, n);
    p->Offset += n;
    *count = n;
    return true;
}

static bool budget_close(ptr user) { ++((budget_probe*)user)->Closes; return true; }
static bool budget_progress(const xrtprogress* progress, ptr user)
{
    budget_probe* p = user;
    assert(progress->iInputBytes <= p->Data.Size && (!p->Limit || progress->iInputBytes <= p->Limit));
    p->Finals += (progress->iFlags & XRT_PROGRESS_FINAL) != 0;
    return true;
}

#ifndef BUDGET_PROBE_ERROR
#define BUDGET_PROBE_ERROR BUDGET_LIMIT
#endif

static bool budget_case(xbytesview bytes, size_t step, size_t limit, bool decode,
    bool probe_error, bool notify, xbytesview plain)
{
    const bool excess = limit && limit < bytes.Size;
    const bool success = !excess && !probe_error;
    budget_probe probe = {bytes, 0, limit, step, 0, 0, 0, false, NULL};
    xreaderops ops = {0};
    ops.Read = budget_source;
    ops.Close = budget_close;
    if (probe_error) {
        /* Kind/code 与探测错误相同，外部 Reader 自己的错误仍必须原样保留。 */
        probe.Cause = xrtErrorCreate(XERR_RANGE, "test.codec.budget", XIO_ERROR_LIMIT, "backend probe marker");
        assert(probe.Cause);
    }
    xreader* reader = xrtReaderCreate(&ops, &probe);
    xbuffer* buffer = xrtBufferCreate();
    xwriter* writer = xrtWriterFromBuffer(buffer);
    BUDGET_OPTIONS options;
    BUDGET_ERROR error;
    BUDGET_API(OptionsInit)(&options);
    options.tLimits.iMaxInputBytes = limit;
    assert(reader && buffer && writer);
    xrtprogressproc on_progress = notify ? budget_progress : NULL;
    bool ok = decode ? BUDGET_API(DecompressStream)(reader, writer, &options, on_progress, &probe, &error) :
        BUDGET_API(CompressStream)(reader, writer, &options, on_progress, &probe, &error);
    bool matches = ok == success && !probe.Overread && probe.Closes == 0 &&
        probe.Finals == (unsigned)(notify && success);
    const xerror* cause = xrtGetError();
    if (probe_error) {
        matches = matches && cause == probe.Cause && error.iCode == BUDGET_PROBE_ERROR &&
            error.iBackendCode == XIO_ERROR_LIMIT && error.iInputOffset == limit &&
            probe.Offset == limit && strcmp(error.sMessage, "backend probe marker") == 0;
    } else if (excess) {
        /* 部分 C 核心只填错误快照，由外层文件或语言适配发布。 */
#ifdef BUDGET_LIMIT_SNAPSHOT_ONLY
        matches = matches && cause == NULL;
#else
        matches = matches && cause && strcmp(xrtErrorDomain(cause), "xlang.extlib." BUDGET_NAME) == 0;
#endif
        matches = matches && error.iCode == BUDGET_LIMIT && error.iBackendCode == 0 && error.iInputOffset == limit &&
            strstr(error.sMessage, "maxInput") && probe.Offset == limit + 1;
        xrtClearError();
        const unsigned reads = probe.Reads;
        uint8 next = 0;
        size_t count = 0;
        bool replayed = xrtReaderRead(reader, &next, 1, &count) && count == 1 &&
            next == bytes.Data[limit] && reads == probe.Reads;
        matches = matches && replayed;
    } else if (ok) {
        matches = matches && cause == NULL && error.iCode == 0 && probe.Offset == bytes.Size;
        xbuffer* decoded = NULL;
        if (!decode)
            matches = BUDGET_API(Decompress)(buffer->Data, buffer->Size, NULL, &decoded, NULL) && matches;
        xbuffer* result = decode ? buffer : decoded;
        matches = matches && result && result->Size == plain.Size && memcmp(result->Data, plain.Data, plain.Size) == 0;
        xrtBufferDestroy(decoded);
    }
    if (!matches)
        fprintf(stderr, "%s reader budget decode=%d limit=%zu step=%zu error=%d notify=%d pos=%zu code=%d\n",
            BUDGET_NAME, decode, limit, step, probe_error, notify, probe.Offset, error.iCode);
    xrtClearError();
    assert(xrtReaderDestroy(reader) && probe.Closes == 1 && xrtWriterDestroy(writer));
    xrtBufferDestroy(buffer);
    xrtErrorFree(probe.Cause);
    xrtClearError();
    return matches;
}

static int reader_budgets(void)
{
    static const uint8 text[] = "Reader retains bytes above a hard input limit.";
    static const size_t steps[] = {1, 7, SIZE_MAX};
    static uint8 large[65539];
    const xbytesview plain = {text, sizeof(text) - 1};
    const xbytesview long_body = {large, sizeof(large)};
    xbuffer* frame = NULL;
    unsigned cases = 0, errors = 0;
    assert(BUDGET_API(Compress)(plain.Data, plain.Size, NULL, &frame, NULL));
    const size_t frame_size = frame->Size;
    assert(xrtBufferAppend(frame, (xbytesview){(const uint8*)"XY", 2}));
    for (unsigned decode = 0; decode < 2; ++decode) {
        xbytesview bytes = decode ? (xbytesview){frame->Data, frame_size} : plain;
        const size_t limits[] = {0, bytes.Size, bytes.Size + 1, 1, bytes.Size - 1, bytes.Size, bytes.Size};
        for (size_t i = 0; i < sizeof(limits) / sizeof(limits[0]); ++i) {
            /* 第七种：完整帧之后还有数据；解码成功并不意味着到达 EOF。 */
            xbytesview source = i == 6 ? (decode ? xrtBufferView(frame) : long_body) : bytes;
            for (size_t j = 0; j < sizeof(steps) / sizeof(steps[0]); ++j)
                for (unsigned notify = 0; notify < 2; ++notify) {
                    ++cases;
                    errors += !budget_case(source, steps[j], limits[i], decode != 0, i == 5, notify != 0, plain);
                }
        }
    }
    ++cases;
    errors += !budget_case(long_body, SIZE_MAX, 65537, false, false, false, plain);
    printf("%s reader budgets: %u cases, %u failures\n", BUDGET_NAME, cases, errors);
    xrtBufferDestroy(frame);
    return errors != 0;
}
