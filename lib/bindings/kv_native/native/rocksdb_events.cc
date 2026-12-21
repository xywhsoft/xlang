// Event callbacks run on RocksDB threads. Copy the information before returning
// to the engine. Never retain a callback's temporary DB handle or status pointer.
#include "../include/rocksdb_events_abi.h"
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <rocksdb/listener.h>
#include <rocksdb/options.h>
#include <rocksdb/version.h>
static_assert(ROCKSDB_MAJOR == 9 && ROCKSDB_MINOR == 11 && ROCKSDB_PATCH == 2,
              "Recheck the private options wrapper in db/c.cc for a new SDK");
// The pinned 9.11.2 C API has no event listeners. This is its complete wrapper.
struct rocksdb_options_t { ROCKSDB_NAMESPACE::Options rep; };
#endif

namespace {
enum Kind {
    FlushStart = 1, FlushDone, CompactStart, CompactDone, SubStart, SubDone,
    Ingest, BackgroundError, Stall, Sealed
};

struct Snapshot {
    int kind = 0;
    unsigned reason = 0;
    std::string family, path, error;
    uint64_t smallest = 0, largest = 0, first = 0, earliest = 0, entries = 0, deletes = 0;
    bool slowdown = false, stop = false, reset = false;
    int previous = 0, current = 0, base = 0, output = 0;
    uint64_t thread = 0, micros = 0, corrupt = 0, in_records = 0, out_records = 0;
    uint64_t in_bytes = 0, out_bytes = 0, in_files = 0, at_output = 0;
    std::vector<std::string> inputs, outputs;
    size_t used = 0, budget;

    Snapshot(Kind type, size_t limit) : kind(type), budget(limit) {}

    void charge(size_t bytes) {
        if (bytes > budget - used) throw std::bad_alloc();
        used += bytes;
    }

    void assign(std::string& target, const char *bytes, size_t length) {
        charge(length);
        if (length) target.assign(bytes, length);
    }

    void reserve(std::vector<std::string>& files, size_t count) {
        if (count > (budget - used) / sizeof(std::string)) throw std::bad_alloc();
        charge(count * sizeof(std::string));
        files.reserve(count);
    }
};

class Inbox {
    std::mutex mutex;
    std::vector<std::unique_ptr<Snapshot>> slots;
    size_t head = 0, count = 0, used = 0;
    const size_t budget;
    std::atomic<uint64_t> dropped{0};
    std::atomic<bool> closed{false};
    unsigned reset_reason = 0;
    std::string reset_error;
    uint64_t reset_count = 0;

    std::unique_ptr<Snapshot> pop() {
        auto value = std::move(slots[head]);
        used -= value->used;
        head = (head + 1) % slots.size();
        --count;
        return value;
    }

public:
    Inbox(size_t capacity, size_t limit) : slots(capacity), budget(limit) {}

    int arm(unsigned reason, const char *error, size_t length) {
#ifdef _WIN32
        constexpr unsigned last_reason = 7; // 11.1.1 adds kAsyncFileOpen.
#else
        constexpr unsigned last_reason = 6;
#endif
        if (reason > last_reason || !error || !length || length > budget ||
            std::memchr(error, '\0', length)) return -1;
        std::string match(error, length);
        std::lock_guard<std::mutex> guard(mutex);
        if (closed.load()) return -1;
        if (!reset_error.empty()) return 0;
        reset_reason = reason;
        reset_error.swap(match);
        return 1;
    }

    bool cancel() {
        std::string removed;
        std::lock_guard<std::mutex> guard(mutex);
        reset_error.swap(removed);
        return !removed.empty();
    }

    bool resets(uint64_t *total) {
        std::lock_guard<std::mutex> guard(mutex);
        *total = reset_count;
        return !reset_error.empty();
    }

    using Reset = void (*)(void *) noexcept;
    template<typename Fill> void submit(Kind kind, Fill fill, void *status = nullptr,
                                        Reset reset = nullptr) noexcept {
        if (closed.load()) return;
        try {
            auto entry = std::make_unique<Snapshot>(kind, budget);
            fill(*entry);
            std::lock_guard<std::mutex> guard(mutex);
            if (closed.load()) return;
            // The borrowed status dies on return. Only consume a rule once
            // the complete original error fits, before publishing the snapshot.
            if (kind == BackgroundError && status && reset && !reset_error.empty() &&
                reset_reason == entry->reason && reset_error == entry->error) {
                reset(status);
                entry->reset = true;
                ++reset_count;
                reset_error.clear();
            }
            while (count == slots.size() || entry->used > budget - used) {
                pop();
                ++dropped;
            }
            used += entry->used;
            slots[(head + count) % slots.size()] = std::move(entry);
            ++count;
        } catch (...) {
            // No exception may cross a worker callback. Discard a partial event.
            ++dropped;
        }
    }

