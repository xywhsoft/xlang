// Keep callbacks on the RocksDB side of the ABI. An xlang consumer pulls
// immutable copies and can answer on a different thread from the DB operation.
#include "../include/rocksdb_service_abi.h"
#include <atomic>
#include <chrono>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "kv_windows_text.h"
#else
#include <condition_variable>
#endif
#include <cstring>
#include <cstdlib>
#include <new>
#include <utility>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <stdexcept>
#include <unordered_map>

#include <rocksdb/table_properties.h>
#ifdef _WIN32
#include <rocksdb/options.h>
#include <rocksdb/version.h>
// db/c.cc has no C accessor for an existing factory. Copy the shared
// owner, never the vector slot. The stager pins all headers and the DLL.
static_assert(ROCKSDB_MAJOR == 11 && ROCKSDB_MINOR == 1 && ROCKSDB_PATCH == 1,
              "Recheck both wrappers against RocksDB db/c.cc");
struct rocksdb_options_t { ROCKSDB_NAMESPACE::Options rep; };
struct rocksdb_table_properties_collector_factory_t {
    std::shared_ptr<ROCKSDB_NAMESPACE::TablePropertiesCollectorFactory> rep;
};
using Collector = rocksdb_table_properties_collector_factory_t;
#else
struct Collector {
    std::shared_ptr<ROCKSDB_NAMESPACE::TablePropertiesCollectorFactory> rep;
};
#endif

#ifndef _WIN32
#include <rocksdb/db.h>
#include <rocksdb/table.h>
#include <rocksdb/slice_transform.h>
#include <rocksdb/file_checksum.h>
#include <rocksdb/sst_partitioner.h>
#include "rocksdb_worker_options.h"
#endif

namespace {
using Clock = std::chrono::steady_clock;

#ifdef _WIN32
constexpr int success = rocksdb_compactionservice_jobstatus_success;
constexpr int failure = rocksdb_compactionservice_jobstatus_failure;
constexpr int local = rocksdb_compactionservice_jobstatus_use_local;
#else
using namespace ROCKSDB_NAMESPACE;
constexpr int success = static_cast<int>(CompactionServiceJobStatus::kSuccess);
constexpr int failure = static_cast<int>(CompactionServiceJobStatus::kFailure);
constexpr int local = static_cast<int>(CompactionServiceJobStatus::kUseLocal);
#endif

struct Job {
    std::string db, identity, session, family, input, ticket;
    uint64_t id = 0;
    unsigned cf = 0;
    int priority = 0, reason = 0, base = -1, output = -1;
    bool full = false, manual = false, bottom = false, has_columns = false;
    Clock::time_point deadline;
    std::mutex mutex;
#ifdef _WIN32
    // The matched DLL has pthread_cond_timedwait but not the compiler's
    // pthread_cond_timedwait64 ABI. Keep timed waits on the Windows API.
    std::string db_utf8;
    HANDLE changed = nullptr;
    ~Job() {
        if (changed) CloseHandle(changed);
        if (canceled) rocksdb_open_and_compact_canceled_destroy(canceled);
    }
#else
    std::condition_variable changed;
#endif
    bool waiting = false;
    int status = local;
    std::string result, error;
    bool running = false;
#ifdef _WIN32
    unsigned char *canceled = nullptr;
#else
    std::atomic<bool> canceled{false};
#endif

    const std::string &path() const {
#ifdef _WIN32
        if (!db_utf8.empty()) return db_utf8;
#endif
        return db;
    }

    void cancel_worker() {
#ifdef _WIN32
        if (canceled) rocksdb_open_and_compact_canceled_set(canceled, 1);
#else
        canceled.store(true);
#endif
    }

    bool answer(int decision, const char *data = nullptr, size_t length = 0) {
        std::lock_guard<std::mutex> guard(mutex);
        if (!waiting || Clock::now() >= deadline) return false;
        if (decision == success) result.assign(data, length);
        if (decision != success) cancel_worker();
        status = decision;
        waiting = false;
#ifdef _WIN32
        SetEvent(changed);
#else
        changed.notify_all();
#endif
        return true;
    }
};
using Task = std::shared_ptr<Job>;

struct Inbox {
    const size_t capacity, max_bytes;
    const int wait_ms;
    std::mutex mutex;
    bool closed = false, attached = false;
    uint64_t serial = 0;
    std::deque<Task> ready;
    std::unordered_map<std::string, Task> pending;
    std::atomic<uint64_t> dropped{0}, timeouts{0}, installed{0}, failed{0};

