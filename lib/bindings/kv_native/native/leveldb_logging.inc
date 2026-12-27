// LevelDB calls Logv on its own threads. Keep the formatting and the queue
// entirely native. The caller receives a copy after the log lock is released.
#include <cstdio>

namespace {

class MemoryLog final : public leveldb::Logger {
    struct Entry {
        size_t length;
        uint64_t sequence;
        bool truncated;
    };

    std::mutex lock;
    std::vector<Entry> entries;
    std::vector<char> bytes;
    const size_t stride;
    size_t first = 0;
    XlLevelLogActivity stats{};
    std::atomic<uint64_t> rejected{0};

public:
    // Keep one spare slot. A formatting failure must not evict an older line.
    MemoryLog(size_t records, size_t limit)
        : entries(records + 1), bytes((records + 1) * (limit + 1)), stride(limit + 1) {}

    void Logv(const char *format, std::va_list args) noexcept override
    {
        try {
            std::lock_guard<std::mutex> guard(lock);
            const size_t tail = (first + stats.pending) % entries.size();
            char *line = bytes.data() + tail * stride;
            std::va_list copy;
            va_copy(copy, args);
            const int size = std::vsnprintf(line, stride, format, copy);
            va_end(copy);
            if (size < 0) {
                ++rejected;
                return;
            }
            const size_t length = static_cast<size_t>(size);
            const bool truncated = length >= stride;
            entries[tail] = {std::min(length, stride - 1), ++stats.received, truncated};
            if (truncated) ++stats.truncated;
            if (stats.pending == entries.size() - 1) {
                first = (first + 1) % entries.size();
                ++stats.evicted;
            } else {
                ++stats.pending;
            }
        } catch (...) {
            // No exception is allowed to escape a LevelDB worker.
            ++rejected;
        }
    }

    XlLevelLogActivity activity()
    {
        std::lock_guard<std::mutex> guard(lock);
        XlLevelLogActivity result = stats;
        result.rejected = rejected.load();
        return result;
    }

    void take(void **data, size_t *length, uint64_t *sequence, int *truncated)
    {
        std::lock_guard<std::mutex> guard(lock);
        if (!stats.pending) return;
        const Entry &item = entries[first];
        *data = copy_bytes(Slice(bytes.data() + first * stride, item.length));
        if (!*data) throw std::bad_alloc(); // Preserve the entry for retry.
        *length = item.length;
        *sequence = item.sequence;
        *truncated = item.truncated;
        first = (first + 1) % entries.size();
        --stats.pending;
    }
};

MemoryLog *memory_log(void *logger)
{
    auto *handle = static_cast<leveldb_logger_t *>(logger);
    return handle ? dynamic_cast<MemoryLog *>(handle->rep) : nullptr;
}

} // namespace

void xl_leveldb_memory_logger(size_t records, size_t limit, void **provider, void **error)
{
    *provider = nullptr;
    *error = capture([&] {
        if (!records || !limit || records > 65536 || limit > 65536 || records * limit > (1u << 24))
            return Status::InvalidArgument("Invalid LevelDB log capacity");
        std::unique_ptr<LogProviderOwner> owner(new LogProviderOwner);
        owner->handle.rep = new MemoryLog(records, limit);
        *provider = owner.release()->publish();
        return Status::OK();
    });
}

void xl_leveldb_log_activity(void *logger, XlLevelLogActivity *result, void **error)
{
    *result = {};
    *error = capture([&] {
        auto *log = memory_log(logger);
        if (!log) return Status::InvalidArgument("Expected a LevelDB memory log");
        *result = log->activity();
        return Status::OK();
    });
}

void xl_leveldb_log_take(void *logger, void **data, size_t *length, uint64_t *sequence,
                         int *truncated, void **error)
{
    *data = nullptr;
    *length = 0;
    *sequence = 0;
    *truncated = 0;
    *error = capture([&] {
        auto *log = memory_log(logger);
        if (!log) return Status::InvalidArgument("Expected a LevelDB memory log");
        log->take(data, length, sequence, truncated);
        return Status::OK();
    });
}