    void stats(size_t *size, uint64_t *lost) {
        std::lock_guard<std::mutex> guard(mutex);
        *size = count;
        *lost = dropped.load();
    }

    Snapshot *take() {
        std::lock_guard<std::mutex> guard(mutex);
        return count ? pop().release() : nullptr;
    }

    void close() {
        std::lock_guard<std::mutex> guard(mutex);
        closed.store(true);
        std::string().swap(reset_error);
        std::vector<std::unique_ptr<Snapshot>>().swap(slots);
        count = used = 0;
    }
};

using Receiver = std::shared_ptr<Inbox>;

#ifdef _WIN32
// The C listener assumes that every callback, including destruction, is set.
static Inbox& inbox(void *state) { return **static_cast<Receiver *>(state); }
static void destroy_receiver(void *state) { delete static_cast<Receiver *>(state); }

template<typename Info, typename Get>
void copy_field(Snapshot& event, std::string& text, const Info *info, Get get) {
    size_t size = 0;
    auto value = get(info, &size);
    event.assign(text, value, size);
}

static void status_text(Snapshot& e, char *error) {
    std::unique_ptr<char, decltype(&rocksdb_free)> release(error, rocksdb_free);
    if (error) e.assign(e.error, error, std::strlen(error));
}

template<Kind kind>
void flush(void *state, rocksdb_t *, const rocksdb_flushjobinfo_t *info) {
    inbox(state).submit(kind, [&](Snapshot& e) {
        copy_field(e, e.family, info, rocksdb_flushjobinfo_cf_name);
        copy_field(e, e.path, info, rocksdb_flushjobinfo_file_path);
        e.reason = rocksdb_flushjobinfo_flush_reason(info);
        if (kind == FlushDone) {
            e.smallest = rocksdb_flushjobinfo_smallest_seqno(info);
            e.largest = rocksdb_flushjobinfo_largest_seqno(info);
            e.slowdown = rocksdb_flushjobinfo_triggered_writes_slowdown(info) != 0;
            e.stop = rocksdb_flushjobinfo_triggered_writes_stop(info) != 0;
        }
    });
}

static void paths(Snapshot& e, const rocksdb_compactionjobinfo_t *info, bool output) {
    auto& dest = output ? e.outputs : e.inputs;
    size_t count = output ? rocksdb_compactionjobinfo_output_files_count(info)
                          : rocksdb_compactionjobinfo_input_files_count(info);
    auto get = output ? rocksdb_compactionjobinfo_output_file_at : rocksdb_compactionjobinfo_input_file_at;
    e.reserve(dest, count);
    for (size_t i = 0; i < count; ++i) {
        size_t size = 0;
        auto path = get(info, i, &size);
        e.assign(dest.emplace_back(), path, size);
    }
}

template<Kind kind>
void compact(void *state, rocksdb_t *, const rocksdb_compactionjobinfo_t *info) {
    inbox(state).submit(kind, [&](Snapshot& e) {
        copy_field(e, e.family, info, rocksdb_compactionjobinfo_cf_name);
        e.reason = rocksdb_compactionjobinfo_compaction_reason(info);
        e.base = rocksdb_compactionjobinfo_base_input_level(info);
        e.output = rocksdb_compactionjobinfo_output_level(info);
        paths(e, info, false);
        if (kind != CompactDone) return;
        paths(e, info, true);
        e.micros = rocksdb_compactionjobinfo_elapsed_micros(info);
        e.corrupt = rocksdb_compactionjobinfo_num_corrupt_keys(info);
        e.in_records = rocksdb_compactionjobinfo_input_records(info);
        e.out_records = rocksdb_compactionjobinfo_output_records(info);
        e.in_bytes = rocksdb_compactionjobinfo_total_input_bytes(info);
        e.out_bytes = rocksdb_compactionjobinfo_total_output_bytes(info);
        e.in_files = rocksdb_compactionjobinfo_num_input_files(info);
        e.at_output = rocksdb_compactionjobinfo_num_input_files_at_output_level(info);
        char *error = nullptr;
        rocksdb_compactionjobinfo_status(info, &error);
        status_text(e, error);
    });
}

template<Kind kind>
void subcompact(void *state, const rocksdb_subcompactionjobinfo_t *info) {
    inbox(state).submit(kind, [&](Snapshot& e) {
        copy_field(e, e.family, info, rocksdb_subcompactionjobinfo_cf_name);
        e.reason = rocksdb_subcompactionjobinfo_compaction_reason(info);
        e.base = rocksdb_subcompactionjobinfo_base_input_level(info);
        e.output = rocksdb_subcompactionjobinfo_output_level(info);
        e.thread = rocksdb_subcompactionjobinfo_thread_id(info);
        if (kind == SubDone) {
            char *error = nullptr;
            rocksdb_subcompactionjobinfo_status(info, &error);
            status_text(e, error);
        }
    });
}

static void ingest(void *state, rocksdb_t *, const rocksdb_externalfileingestioninfo_t *info) {
    inbox(state).submit(Ingest, [&](Snapshot& e) {
        copy_field(e, e.family, info, rocksdb_externalfileingestioninfo_cf_name);
        copy_field(e, e.path, info, rocksdb_externalfileingestioninfo_internal_file_path);
    });
}

static void background(void *state, uint32_t reason, rocksdb_status_ptr_t *status) {
    inbox(state).submit(BackgroundError, [&](Snapshot& e) {
        e.reason = reason;
        char *error = nullptr;
        if (status) rocksdb_status_ptr_get_error(status, &error);
        status_text(e, error);
    }, status, [](void *value) noexcept {
        rocksdb_reset_status(static_cast<rocksdb_status_ptr_t *>(value));
    });
}

// The opaque pointers address WriteStallCondition, a scoped enum with default
// underlying type int in the pinned 11.1.1 types.h. Avoid aliasing the enum.
static int condition(const rocksdb_writestallcondition_t *value) {
    int result;
    std::memcpy(&result, value, sizeof(result));
    return result;
}

static void stall(void *state, const rocksdb_writestallinfo_t *info) {
    inbox(state).submit(Stall, [&](Snapshot& e) {
        copy_field(e, e.family, info, rocksdb_writestallinfo_cf_name);
        e.previous = condition(rocksdb_writestallinfo_prev(info));
        e.current = condition(rocksdb_writestallinfo_cur(info));
    });
}

static void sealed(void *state, const rocksdb_memtableinfo_t *info) {
    inbox(state).submit(Sealed, [&](Snapshot& e) {
        copy_field(e, e.family, info, rocksdb_memtableinfo_cf_name);
        e.first = rocksdb_memtableinfo_first_seqno(info);
        e.earliest = rocksdb_memtableinfo_earliest_seqno(info);
        e.entries = rocksdb_memtableinfo_num_entries(info);
        e.deletes = rocksdb_memtableinfo_num_deletes(info);
    });
}

struct Subscription {
    Receiver queue;
    rocksdb_eventlistener_t *pending;