    Inbox(size_t count, size_t bytes, int wait) : capacity(count), max_bytes(bytes), wait_ms(wait) {}

    // A zero timeout records the decision and immediately lets RocksDB do
    // its own compaction. A full queue must never block the engine.
    template<class Fill>
    Task schedule(const char *data, size_t length, Fill fill) {
        std::lock_guard<std::mutex> guard(mutex);
        if (closed) return {};
        if (ready.size() >= capacity || pending.size() >= capacity || length > max_bytes) {
            ++dropped;
            return {};
        }
        Task job = std::make_shared<Job>();
        fill(*job);
        size_t remaining = max_bytes - length;
        const std::string *fields[] = {&job->path(), &job->identity, &job->session, &job->family};
        for (auto *value : fields) {
            if (value->size() > remaining) {
                ++dropped;
                return {};
            }
            remaining -= value->size();
        }
        if (length) job->input.assign(data, length);
        if (wait_ms) {
#ifdef _WIN32
            job->changed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!job->changed) throw std::bad_alloc();
#endif
            job->ticket = std::to_string(++serial);
            job->deadline = Clock::now() + std::chrono::milliseconds(wait_ms);
            job->waiting = true;
        }
        ready.push_back(job);
        if (wait_ms) {
            try {
                pending.emplace(job->ticket, job);
            } catch (...) {
                ready.pop_back();
                throw;
            }
        }
        return job;
    }

    void remove(const std::string &ticket) {
        std::lock_guard<std::mutex> guard(mutex);
        pending.erase(ticket);
        for (auto it = ready.begin(); it != ready.end(); ++it) {
            if ((*it)->ticket == ticket) {
                ready.erase(it);
                break;
            }
        }
    }

    int wait(const std::string &ticket, std::string &result) {
        Task job;
        {
            std::lock_guard<std::mutex> guard(mutex);
            auto it = pending.find(ticket);
            if (it == pending.end()) return local;
            job = it->second;
        }
        int status;
        {
            std::unique_lock<std::mutex> guard(job->mutex);
#ifdef _WIN32
            if (job->waiting) {
                auto delay = std::chrono::ceil<std::chrono::milliseconds>(job->deadline - Clock::now());
                guard.unlock();
                if (delay.count() > 0) WaitForSingleObject(job->changed, static_cast<DWORD>(delay.count()));
                guard.lock();
            }
#else
            job->changed.wait_until(guard, job->deadline, [&] { return !job->waiting; });
#endif
            if (job->waiting) {
                job->waiting = false;
                job->cancel_worker();
                ++timeouts;
            }
            status = job->status;
            result.swap(job->result);
        }
        remove(ticket);
        return status;
    }

    void cancel(bool close) {
        std::lock_guard<std::mutex> guard(mutex);
        if (close) closed = true;
        for (auto &entry : pending) entry.second->answer(local);
        pending.clear();
        if (close || wait_ms) ready.clear();
    }

    void installation(int status) {
        if (status == success) ++installed;
        else ++failed;
    }
};

using Queue = std::shared_ptr<Inbox>;

#ifdef _WIN32
using Info = rocksdb_compactionservice_jobinfo_t;
using Response = rocksdb_compactionservice_scheduleresponse_t;

static Inbox &inbox(void *state) { return **static_cast<Queue *>(state); }
static void release_queue(void *state) { delete static_cast<Queue *>(state); }

