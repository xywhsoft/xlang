// Each ABI is compiled in its own translation unit. Do not dereference
// a callback parameter as a Window*. Late messages must be harmless, even
// when a new window has been allocated at exactly the same address.
static std::mutex debug_mutex;
static DebugLog *debug_logs = nullptr;
static uintptr_t debug_serial = 0;

void SC_CALLBACK debug_output(LPVOID opaque, UINT source, UINT severity, LPCWSTR text, UINT length)
{
    const uintptr_t token = reinterpret_cast<uintptr_t>(opaque);
    if (!token) return;
    try {
        std::lock_guard<std::mutex> guard(debug_mutex);
        DebugLog *log = debug_logs;
        while (log && log->token != token) log = log->next;
        if (!log) return;

        void *data = nullptr;
        size_t size = 0;
        if (log->count == log->messages.size() || length > 65536 ||
            copy_utf16(text, length, &data, &size) != HV_OK || size > 1048576 - log->bytes) {
            std::free(data);
            if (log->dropped != UINT64_MAX) ++log->dropped;
            return;
        }
        auto &slot = log->messages[(log->head + log->count) % log->messages.size()];
        slot.source = source;
        slot.severity = severity;
        slot.length = size;
        slot.data.reset(data);
        log->bytes += size;
        ++log->count;
    } catch (...) {
        // No C++ exception may escape through the engine callback.
    }
}

void detach_debug(Window *window, bool unregister)
{
    DebugLog &log = window->diagnostics;
    {
        std::lock_guard<std::mutex> guard(debug_mutex);
        if (!log.token) return;
        DebugLog **link = &debug_logs;
        while (*link && *link != &log) link = &(*link)->next;
        if (*link) *link = log.next;
        log.token = 0;
        log.next = nullptr;
    }
    // The SDK may emit a message synchronously while changing its sink.
    if (unregister && window->handle)
        window->api->SciterSetupDebugOutput(window->handle, nullptr, nullptr);
}

int window_debug(void *opaque, unsigned capacity)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterSetupDebugOutput) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    if (!capacity) {
        detach_debug(window, true);
        return HV_OK;
    }
    if (capacity > 4096) return XL_SCITER_BAD_INPUT;
    try {
        auto &log = window->diagnostics;
        uintptr_t token;
        {
            std::lock_guard<std::mutex> guard(debug_mutex);
            if (log.token) return XL_SCITER_BUSY;
            if (debug_serial == UINTPTR_MAX) return XL_SCITER_REJECTED;
            // Retain old unread messages if creating a new queue fails.
            std::vector<DebugMessage> fresh(capacity);
            log.messages.swap(fresh);
            log.head = log.count = log.bytes = log.dropped = 0;
            token = log.token = ++debug_serial;
            log.next = debug_logs;
            debug_logs = &log;
        }
        window->api->SciterSetupDebugOutput(window->handle, reinterpret_cast<LPVOID>(token), debug_output);
        return HV_OK;
    } catch (...) {
        return XL_SCITER_NO_MEMORY;
    }
}

int window_debug_status(void *opaque, unsigned *queued, uint64_t *dropped, int *active)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    std::lock_guard<std::mutex> guard(debug_mutex);
    auto &log = window->diagnostics;
    *queued = static_cast<unsigned>(log.count);
    *dropped = log.dropped;
    *active = log.token != 0;
    return HV_OK;
}

int window_next_debug(void *opaque, unsigned *source, unsigned *severity, void **data, size_t *size)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    std::lock_guard<std::mutex> guard(debug_mutex);
    auto &log = window->diagnostics;
    if (!log.count) return HV_OK;
    auto &slot = log.messages[log.head];
    *source = slot.source;
    *severity = slot.severity;
    *size = slot.length;
    *data = slot.data.release();
    log.bytes -= slot.length;
    log.head = (log.head + 1) % log.messages.size();
    --log.count;
    return HV_OK_TRUE;
}

int window_host_attached(void *opaque, int *attached)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterGetCallbackParam) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    *attached = window->api->SciterGetCallbackParam(window->handle) == window;
    return HV_OK;
}