    Subscription(size_t count, size_t bytes) : queue(std::make_shared<Inbox>(count, bytes)) {
        auto owner = std::make_unique<Receiver>(queue);
        pending = rocksdb_eventlistener_create(owner.get(), destroy_receiver, flush<FlushStart>, flush<FlushDone>,
            compact<CompactStart>, compact<CompactDone>, subcompact<SubStart>, subcompact<SubDone>,
            ingest, background, stall, sealed);
        if (!pending) throw std::bad_alloc();
        owner.release();
    }

    int attach(rocksdb_options_t *options) {
        if (!pending) return 0;
        // The C wrapper constructs a shared_ptr from this pointer. Neither
        // the listener handle nor a second options object can adopt it again.
        rocksdb_options_add_eventlistener(options, std::exchange(pending, nullptr));
        return 1;
    }

    ~Subscription() {
        queue->close();
        if (pending) rocksdb_eventlistener_destroy(pending);
    }
};
#else
namespace db = ROCKSDB_NAMESPACE;

class Adapter final : public db::EventListener {
    Receiver queue;

    static void copy(Snapshot& e, std::string& field, const std::string& value) {
        e.assign(field, value.data(), value.size());
    }

    void flush(Kind kind, const db::FlushJobInfo& info) {
        queue->submit(kind, [&](Snapshot& e) {
            copy(e, e.family, info.cf_name);
            copy(e, e.path, info.file_path);
            e.reason = static_cast<unsigned>(info.flush_reason);
            if (kind == FlushDone) {
                e.smallest = info.smallest_seqno;
                e.largest = info.largest_seqno;
                e.slowdown = info.triggered_writes_slowdown;
                e.stop = info.triggered_writes_stop;
            }
        });
    }