static Response *schedule(void *state, const Info *info, const char *data, size_t length) noexcept {
    auto &q = inbox(state);
    Task job;
    try {
        job = q.schedule(data, length, [info](Job &j) {
            size_t n = 0;
            const char *value = rocksdb_compactionservice_jobinfo_t_get_db_name(info, &n);
            j.db.assign(value, n);
            // OpenAndCompact needs the original native path. Expose the same
            // UTF-8 path that the caller passed to the database constructor.
            UINT page = file_code_page();
            if (page != CP_UTF8) {
                std::unique_ptr<char, decltype(&std::free)> utf8(
                    convert_text(j.db.c_str(), page, CP_UTF8), std::free);
                if (!utf8) throw std::runtime_error("Unrepresentable RocksDB database path");
                j.db_utf8 = utf8.get();
            }
            value = rocksdb_compactionservice_jobinfo_t_get_db_id(info, &n);
            j.identity.assign(value, n);
            value = rocksdb_compactionservice_jobinfo_t_get_db_session_id(info, &n);
            j.session.assign(value, n);
            value = rocksdb_compactionservice_jobinfo_t_get_cf_name(info, &n);
            j.family.assign(value, n);
            j.cf = rocksdb_compactionservice_jobinfo_t_get_cf_id(info);
            j.id = rocksdb_compactionservice_jobinfo_t_get_job_id(info);
            j.priority = rocksdb_compactionservice_jobinfo_t_get_priority(info);
            j.reason = rocksdb_compactionservice_jobinfo_t_get_compaction_reason(info);
            j.base = rocksdb_compactionservice_jobinfo_t_get_base_input_level(info);
            j.output = rocksdb_compactionservice_jobinfo_t_get_output_level(info);
            j.full = rocksdb_compactionservice_jobinfo_t_is_full_compaction(info);
            j.manual = rocksdb_compactionservice_jobinfo_t_is_manual_compaction(info);
            j.bottom = rocksdb_compactionservice_jobinfo_t_is_bottommost_level(info);
            j.has_columns = true;
        });
        // Schedule consumes a returned response, including its job ID.
        if (job && !job->ticket.empty()) {
            char *error = nullptr;
            auto *reply = rocksdb_compactionservice_scheduleresponse_create(job->ticket.c_str(), success, &error);
            if (error) rocksdb_free(error);
            if (reply) {
                // A mismatched ID would leave Wait unable to find its pending task.
                size_t n = 0;
                const char *id = rocksdb_compactionservice_scheduleresponse_get_scheduled_job_id(reply, &n);
                if (rocksdb_compactionservice_scheduleresponse_getstatus(reply) == success &&
                    n == job->ticket.size() && id && !std::memcmp(id, job->ticket.data(), n))
                    return reply;
                rocksdb_compactionservice_scheduleresponse_t_destroy(reply);
            }
            q.remove(job->ticket);
            ++q.dropped;
        }
    } catch (...) {
        if (job && !job->ticket.empty()) q.remove(job->ticket);
        ++q.dropped;
    }
    try {
        char *error = nullptr;
        auto *reply = rocksdb_compactionservice_scheduleresponse_create_with_status(local, &error);
        if (error) rocksdb_free(error);
        return reply;
    } catch (...) {
        return nullptr;
    }
}

static int wait_job(void *state, const char *ticket, char **out, size_t *size) noexcept {
    *out = nullptr;
    *size = 0;
    try {
        std::string result;
        int status = inbox(state).wait(ticket, result);
        if (status != success) return status;
        // The pinned 11.1.1 callback frees this exact buffer with UCRT free().
        char *copy = static_cast<char *>(std::malloc(result.size()));
        if (!copy) return failure;
        std::memcpy(copy, result.data(), result.size());
        *out = copy;
        *size = result.size();
        return success;
    } catch (...) {
        return failure;
    }
}

static void cancel_jobs(void *state) { inbox(state).cancel(false); }
static void installed(void *state, const char *, int status) { inbox(state).installation(status); }
#else
class Adapter final : public CompactionService {
    Queue queue;
public:
    explicit Adapter(Queue q) : queue(std::move(q)) {}
    const char *Name() const override { return "xlang.CompactionService"; }

    CompactionServiceScheduleResponse Schedule(const CompactionServiceJobInfo &info,
                                               const std::string &input) override {
        Task job;
        try {
            job = queue->schedule(input.data(), input.size(), [&info](Job &j) {
                j.db = info.db_name;
                j.identity = info.db_id;
                j.session = info.db_session_id;
                j.id = info.job_id;
                j.priority = static_cast<int>(info.priority);
                j.reason = static_cast<int>(info.compaction_reason);
                j.full = info.is_full_compaction;
                j.manual = info.is_manual_compaction;
                j.bottom = info.bottommost_level;
            });
            if (job && !job->ticket.empty())
                return CompactionServiceScheduleResponse(job->ticket, CompactionServiceJobStatus::kSuccess);
        } catch (...) {
            if (job && !job->ticket.empty()) queue->remove(job->ticket);
            ++queue->dropped;
        }
        return CompactionServiceScheduleResponse(CompactionServiceJobStatus::kUseLocal);
    }

    CompactionServiceJobStatus Wait(const std::string &ticket, std::string *result) override {
        std::string ignored;
        return static_cast<CompactionServiceJobStatus>(queue->wait(ticket, result ? *result : ignored));
    }
    void CancelAwaitingJobs() override { queue->cancel(false); }
    void OnInstallation(const std::string &, CompactionServiceJobStatus status) override {
        queue->installation(static_cast<int>(status));
    }
};
#endif