    void compact(Kind kind, const db::CompactionJobInfo& info) {
        queue->submit(kind, [&](Snapshot& e) {
            copy(e, e.family, info.cf_name);
            e.reason = static_cast<unsigned>(info.compaction_reason);
            e.base = info.base_input_level;
            e.output = info.output_level;
            e.reserve(e.inputs, info.input_files.size());
            for (const auto& path : info.input_files) copy(e, e.inputs.emplace_back(), path);
            if (kind != CompactDone) return;
            e.reserve(e.outputs, info.output_files.size());
            for (const auto& path : info.output_files) copy(e, e.outputs.emplace_back(), path);
            if (!info.status.ok()) copy(e, e.error, info.status.ToString());
            e.micros = info.stats.elapsed_micros;
            e.corrupt = info.stats.num_corrupt_keys;
            e.in_records = info.stats.num_input_records;
            e.out_records = info.stats.num_output_records;
            e.in_bytes = info.stats.total_input_bytes;
            e.out_bytes = info.stats.total_output_bytes;
            e.in_files = info.stats.num_input_files;
            e.at_output = info.stats.num_input_files_at_output_level;
        });
    }

    void subcompact(Kind kind, const db::SubcompactionJobInfo& info) {
        queue->submit(kind, [&](Snapshot& e) {
            copy(e, e.family, info.cf_name);
            e.reason = static_cast<unsigned>(info.compaction_reason);
            e.base = info.base_input_level;
            e.output = info.output_level;
            e.thread = info.thread_id;
            if (kind == SubDone && !info.status.ok()) copy(e, e.error, info.status.ToString());
        });
    }

public:
    explicit Adapter(Receiver receiver) : queue(std::move(receiver)) {}

    void OnFlushBegin(db::DB *, const db::FlushJobInfo& info) override { flush(FlushStart, info); }
    void OnFlushCompleted(db::DB *, const db::FlushJobInfo& info) override { flush(FlushDone, info); }
    void OnCompactionBegin(db::DB *, const db::CompactionJobInfo& info) override { compact(CompactStart, info); }
    void OnCompactionCompleted(db::DB *, const db::CompactionJobInfo& info) override { compact(CompactDone, info); }
    void OnSubcompactionBegin(const db::SubcompactionJobInfo& info) override { subcompact(SubStart, info); }
    void OnSubcompactionCompleted(const db::SubcompactionJobInfo& info) override { subcompact(SubDone, info); }

    void OnExternalFileIngested(db::DB *, const db::ExternalFileIngestionInfo& info) override {
        queue->submit(Ingest, [&](Snapshot& e) {
            copy(e, e.family, info.cf_name);
            copy(e, e.path, info.internal_file_path);
        });
    }

    void OnBackgroundError(db::BackgroundErrorReason reason, db::Status *status) override {
        queue->submit(BackgroundError, [&](Snapshot& e) {
            e.reason = static_cast<unsigned>(reason);
            if (status && !status->ok()) copy(e, e.error, status->ToString());
        }, status, [](void *value) noexcept {
            *static_cast<db::Status *>(value) = db::Status::OK();
        });
    }

    void OnStallConditionsChanged(const db::WriteStallInfo& info) override {
        queue->submit(Stall, [&](Snapshot& e) {
            copy(e, e.family, info.cf_name);
            e.previous = static_cast<int>(info.condition.prev);
            e.current = static_cast<int>(info.condition.cur);
        });
    }

    void OnMemTableSealed(const db::MemTableInfo& info) override {
        queue->submit(Sealed, [&](Snapshot& e) {
            copy(e, e.family, info.cf_name);
            e.first = info.first_seqno;
            e.earliest = info.earliest_seqno;
            e.entries = info.num_entries;
            e.deletes = info.num_deletes;
        });
    }
};

struct Subscription {
    Receiver queue;
    std::shared_ptr<Adapter> pending;
    Subscription(size_t count, size_t bytes)
        : queue(std::make_shared<Inbox>(count, bytes)), pending(std::make_shared<Adapter>(queue)) {}
    int attach(rocksdb_options_t *options) {
        if (!pending) return 0;
        options->rep.listeners.push_back(pending);
        pending.reset();
        return 1;
    }
    ~Subscription() { queue->close(); }
};
#endif

static const Snapshot& snapshot(void *handle) { return *static_cast<const Snapshot *>(handle); }
static xbytesview view(const std::string& s) {
    return {reinterpret_cast<const unsigned char *>(s.c_str()), s.size()};
}
}  // namespace

void *xl_rocksdb_listener_new(size_t capacity, size_t max_bytes) {
    if (!capacity || capacity > 65536 || !max_bytes || max_bytes > 67108864) return nullptr;
    try { return new Subscription(capacity, max_bytes); }
    catch (...) { return nullptr; }
}

void xl_rocksdb_listener_close(void *listener) { delete static_cast<Subscription *>(listener); }

int xl_rocksdb_listener_attach_worker(void *listener, void *config) {
    if (!listener || !config) return 0;
    auto &pending = static_cast<Subscription *>(listener)->pending;
    if (!pending) return 0;
    try {
#ifdef _WIN32
        // As with Options, the C wrapper takes ownership exactly once.
        rocksdb_compaction_service_options_override_add_event_listener(
            static_cast<rocksdb_compaction_service_options_override_t *>(config),
            std::exchange(pending, nullptr));
#else
        auto *settings = static_cast<ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride *>(config);
        settings->listeners.push_back(pending);
        pending.reset();
#endif
        return 1;
    } catch (...) { return -1; }
}

int xl_rocksdb_listener_attach(void *listener, rocksdb_options_t *options) {
    try { return static_cast<Subscription *>(listener)->attach(options); }
    catch (...) { return -1; }
}

void xl_rocksdb_listener_stats(void *listener, size_t *count, uint64_t *dropped) {
    static_cast<Subscription *>(listener)->queue->stats(count, dropped);
}

int xl_rocksdb_listener_arm_reset(void *listener, unsigned reason, const char *error, size_t length) {
    try { return static_cast<Subscription *>(listener)->queue->arm(reason, error, length); }
    catch (...) { return -2; }
}

int xl_rocksdb_listener_cancel_reset(void *listener) {
    return static_cast<Subscription *>(listener)->queue->cancel();
}

int xl_rocksdb_listener_reset_stats(void *listener, uint64_t *total) {
    return static_cast<Subscription *>(listener)->queue->resets(total);
}

int xl_rocksdb_event_reset(void *event) { return snapshot(event).reset; }

void *xl_rocksdb_listener_take(void *listener) { return static_cast<Subscription *>(listener)->queue->take(); }
void xl_rocksdb_event_free(void *event) { delete static_cast<Snapshot *>(event); }

void xl_rocksdb_event_info(void *event, int *kind, unsigned *reason,
                           xbytesview *family, xbytesview *path, xbytesview *error) {
    const auto& e = snapshot(event);
    *kind = e.kind;
    *reason = e.reason;
    *family = view(e.family);
    *path = view(e.path);
    *error = view(e.error);
}

void xl_rocksdb_event_flush(void *event, uint64_t *smallest, uint64_t *largest, int *slowdown, int *stop) {
    const auto& e = snapshot(event);
    *smallest = e.smallest;
    *largest = e.largest;
    *slowdown = e.slowdown;
    *stop = e.stop;
}

void xl_rocksdb_event_memory(void *event, uint64_t *first, uint64_t *earliest,
                             uint64_t *entries, uint64_t *deletes) {
    const auto& e = snapshot(event);
    *first = e.first;
    *earliest = e.earliest;
    *entries = e.entries;
    *deletes = e.deletes;
}

void xl_rocksdb_event_stall(void *event, int *previous, int *current) {
    *previous = snapshot(event).previous;
    *current = snapshot(event).current;
}

void xl_rocksdb_event_levels(void *event, int *base, int *output, uint64_t *thread) {
    const auto& e = snapshot(event);
    *base = e.base;
    *output = e.output;
    *thread = e.thread;
}

void xl_rocksdb_event_stats(void *event, uint64_t *micros, uint64_t *corrupt,
                            uint64_t *in_records, uint64_t *out_records,
                            uint64_t *in_bytes, uint64_t *out_bytes, uint64_t *in_files, uint64_t *at_output) {
    const auto& e = snapshot(event);
    *micros = e.micros;
    *corrupt = e.corrupt;
    *in_records = e.in_records;
    *out_records = e.out_records;
    *in_bytes = e.in_bytes;
    *out_bytes = e.out_bytes;
    *in_files = e.in_files;
    *at_output = e.at_output;
}

size_t xl_rocksdb_event_files(void *event, int output) {
    const auto& e = snapshot(event);
    return (output ? e.outputs : e.inputs).size();
}

void xl_rocksdb_event_file(void *event, int output, size_t index, xbytesview *name) {
    const auto& e = snapshot(event);
    const auto& files = output ? e.outputs : e.inputs;
    *name = index < files.size() ? view(files[index]) : xbytesview{nullptr, 0};
}