static bool same_directory(const std::string &source, const char *destination) {
    // Custom environments need not correspond to real host paths.
    std::error_code ec;
    if (source == destination) return true;
#ifdef _WIN32
    auto utf8 = [](std::string_view text) {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    };
    return std::filesystem::equivalent(utf8(source), utf8(destination), ec);
#else
    return std::filesystem::equivalent(source, destination, ec);
#endif
}

// These names are persisted in the manifest. Changing the ordering requires
// a new name, including when only the timestamp order changes.
static const char *length_name(void *) { return "xlang.LengthFirst.v1"; }
static const char *versioned_length_name(void *) { return "xlang.LengthFirst.u64ts.v1"; }
static void no_state(void *) {}

static int length_first(void *, const char *a, size_t an, const char *b, size_t bn) {
    if (an != bn) return an < bn ? -1 : 1;
    return an ? std::memcmp(a, b, an) : 0;
}

constexpr size_t timestamp_bytes = 8;

// CompareTimestamp wants ascending numerical order. A full key puts the
// newest version first, so only that caller exchanges the operands.
static int timestamp_order(void *, const char *a, size_t an, const char *b, size_t bn) {
    if (an != bn) return an < bn ? -1 : 1;
    while (an) {
        --an;
        int delta = static_cast<unsigned char>(a[an]) - static_cast<unsigned char>(b[an]);
        if (delta) return delta;
    }
    return 0;
}

static int versioned_length_first(void *, const char *a, size_t an, const char *b, size_t bn) {
    if (an < timestamp_bytes || bn < timestamp_bytes) return length_first(nullptr, a, an, b, bn);
    an -= timestamp_bytes;
    bn -= timestamp_bytes;
    int order = length_first(nullptr, a, an, b, bn);
    return order ? order : timestamp_order(nullptr, b + bn, timestamp_bytes, a + an, timestamp_bytes);
}

static int without_timestamp(void *, const char *a, size_t an, unsigned char a_ts,
                              const char *b, size_t bn, unsigned char b_ts) {
    if (a_ts && an >= timestamp_bytes) an -= timestamp_bytes;
    if (b_ts && bn >= timestamp_bytes) bn -= timestamp_bytes;
    return length_first(nullptr, a, an, b, bn);
}

// The C SDK borrows these pointers, including in Options copies and worker
// overrides. Keep one immutable instance per ordering until bridge unload.
static rocksdb_comparator_t *length_comparator(bool versioned) {
    using Owner = std::unique_ptr<rocksdb_comparator_t, decltype(&rocksdb_comparator_destroy)>;
    if (versioned) {
        static Owner cmp(rocksdb_comparator_with_ts_create(
            nullptr, no_state, versioned_length_first, timestamp_order, without_timestamp,
            versioned_length_name, timestamp_bytes), rocksdb_comparator_destroy);
        return cmp.get();
    }
    static Owner cmp(rocksdb_comparator_create(nullptr, no_state, length_first, length_name),
                     rocksdb_comparator_destroy);
    return cmp.get();
}

// Keep the table factory and provider objects from the matched database.
// On 9.11 the equivalent of create_from_options is only available in C++.
struct Worker {
#ifdef _WIN32
    using Config = rocksdb_compaction_service_options_override_t;
    std::unique_ptr<Config, decltype(&rocksdb_compaction_service_options_override_destroy)> config;
    Worker()
        : config(rocksdb_compaction_service_options_override_create(),
                 rocksdb_compaction_service_options_override_destroy) {
        if (!config) throw std::bad_alloc();
        // The empty override has no table factory. OpenAndCompact needs one
        // to build its output, even for a database using default block tables.
        auto drop = rocksdb_block_based_options_destroy;
        std::unique_ptr<rocksdb_block_based_table_options_t, decltype(drop)> table(
            rocksdb_block_based_options_create(), drop);
        if (!table) throw std::bad_alloc();
        rocksdb_compaction_service_options_override_set_block_based_table_factory(config.get(), table.get());
    }
    explicit Worker(rocksdb_options_t *options)
        : config(rocksdb_compaction_service_options_override_create_from_options(options),
                 rocksdb_compaction_service_options_override_destroy) {
        if (!config) throw std::bad_alloc();
    }
#else
    CompactionServiceOptionsOverride config;
    Worker() {
        config.table_factory.reset(ROCKSDB_NAMESPACE::NewBlockBasedTableFactory());
        if (!config.table_factory) throw std::bad_alloc();
    }
    explicit Worker(rocksdb_options_t *options) {
        const auto &src = options->rep;
        config.env = src.env;
        config.file_checksum_gen_factory = src.file_checksum_gen_factory;
        config.comparator = src.comparator;
        config.merge_operator = src.merge_operator;
        config.compaction_filter = src.compaction_filter;
        config.compaction_filter_factory = src.compaction_filter_factory;
        config.prefix_extractor = src.prefix_extractor;
        config.table_factory = src.table_factory;
        config.sst_partitioner_factory = src.sst_partitioner_factory;
        config.listeners = src.listeners;
        config.statistics = src.statistics;
        config.table_properties_collector_factories = src.table_properties_collector_factories;
    }
#endif
    std::string result, error;

    void run(const std::string &db, const char *directory, const std::string &input,
             Job *job = nullptr, bool resume = false) {
#ifdef _WIN32
        auto drop = rocksdb_open_and_compact_options_destroy;
        std::unique_ptr<rocksdb_open_and_compact_options_t, decltype(drop)> settings(nullptr, drop);
        if (job) {
            settings.reset(rocksdb_open_and_compact_options_create());
            if (!settings) throw std::bad_alloc();
            rocksdb_open_and_compact_options_set_canceled(settings.get(), job->canceled);
            rocksdb_open_and_compact_options_set_allow_resumption(settings.get(), resume);
        }
        size_t size = 0;
        char *err = nullptr;
        auto release = rocksdb_free;
        std::unique_ptr<char, decltype(release)> output(job
            ? rocksdb_open_and_compact_with_options(settings.get(), db.c_str(), directory,
                  input.data(), input.size(), &size, config.get(), &err)
            : rocksdb_open_and_compact(db.c_str(), directory, input.data(), input.size(),
                  &size, config.get(), &err), release);
        std::unique_ptr<char, decltype(release)> message(err, release);
        if (message) error = message.get();
        else if (output) result.assign(output.get(), size);
#else
        (void)resume;
        OpenAndCompactOptions settings;
        if (job) settings.canceled = &job->canceled;
        auto status = job ? DB::OpenAndCompact(settings, db, directory, input, &result, config)
                          : DB::OpenAndCompact(db, directory, input, &result, config);
        if (!status.ok()) error = status.ToString();
#endif
    }
};

static xbytesview view(const std::string &s) {
    return {reinterpret_cast<const unsigned char *>(s.c_str()), s.size()};
}
}  // namespace

void *xl_rocksdb_worker_default(void) {
    try { return new Worker(); } catch (...) { return nullptr; }
}

// Borrowed only for the duration of a synchronous attachment.
void *xl_rocksdb_worker_config(void *opaque) {
    if (!opaque) return nullptr;
    auto &config = static_cast<Worker *>(opaque)->config;
#ifdef _WIN32
    return config.get();
#else
    return &config;
#endif
}

size_t xl_rocksdb_collector_count(rocksdb_options_t *options) {
    return options ? options->rep.table_properties_collector_factories.size() : 0;
}

void *xl_rocksdb_collector_at(rocksdb_options_t *options, size_t index) {
    if (!options) return nullptr;
    const auto &list = options->rep.table_properties_collector_factories;
    if (index >= list.size() || !list[index]) return nullptr;
    return new(std::nothrow) Collector{list[index]};
}

void xl_rocksdb_collector_destroy(void *collector) {
    if (!collector) return;
#ifdef _WIN32
    rocksdb_table_properties_collector_factory_destroy(static_cast<Collector *>(collector));
#else
    delete static_cast<Collector *>(collector);
#endif
}

const char *xl_rocksdb_collector_name(void *collector) {
    if (!collector) return "";
    try {
        const char *name = static_cast<Collector *>(collector)->rep->Name();
        return name ? name : "";
    } catch (...) { return ""; }
}

int xl_rocksdb_options_add_collector(rocksdb_options_t *options, void *collector) {
    if (!options || !collector) return 0;
    auto *factory = static_cast<Collector *>(collector);
    try {
#ifdef _WIN32
        rocksdb_options_add_table_properties_collector_factory(options, factory);
#else
        options->rep.table_properties_collector_factories.push_back(factory->rep);
#endif
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_worker_add_collector(void *opaque, void *collector) {
    if (!opaque || !collector) return 0;
    auto &config = static_cast<Worker *>(opaque)->config;
    auto *factory = static_cast<Collector *>(collector);
    try {
#ifdef _WIN32
        rocksdb_compaction_service_options_override_add_table_properties_collector_factory(config.get(), factory);
#else
        config.table_properties_collector_factories.push_back(factory->rep);
#endif
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_worker_crc(void *opaque) {
    if (!opaque) return 0;
    auto &config = static_cast<Worker *>(opaque)->config;
    try {
#ifdef _WIN32
        auto drop = rocksdb_file_checksum_gen_factory_destroy;
        std::unique_ptr<rocksdb_file_checksum_gen_factory_t, decltype(drop)> factory(
            rocksdb_file_checksum_gen_crc32c_factory_create(), drop);
        if (!factory) return 0;
        rocksdb_compaction_service_options_override_set_file_checksum_gen_factory(config.get(), factory.get());
#else
        auto factory = ROCKSDB_NAMESPACE::GetFileChecksumGenCrc32cFactory();
        if (!factory) return 0;
        config.file_checksum_gen_factory = std::move(factory);
#endif
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_worker_partition(void *opaque, size_t size) {
    if (!opaque || !size) return 0;
    auto &config = static_cast<Worker *>(opaque)->config;
    try {
#ifdef _WIN32
        auto drop = rocksdb_sst_partitioner_factory_destroy;
        std::unique_ptr<rocksdb_sst_partitioner_factory_t, decltype(drop)> factory(
            rocksdb_sst_partitioner_fixed_prefix_factory_create(size), drop);
        if (!factory) return 0;
        rocksdb_compaction_service_options_override_set_sst_partitioner_factory(config.get(), factory.get());
#else
        auto factory = ROCKSDB_NAMESPACE::NewSstPartitionerFixedPrefixFactory(size);
        if (!factory) return 0;
        config.sst_partitioner_factory = std::move(factory);
#endif
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_length_first(rocksdb_options_t *options, int timestamps) {
    if (!options) return 0;
    try {
        auto *cmp = length_comparator(timestamps != 0);
        if (!cmp) return 0;
        rocksdb_options_set_comparator(options, cmp);
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_worker_length_first(void *opaque, int timestamps) {
    if (!opaque) return 0;
    auto &config = static_cast<Worker *>(opaque)->config;
    try {
#ifdef _WIN32
        auto *cmp = length_comparator(timestamps != 0);
        if (!cmp) return 0;
        rocksdb_compaction_service_options_override_set_comparator(config.get(), cmp);
#else
        // Use the pinned C wrapper to obtain the C++ Comparator base pointer.
        std::unique_ptr<rocksdb_options_t, decltype(&rocksdb_options_destroy)> options(
            rocksdb_options_create(), rocksdb_options_destroy);
        if (!xl_rocksdb_length_first(options.get(), timestamps)) return 0;
        config.comparator = options->rep.comparator;
#endif
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_worker_prefix(void *opaque, size_t size) {
    if (!opaque) return 0;
    auto &config = static_cast<Worker *>(opaque)->config;
    try {
#ifdef _WIN32
        auto *prefix = size ? rocksdb_slicetransform_create_fixed_prefix(size)
                            : rocksdb_slicetransform_create_noop();
        if (!prefix) return 0;
        // The upstream override adopts the transform into a shared_ptr.
        rocksdb_compaction_service_options_override_set_prefix_extractor(config.get(), prefix);
#else
        auto *prefix = size ? ROCKSDB_NAMESPACE::NewFixedPrefixTransform(size)
                            : ROCKSDB_NAMESPACE::NewNoopTransform();
        if (!prefix) return 0;
        config.prefix_extractor.reset(prefix);
#endif
        return 1;
    } catch (...) { return 0; }
}

void *xl_rocksdb_worker_new(rocksdb_options_t *options) {
    if (!options) return nullptr;
    try { return new Worker(options); } catch (...) { return nullptr; }
}

void xl_rocksdb_worker_close(void *opaque) {
    delete static_cast<Worker *>(opaque);
}

// Env is borrowed. CompactionWorker retains the environment owner until
// the override has been replaced or destroyed.
int xl_rocksdb_worker_environment(void *opaque, rocksdb_env_t *env) {
    if (!opaque || !env) return 0;
    auto &config = static_cast<Worker *>(opaque)->config;
#ifdef _WIN32
    rocksdb_compaction_service_options_override_set_env(config.get(), env);
#else
    try {
        auto drop = rocksdb_options_destroy;
        std::unique_ptr<rocksdb_options_t, decltype(drop)> tmp(rocksdb_options_create(), drop);
        if (!tmp) return 0;
        rocksdb_options_set_env(tmp.get(), env);
        config.env = tmp->rep.env;
    } catch (...) { return 0; }
#endif
    return 1;
}

int xl_rocksdb_worker_log(void *opaque, rocksdb_options_t *options) {
    if (!opaque || !options) return 0;
#ifdef _WIN32
    try {
        auto drop = rocksdb_logger_destroy;
        std::unique_ptr<rocksdb_logger_t, decltype(drop)> logger(rocksdb_options_get_info_log(options), drop);
        if (!logger) return 0;
        // The override shares the logger, not the temporary C wrapper.
        auto &config = static_cast<Worker *>(opaque)->config;
        rocksdb_compaction_service_options_override_set_info_log(config.get(), logger.get());
        return 1;
    } catch (...) { return 0; }
#else
    // 9.11.2 has no logger slot in CompactionServiceOptionsOverride.
    return -1;
#endif
}

int xl_rocksdb_worker_statistics(void *opaque, rocksdb_options_t *options) {
    if (!opaque || !options) return 0;
    auto &config = static_cast<Worker *>(opaque)->config;
#ifdef _WIN32
    rocksdb_compaction_service_options_override_set_statistics(config.get(), options);
#else
    config.statistics = options->rep.statistics;
#endif
    return 1;
}

int xl_rocksdb_worker_option(void *opaque, const char *key, const char *value) {
    if (!opaque || !key || !*key || !value) return 0;
#ifdef _WIN32
    try {
        rocksdb_compaction_service_options_override_set_option(
            static_cast<Worker *>(opaque)->config.get(), key, value);
        return 1;
    } catch (...) { return 0; }
#else
    return -1;
#endif
}

int xl_rocksdb_worker_run(void *opaque, const char *db, const char *directory, const char *data, size_t size) {
    if (!opaque) return 0;
    auto &worker = *static_cast<Worker *>(opaque);
    worker.result.clear();
    worker.error.clear();
    if (!db || !*db || !directory || !*directory || !data || !size) return 0;
    try {
        if (same_directory(db, directory)) {
            worker.error = "Use a separate empty compaction output directory";
            return 0;
        }
#ifdef _WIN32
        std::unique_ptr<char, decltype(&std::free)> source(nullptr, std::free), dest(nullptr, std::free);
        UINT page = file_code_page();
        if (page != CP_UTF8) {
            source.reset(convert_text(db, CP_UTF8, page));
            dest.reset(convert_text(directory, CP_UTF8, page));
            if (!source || !dest) {
                worker.error = "Worker paths cannot be represented in the active Windows file code page";
                return 0;
            }
            db = source.get();
            directory = dest.get();
        }
#endif
        worker.run(db, directory, std::string(data, size));
        return worker.error.empty() && !worker.result.empty();
    } catch (...) { return 0; }
}

void xl_rocksdb_worker_result(void *opaque, int success_flag, xbytesview *value) {
    const auto &worker = *static_cast<const Worker *>(opaque);
    *value = view(success_flag ? worker.result : worker.error);
}

int xl_rocksdb_worker_block(void *opaque, rocksdb_block_based_table_options_t *table) {
    if (!opaque || !table) return 0;
    try {
        auto &config = static_cast<Worker *>(opaque)->config;
#ifdef _WIN32
        rocksdb_compaction_service_options_override_set_block_based_table_factory(config.get(), table);
#else
        rocksdb_options_t settings;
        rocksdb_options_set_block_based_table_factory(&settings, table);
        config.table_factory = std::move(settings.rep.table_factory);
#endif
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_worker_cuckoo(void *opaque, rocksdb_cuckoo_table_options_t *table) {
    if (!opaque || !table) return 0;
    try {
        auto &config = static_cast<Worker *>(opaque)->config;
#ifdef _WIN32
        rocksdb_compaction_service_options_override_set_cuckoo_table_factory(config.get(), table);
#else
        rocksdb_options_t settings;
        rocksdb_options_set_cuckoo_table_factory(&settings, table);
        config.table_factory = std::move(settings.rep.table_factory);
#endif
        return 1;
    } catch (...) { return 0; }
}

void *xl_rocksdb_service_new(size_t capacity, size_t bytes, int wait_ms) {
    if (!capacity || !bytes || wait_ms < 0) return nullptr;
    try {
        return new Queue(std::make_shared<Inbox>(capacity, bytes, wait_ms));
    } catch (...) {
        return nullptr;
    }
}

void xl_rocksdb_service_close(void *service) {
    auto *q = static_cast<Queue *>(service);
    if (!q) return;
    (*q)->cancel(true);
    delete q;
}

int xl_rocksdb_service_attach(void *service, rocksdb_options_t *options) {
    if (!service || !options) return -1;
    auto &q = *static_cast<Queue *>(service);
    if (q->attached) return 0;
    try {
#ifdef _WIN32
        auto holder = std::make_unique<Queue>(q);
        auto *adapter = rocksdb_compactionservice_create(holder.get(), release_queue, schedule,
            "xlang.CompactionService", wait_job, cancel_jobs, installed);
        if (!adapter) return -1;
        holder.release();
        // The setter takes ownership. Options copies share this single service.
        rocksdb_options_set_compaction_service(options, adapter);
#else
        options->rep.compaction_service = std::make_shared<Adapter>(q);
#endif
        q->attached = true;
        return 1;
    } catch (...) {
        return -1;
    }
}

void xl_rocksdb_service_stats(void *service, size_t *queued, uint64_t *dropped,
                              uint64_t *timeouts, uint64_t *installed_count, uint64_t *failed) {
    auto &q = **static_cast<Queue *>(service);
    std::lock_guard<std::mutex> guard(q.mutex);
    *queued = q.ready.size();
    *dropped = q.dropped.load();
    *timeouts = q.timeouts.load();
    *installed_count = q.installed.load();
    *failed = q.failed.load();
}

void *xl_rocksdb_service_take(void *service) {
    auto &q = **static_cast<Queue *>(service);
    std::lock_guard<std::mutex> guard(q.mutex);
    if (q.ready.empty()) return nullptr;
    auto *task = new (std::nothrow) Task(q.ready.front());
    if (task) q.ready.pop_front();
    return task;
}

void xl_rocksdb_task_close(void *opaque) {
    auto *task = static_cast<Task *>(opaque);
    if (!task) return;
    (*task)->answer(local);
    delete task;
}

void xl_rocksdb_task_strings(void *opaque, xbytesview *db, xbytesview *identity,
                             xbytesview *session, xbytesview *family, xbytesview *input) {
    const auto &job = **static_cast<Task *>(opaque);
    *db = view(job.path());
    *identity = view(job.identity);
    *session = view(job.session);
    *family = view(job.family);
    *input = view(job.input);
}

void xl_rocksdb_task_info(void *opaque, uint64_t *id, unsigned *cf, int *priority,
                          int *reason, int *base, int *output, int *flags) {
    const auto &j = **static_cast<Task *>(opaque);
    *id = j.id;
    *cf = j.cf;
    *priority = j.priority;
    *reason = j.reason;
    *base = j.base;
    *output = j.output;
    *flags = j.full | (j.manual << 1) | (j.bottom << 2) | (j.has_columns << 3);
}

int xl_rocksdb_task_reply(void *opaque, int decision, const char *data, size_t size) {
    if (!opaque || decision < 0 || decision > 2 || (decision == 2 && (!size || !data))) return -1;
    try {
        auto &job = **static_cast<Task *>(opaque);
        return job.answer(decision == 0 ? local : decision == 1 ? failure : success, data, size) ? 1 : 0;
    } catch (...) {
        return -1;
    }
}

void xl_rocksdb_task_error(void *opaque, xbytesview *message) {
    *message = view((**static_cast<Task *>(opaque)).error);
}

// Use the matched primary options. In particular a newly constructed empty
// override need not have a table factory. Never use it for real work.
int xl_rocksdb_task_compact(void *opaque, rocksdb_options_t *options, const char *directory,
                           int resume) {
    if (!opaque || !options || !directory || !*directory) return -1;
    Task job = *static_cast<Task *>(opaque);
    try {
#ifdef _WIN32
        std::unique_ptr<char, decltype(&std::free)> native(nullptr, std::free);
#endif
        {
            std::lock_guard<std::mutex> guard(job->mutex);
            if (!job->waiting || Clock::now() >= job->deadline) return 0;
            if (job->running) return -1;
            job->error.clear();
            if (same_directory(job->path(), directory)) {
                job->error = "Use a separate empty compaction output directory";
                return -1;
            }
#ifdef _WIN32
            UINT page = file_code_page();
            if (page != CP_UTF8) {
                native.reset(convert_text(directory, CP_UTF8, page));
                if (!native) {
                    job->error = "Worker path cannot be represented in the active Windows file code page";
                    return -1;
                }
                directory = native.get();
            }
#endif
            if (job->db == directory) return -1;
#ifdef _WIN32
            job->canceled = rocksdb_open_and_compact_canceled_create();
            if (!job->canceled) return -1;
#else
            if (resume) return -1;
#endif
            job->running = true;
        }
        Worker worker(options);
        worker.run(job->db, directory, job->input, job.get(), resume != 0);
        job->error = std::move(worker.error);
        const auto &result = worker.result;
        if (!job->error.empty() || result.empty()) {
            job->answer(local);
            return -1;
        }
        return job->answer(success, result.data(), result.size()) ? 1 : 0;
    } catch (...) {
        job->answer(local);
        return -1;
    }
}
