#include "../include/leveldb_sst_abi.h"
#include "../include/leveldb_admin_abi.h"
#include "kv_windows_text.h"
#include "leveldb_dependencies.h"
#include <leveldb/db.h>

#include <leveldb/cache.h>
#include <leveldb/c.h>
#include <leveldb/comparator.h>
#include <leveldb/dumpfile.h>
#include <leveldb/env.h>
#include <leveldb/filter_policy.h>
#if __has_include(<leveldb/helpers/memenv.h>)
#include <leveldb/helpers/memenv.h>
#else
// The pinned Windows DLL exports this helper but its package omits
// helpers/memenv/memenv.h. Declaration from the 1.23 source archive.
namespace leveldb { LEVELDB_EXPORT Env *NewMemEnv(Env *base_env); }
#endif
#include <leveldb/table.h>
#include <leveldb/table_builder.h>
#include <leveldb/write_batch.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <chrono>
#include <condition_variable>
#include <dlfcn.h>
#endif

// The public C API drops WriteBatch::Iterate's Status and flattens an
// iterator's Status to a C string. These C handles match db/c.cc in
// LevelDB 1.23. The staging tool verifies both library builds before use.
using leveldb::DB;
using leveldb::ReadOptions;
using leveldb::WriteOptions;
using leveldb::Iterator;
using leveldb::WriteBatch;
extern "C" {
struct leveldb_t {
    DB *rep;
};
struct leveldb_readoptions_t {
    ReadOptions rep;
};
struct leveldb_writeoptions_t {
    WriteOptions rep;
};
struct leveldb_options_t {
    leveldb::Options rep;
};
struct leveldb_cache_t {
    leveldb::Cache *rep;
};
struct leveldb_env_t {
    leveldb::Env *rep;
    bool is_default;
};
struct leveldb_logger_t {
    leveldb::Logger *rep;
};
struct leveldb_iterator_t {
    Iterator *rep;
};
struct leveldb_writebatch_t {
    WriteBatch rep;
};
}
static_assert(sizeof(leveldb_logger_t) == sizeof(void *), "Unexpected LevelDB logger ABI");
static_assert(sizeof(leveldb_t) == sizeof(void *), "Unexpected LevelDB database ABI");
static_assert(sizeof(leveldb_readoptions_t) == sizeof(ReadOptions), "Unexpected LevelDB read options ABI");
static_assert(sizeof(leveldb_writeoptions_t) == sizeof(WriteOptions), "Unexpected LevelDB write options ABI");
static_assert(offsetof(leveldb_env_t, is_default) == sizeof(void *), "Unexpected LevelDB environment ABI");
static_assert(sizeof(leveldb_iterator_t) == sizeof(void *), "Unexpected LevelDB iterator ABI");
static_assert(sizeof(WriteBatch) == sizeof(std::string), "Unexpected LevelDB batch ABI");

namespace {
using leveldb::Slice;
using leveldb::Status;

enum { ok = 0, not_found, corruption, not_supported, invalid_argument, io_error, no_memory, native_failure };

struct Failure {
    int code;
    std::string message;
};

Failure out_of_memory{no_memory, {}};
Failure unexpected{native_failure, {}};

int classify(const Status& status)
{
    if (status.IsNotFound()) return not_found;
    if (status.IsCorruption()) return corruption;
    if (status.IsNotSupportedError()) return not_supported;
    if (status.IsInvalidArgument()) return invalid_argument;
    if (status.IsIOError()) return io_error;
    return native_failure;
}

template <typename Operation>
void *capture(Operation operation) noexcept
{
    try {
        const Status status = operation();
        if (status.ok()) return nullptr;
        return new Failure{classify(status), status.ToString()};
    } catch (const std::bad_alloc&) {
        return &out_of_memory;
    } catch (...) {
        return &unexpected;
    }
}

template <typename Operation>
void *capture_action(Operation operation) noexcept
{
    return capture([&] {
        operation();
        return Status::OK();
    });
}

Status make_status(int code, Slice first, Slice second)
{
    switch (code) {
        case ok: return Status::OK();
        case not_found: return Status::NotFound(first, second);
        case corruption: return Status::Corruption(first, second);
        case not_supported: return Status::NotSupported(first, second);
        case invalid_argument: return Status::InvalidArgument(first, second);
        case io_error: return Status::IOError(first, second);
    }
    return Status::InvalidArgument("Unknown LevelDB status category");
}

Slice status_text(const Failure *status)
{
    if (!status) return Slice("OK");
    if (status == &out_of_memory) return Slice("Unable to allocate a LevelDB resource");
    if (status == &unexpected) return Slice("Unexpected LevelDB native failure");
    return Slice(status->message);
}

Slice counted(const char *data, size_t size)
{
    return Slice(data ? data : "", size);
}

void *copy_bytes(Slice value)
{
    void *result = std::malloc(value.empty() ? 1 : value.size());
    if (result && !value.empty()) std::memcpy(result, value.data(), value.size());
    return result;
}

template <typename Use>
Status with_path(const char *path, Use use)
{
#ifdef _WIN32
    const UINT encoding = file_code_page();
    if (encoding != CP_UTF8) {
        std::unique_ptr<char, decltype(&std::free)> local(convert_text(path, CP_UTF8, encoding), std::free);
        if (!local) return Status::InvalidArgument("Path cannot be represented in the Windows file code page");
        return use(local.get());
    }
#endif
    return use(path);
}

leveldb::Env *selected_env(void *environment)
{
    return environment ? static_cast<leveldb_env_t *>(environment)->rep : leveldb::Env::Default();
}

template <typename Use>
void *env_path(void *environment, const char *path, Use use) noexcept
{
    return capture([&] {
        return with_path(path, [&](const char *local) {
            return use(selected_env(environment), local);
        });
    });
}

using PathOperation = Status (leveldb::Env::*)(const std::string&);

void *env_operation(void *environment, const char *path, PathOperation operation) noexcept
{
    return env_path(environment, path, [&](leveldb::Env *env, const char *local) {
        return (env->*operation)(local);
    });
}

using Children = std::vector<std::string>;

#ifdef _WIN32
Status filename_to_utf8(std::string& name, UINT encoding)
{
    if (encoding != CP_UTF8) {
        std::unique_ptr<char, decltype(&std::free)> text(convert_text(name.c_str(), encoding, CP_UTF8),
                                                        std::free);
        if (!text) return Status::IOError("Cannot decode a name from the Windows file code page");
        name.assign(text.get());
    }
    return Status::OK();
}
#endif

Status names_to_utf8(Children& names)
{
#ifdef _WIN32
    const UINT encoding = file_code_page();
    if (encoding == CP_UTF8) return Status::OK();
    for (std::string& name : names) {
        Status status = filename_to_utf8(name, encoding);
        if (!status.ok()) return status;
    }
#else
    (void)names;
#endif
    return Status::OK();
}

// A foreign Env may return an error or throw after filling its output.
// Keep the returned file guarded until the success status has been checked.
template <typename File>
struct PendingFile {
    File *value = nullptr;

    PendingFile() = default;
    PendingFile(const PendingFile &) = delete;
    PendingFile &operator=(const PendingFile &) = delete;
    ~PendingFile() { delete value; }

    File *release()
    {
        auto *result = value;
        value = nullptr;
        return result;
    }
};

struct Lock {
    leveldb::Env *environment = nullptr;
    leveldb::FileLock *native = nullptr;

    Status unlock()
    {
        if (!native) return Status::OK();
        Status status = environment->UnlockFile(native);
        // The pinned Windows and POSIX implementations delete the lock on success.
        if (status.ok()) native = nullptr;
        return status;
    }

    ~Lock()
    {
        try {
            unlock();
        } catch (...) {
            // Destruction cannot report an unlock error.
        }
    }
};

void log_line(leveldb::Logger *logger, const char *format, ...)
{
    std::va_list args;
    va_start(args, format);
    try {
        logger->Logv(format, args);
    } catch (...) {
        va_end(args);
        throw;
    }
    va_end(args);
}

#ifdef _WIN32
class DumpPath final : public leveldb::EnvWrapper {
public:
    DumpPath(leveldb::Env *env, const char *path) : EnvWrapper(env), path_(path) {}

    Status NewSequentialFile(const std::string&, leveldb::SequentialFile **file) override
    {
        return target()->NewSequentialFile(path_, file);
    }

    Status NewRandomAccessFile(const std::string&, leveldb::RandomAccessFile **file) override
    {
        return target()->NewRandomAccessFile(path_, file);
    }

    Status GetFileSize(const std::string&, uint64_t *size) override
    {
        return target()->GetFileSize(path_, size);
    }

private:
    std::string path_;
};
#endif

template <typename T>
void retain(T *object)
{
    object->references.fetch_add(1, std::memory_order_relaxed);
}

template <typename T>
void release(T *object)
{
    if (object && object->references.fetch_sub(1, std::memory_order_acq_rel) == 1)
        delete object;
}

// These objects may outlive their language handles. Keep the factory and
// delegate alive until after the native file or queued callback is destroyed.
class EnvironmentLease {
    XlLevelEnvWrapper *owner = nullptr;

public:
    EnvironmentLease() = default;
    EnvironmentLease(const EnvironmentLease&) = delete;
    EnvironmentLease& operator=(const EnvironmentLease&) = delete;
    void hold(XlLevelEnvWrapper *view) {
        if (view) view->retain(view->owner);
        release();
        owner = view;
    }
    void release() {
        auto *old = owner;
        owner = nullptr;
        if (old) old->release(old->owner);
    }
    ~EnvironmentLease() { release(); }
};

// The C adapter shares the provider between the public handle, options
// and open databases. Destroy the Logger before releasing its environment.
struct LogProviderOwner {
    EnvironmentLease lease;
    leveldb_logger_t handle{};
    XlLevelLoggerProvider provider{};

    ~LogProviderOwner() { delete handle.rep; }

    XlLevelLoggerProvider *publish() noexcept
    {
        provider = {&handle, this, [](void *state) { delete static_cast<LogProviderOwner *>(state); }};
        return &provider;
    }
};

struct RandomFile {
    std::atomic<size_t> references{1};
    EnvironmentLease lease;
    std::unique_ptr<leveldb::RandomAccessFile> file;
};

struct WritableFile {
    std::atomic<size_t> references{1};
    EnvironmentLease lease;
    std::unique_ptr<leveldb::WritableFile> file;
    bool building = false;
};

// A provider may return a borrowed view, including a subview of scratch.
template <typename Operation>
Status copy_read(char *target, size_t wanted, size_t *length, Operation read, bool keep_partial)
{
    Slice result;
    Status status = read(&result, target, wanted);
    // File::Read can return both an error and a usable prefix. Some
    // providers return a borrowed slice or a subview of the scratch region.
    if (!status.ok() && !keep_partial) return status;
    if (result.size() > wanted || (result.size() && (!result.data() || !target)))
        return Status::Corruption("Invalid file read result");
    const uintptr_t delta = reinterpret_cast<uintptr_t>(result.data()) - reinterpret_cast<uintptr_t>(target);
    if (delta < wanted && result.size() > wanted - delta)
        return Status::Corruption("Invalid scratch subview");
    if (!result.empty() && result.data() != target)
        std::memmove(target, result.data(), result.size());
    *length = result.size();
    return status;
}

template <typename Operation>
void read_into(char *buffer, size_t size, int64_t start, int64_t count,
               size_t *length, void **error, Operation read, bool keep_partial = false)
{
    *length = 0;
    *error = capture([&] {
        if (start < 0 || static_cast<uint64_t>(start) > size || count < -1 || (size && !buffer))
            return Status::InvalidArgument("Invalid file read buffer");
        size_t available = size - static_cast<size_t>(start);
        if (count >= 0 && static_cast<uint64_t>(count) > available)
            return Status::InvalidArgument("File read exceeds destination");
        size_t wanted = count < 0 ? available : static_cast<size_t>(count);
        // Forward zero-length requests too. Some providers validate the file offset.
        char empty = 0;
        return copy_read(wanted ? buffer + start : &empty, wanted, length, read, keep_partial);
    });
}

template <typename Operation>
void read_file(size_t wanted, void **data, size_t *length, void **error,
               Operation read, bool keep_partial = false)
{
    *data = nullptr;
    *length = 0;
    *error = capture([&] {
        std::unique_ptr<char, decltype(&std::free)> scratch(
            static_cast<char *>(std::malloc(wanted ? wanted : 1)), std::free);
        if (!scratch) throw std::bad_alloc();
        Status status = copy_read(scratch.get(), wanted, length, read, keep_partial);
        if (status.ok() || *length) *data = scratch.release();
        return status;
    });
}

Status check_writable(const WritableFile *writer)
{
    if (writer->building) return Status::InvalidArgument("File is in use by a table builder");
    if (!writer->file) return Status::InvalidArgument("File is closed");
    return Status::OK();
}

Status check_options(const XlLevelTableOptions& options, const XlLevelOpenOptions *owner = nullptr)
{
    if (owner && options.cache_bytes && owner->native->rep.block_cache)
        return Status::InvalidArgument("Specify either a block cache or cache_bytes");
    if (owner && options.bloom_bits && owner->native->rep.filter_policy)
        return Status::InvalidArgument("Specify either a filter policy or bloom_bits");
    if (!options.block_size || options.block_size > UINT32_MAX ||
        options.restart_interval < 1 || options.bloom_bits < 0)
        return Status::InvalidArgument("Invalid table block or Bloom filter settings");
    if (options.compression != leveldb::kNoCompression && options.compression != leveldb::kSnappyCompression)
        return Status::InvalidArgument("Invalid table compression");
    return Status::OK();
}

void apply_options(leveldb::Options& destination, const XlLevelTableOptions& source)
{
    destination.block_size = source.block_size;
    destination.block_restart_interval = source.restart_interval;
    destination.compression = static_cast<leveldb::CompressionType>(source.compression);
    destination.paranoid_checks = source.paranoid_checks != 0;
}

// Destroy the table/builder before its providers. The configuration lives in
// the native owner, including when only an iterator still refers to the table.
struct TableResources {
    XlLevelDependencies dependencies{};
    void (*drop)(const XlLevelDependencies *) = nullptr;

    explicit TableResources(const XlLevelOpenOptions *owner)
    {
        if (owner) {
            dependencies = owner->dependencies;
            drop = owner->release;
            owner->retain(&dependencies);
        }
    }
    ~TableResources() { if (drop) drop(&dependencies); }
    TableResources(const TableResources&) = delete;
    TableResources& operator=(const TableResources&) = delete;
};

struct Configuration {
    TableResources resources;
    std::unique_ptr<leveldb::Cache> cache;
    std::unique_ptr<const leveldb::FilterPolicy> filter;
    leveldb::Options native;
    XlLevelTableOptions values;

    Configuration(const XlLevelTableOptions& options, const XlLevelOpenOptions *owner)
        : resources(owner), values(options)
    {
        if (options.cache_bytes) cache.reset(leveldb::NewLRUCache(options.cache_bytes));
        if (options.bloom_bits) filter.reset(leveldb::NewBloomFilterPolicy(options.bloom_bits));
        if (owner) {
            const auto& source = owner->native->rep;
            native.comparator = source.comparator;
            native.block_cache = source.block_cache;
            native.filter_policy = source.filter_policy;
            native.env = source.env;
            native.info_log = source.info_log;
        }
        if (cache) native.block_cache = cache.get();
        if (filter) native.filter_policy = filter.get();
        apply_options(native, options);
    }
};

struct Builder {
    Builder(const XlLevelTableOptions& options, const XlLevelOpenOptions *owner) : config(options, owner) {}
    Configuration config;
    std::unique_ptr<leveldb::TableBuilder> native;
    WritableFile *writer = nullptr;
    std::string last_key;
    bool seen_key = false;

    void release_writer()
    {
        writer->building = false;
        release(writer);
        writer = nullptr;
    }

    void abandon()
    {
        if (writer) {
            native->Abandon();
            release_writer();
        }
    }

    Status flush()
    {
        try {
            native->Flush();
            return native->status();
        } catch (...) {
            abandon();
            throw;
        }
    }

    ~Builder() { abandon(); }
};

struct Table {
    Table(const XlLevelTableOptions& options, const XlLevelOpenOptions *owner) : config(options, owner) {}
    std::atomic<size_t> references{1};
    Configuration config;
    std::unique_ptr<leveldb::Table> native;
    RandomFile *file = nullptr;

    ~Table()
    {
        native.reset();
        release(file);
    }
};

struct BatchHandler final : WriteBatch::Handler {
    XlLevelStatusVisitor visitor;
    void *context;
    int result = 0;

    BatchHandler(XlLevelStatusVisitor visitor, void *context) : visitor(visitor), context(context) {}

    // Handler has no stop signal. After cancellation the driver can finish
    // checking its input, but the user callback must not run again.
    void Put(const Slice& key, const Slice& value) override
    {
        if (!result) result = visitor(context, key.data(), key.size(), value.data(), value.size(), 1);
    }

    void Delete(const Slice& key) override
    {
        if (!result) result = visitor(context, key.data(), key.size(), "", 0, 0);
    }
};

struct TableIterator {
    std::unique_ptr<leveldb::Iterator> native;
    Table *table = nullptr;

    ~TableIterator()
    {
        native.reset();
        release(table);
    }
};

struct CallbackOwner {
    XlLevelCleanupOwner ref{};

    CallbackOwner() = default;
    CallbackOwner(const CallbackOwner&) = delete;
    CallbackOwner& operator=(const CallbackOwner&) = delete;

    bool hold(const XlLevelCleanupOwner& owner)
    {
        if (!owner.Hold(owner.reference.Data)) return false;
        ref = owner;
        return true;
    }

    ~CallbackOwner()
    {
        if (ref.Drop) ref.Drop(ref.reference.Data);
    }
};

bool valid_callback_owner(const XlLevelCleanupOwner *owner)
{
    return owner && owner->reference.Data && owner->Hold && owner->Drop;
}

struct IteratorCleanup {
    XlLevelIteratorCleanup function;
    void *first;
    void *second;
    void *context;
    CallbackOwner owner;

    IteratorCleanup(XlLevelIteratorCleanup function, void *first, void *second, void *context)
        : function(function), first(first), second(second), context(context) {}

    static void run(void *state, void *) noexcept
    {
        std::unique_ptr<IteratorCleanup> cleanup(static_cast<IteratorCleanup *>(state));
        cleanup->function(cleanup->first, cleanup->second, cleanup->context);
    }
};

// The callback may signal an application event well before its native
// trampoline returns. Publish completion only after releasing the closure
// and the environment lease. A detached ticket never cancels submitted work.
struct WorkSignal {
#ifdef _WIN32
    HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ~WorkSignal() { if (event) CloseHandle(event); }
    bool valid() const { return event != nullptr; }
    void finish() { SetEvent(event); }
    int wait(int ms) {
        DWORD result = WaitForSingleObject(event, static_cast<DWORD>(ms));
        return result == WAIT_OBJECT_0 ? 1 : result == WAIT_TIMEOUT ? 0 : -1;
    }
#else
    std::mutex mutex;
    std::condition_variable changed;
    bool done = false;
    bool valid() const { return true; }
    void finish() {
        std::lock_guard<std::mutex> guard(mutex);
        done = true;
        changed.notify_all();
    }
    int wait(int ms) {
        std::unique_lock<std::mutex> lock(mutex);
        return changed.wait_for(lock, std::chrono::milliseconds(ms), [this] { return done; }) ? 1 : 0;
    }
#endif
};
using WorkTicket = std::shared_ptr<WorkSignal>;

struct BackgroundWork {
    WorkTicket ticket;
    EnvironmentLease lease;
    XlLevelBackgroundWork function;
    void *argument;
    void *context;
    CallbackOwner owner;

    BackgroundWork(XlLevelBackgroundWork function, void *argument, void *context)
        : function(function), argument(argument), context(context) {}

    static void run(void *state) noexcept
    {
        std::unique_ptr<BackgroundWork> work(static_cast<BackgroundWork *>(state));
        WorkTicket ticket = std::move(work->ticket);
        work->function(work->argument, work->context);
        work.reset();
        if (ticket) ticket->finish();
    }
};

using SubmitWork = void (leveldb::Env::*)(void (*function)(void*), void *);

bool keep_background_code_loaded()
{
    // The default Env does not shut down its scheduler. The loader keeps
    // LevelDB resident with this module, which contains the worker callback.
    static const bool resident = [] {
        static int anchor;
#ifdef _WIN32
        HMODULE module;
        return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                  reinterpret_cast<LPCSTR>(&anchor), &module) != 0;
#else
        Dl_info info;
        if (!dladdr(&anchor, &info)) return false;
        void *module = dlopen(info.dli_fname, RTLD_NOW | RTLD_LOCAL | RTLD_NOLOAD | RTLD_NODELETE);
        if (!module) return false;
        dlclose(module);
        return true;
#endif
    }();
    return resident;
}

int submit_work(SubmitWork submit, void *environment, void *argument, XlLevelBackgroundWork function,
                void *context, const XlLevelCleanupOwner *owner, XlLevelEnvWrapper *view = nullptr,
                WorkTicket ticket = {})
{
    if (!function || !valid_callback_owner(owner)) return invalid_argument;
    try {
        std::unique_ptr<BackgroundWork> work(new BackgroundWork(function, argument, context));
        if (!work->owner.hold(*owner)) return native_failure;
        if (!keep_background_code_loaded()) return native_failure;
        EnvironmentLease submission;
        submission.hold(view);
        work->ticket = std::move(ticket);
        work->lease.hold(view);
        auto *env = selected_env(environment);
        // In 1.23 a submission can throw before publishing the pointer. A
        // worker may consume it immediately once published.
        BackgroundWork *pending = work.release();
        try {
            (env->*submit)(BackgroundWork::run, pending);
        } catch (...) {
            delete pending;
            throw;
        }
        return ok;
    } catch (const std::bad_alloc&) {
        return no_memory;
    } catch (...) {
        return native_failure;
    }
}
}

static bool valid_slice_range(const char *data, size_t size, size_t start, size_t count)
{
    return (!size || data) && start <= size && count <= size - start;
}

// The xlang object retains immutable bytes. Construct the two borrowed
// views only during a call, including when both refer to the same storage.
static Slice bounded_slice(const char *data, size_t size, size_t start, size_t count)
{
    if (!data || !valid_slice_range(data, size, start, count)) return Slice();
    Slice view(data, start + count);
    view.remove_prefix(start);
    return view;
}

void xl_leveldb_slice_data(const char *data, size_t size, size_t start, size_t count, xbytesview *out)
{
    const Slice value = bounded_slice(data, size, start, count);
    *out = xbytesview{reinterpret_cast<const unsigned char *>(value.data()), value.size()};
}

int xl_leveldb_slice_at(const char *data, size_t size, size_t start, size_t count, size_t index)
{
    const Slice view = bounded_slice(data, size, start, count);
    return index < view.size() ? static_cast<unsigned char>(view[index]) : -1;
}

int xl_leveldb_slice_test(const char *data, size_t size, size_t start, size_t count,
                         const char *other, size_t length, size_t offset, size_t n, int op)
{
    const Slice a = bounded_slice(data, size, start, count);
    const Slice b = bounded_slice(other, length, offset, n);
    if (op == 1) return a.starts_with(b);
    if (op == 2) return a == b;
    return a.compare(b);
}

int xl_leveldb_status_code(void *status)
{
    return status ? static_cast<Failure *>(status)->code : ok;
}

const char *xl_leveldb_status_text(void *status)
{
    return status_text(static_cast<Failure *>(status)).data();
}

void xl_leveldb_status_bytes(void *status, void **data, size_t *size)
{
    const Slice text = status_text(static_cast<Failure *>(status));
    *size = text.size();
    *data = copy_bytes(text);
}

void xl_leveldb_status_dispose(void *handle)
{
    auto *status = static_cast<Failure *>(handle);
    if (status != &out_of_memory && status != &unexpected) delete status;
}

void *xl_leveldb_status_make(int code, const char *first, size_t size1,
                             const char *second, size_t size2)
{
    return capture([&] {
        return make_status(code, counted(first, size1), counted(second, size2));
    });
}

void xl_leveldb_sst_free(void *data) { std::free(data); }

// LevelDB uses a varint32 length for each field. Check every range
// before touching the batch, including for callers outside xlang.
static bool batch_field(const char *data, size_t size, size_t start, size_t count)
{
    return valid_slice_range(data, size, start, count) &&
           count <= std::numeric_limits<uint32_t>::max();
}

static void *batch_change(leveldb_writebatch_t *batch, const char *key, size_t size,
                          size_t start, size_t count, const char *value, size_t length,
                          size_t offset, size_t n, bool put)
{
    return capture([&] {
        if (!batch || !batch_field(key, size, start, count) || !batch_field(value, length, offset, n))
            return Status::InvalidArgument("Invalid LevelDB write batch field");
        const Slice k = bounded_slice(key, size, start, count);
        try {
            if (put) batch->rep.Put(k, bounded_slice(value, length, offset, n));
            else batch->rep.Delete(k);
        } catch (...) {
            // 1.23 increments the record count before growing the string.
            // Discard an incomplete batch so it cannot be submitted later.
            batch->rep.Clear();
            throw;
        }
        return Status::OK();
    });
}

void *xl_leveldb_batch_put_views(leveldb_writebatch_t *batch,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n)
{
    return batch_change(batch, key, size, start, count, value, length, offset, n, true);
}

void *xl_leveldb_batch_delete_view(leveldb_writebatch_t *batch,
    const char *key, size_t size, size_t start, size_t count)
{
    return batch_change(batch, key, size, start, count, nullptr, 0, 0, 0, false);
}

void xl_leveldb_batch_copy(const leveldb_writebatch_t *source, leveldb_writebatch_t **result, void **error)
{
    *result = nullptr;
    *error = capture_action([&] {
        std::unique_ptr<leveldb_writebatch_t, decltype(&leveldb_writebatch_destroy)>
            batch(leveldb_writebatch_create(), leveldb_writebatch_destroy);
        if (!batch) throw std::bad_alloc();
        leveldb_writebatch_append(batch.get(), source);
        *result = batch.release();
    });
}

size_t xl_leveldb_batch_size(const leveldb_writebatch_t *batch)
{
    return batch->rep.ApproximateSize();
}

void *xl_leveldb_batch_assign(leveldb_writebatch_t *destination, const leveldb_writebatch_t *source)
{
    return capture_action([&] { destination->rep = source->rep; });
}

void xl_leveldb_batch_iterate(const leveldb_writebatch_t *batch, XlLevelStatusVisitor visitor,
                               void *context, void **error, int *callback_result)
{
    *callback_result = 0;
    *error = capture([&] {
        BatchHandler handler(visitor, context);
        Status status = batch->rep.Iterate(&handler);
        *callback_result = handler.result;
        return status;
    });
}

void *xl_leveldb_iterator_status(const leveldb_iterator_t *iterator)
{
    return capture([&] { return iterator->rep->status(); });
}

// Count attempts, including failed operations. LevelDB can dispatch to the
// environment from its own threads. No xlang code runs on those threads.
class ObservedEnv final : public leveldb::EnvWrapper {
public:
    explicit ObservedEnv(leveldb::Env *delegate) : EnvWrapper(delegate) {}

    Status NewSequentialFile(const std::string& path, leveldb::SequentialFile** out) override {
        sequentialFiles.fetch_add(1, std::memory_order_relaxed);
        return target()->NewSequentialFile(path, out);
    }
    Status NewRandomAccessFile(const std::string& path, leveldb::RandomAccessFile** out) override {
        randomAccessFiles.fetch_add(1, std::memory_order_relaxed);
        return target()->NewRandomAccessFile(path, out);
    }
    Status NewWritableFile(const std::string& path, leveldb::WritableFile** out) override {
        writableFiles.fetch_add(1, std::memory_order_relaxed);
        return target()->NewWritableFile(path, out);
    }
    Status NewAppendableFile(const std::string& path, leveldb::WritableFile** out) override {
        appendableFiles.fetch_add(1, std::memory_order_relaxed);
        return target()->NewAppendableFile(path, out);
    }
    bool FileExists(const std::string& path) override {
        existenceChecks.fetch_add(1, std::memory_order_relaxed);
        return target()->FileExists(path);
    }
    Status GetChildren(const std::string& path, std::vector<std::string>* out) override {
        listings.fetch_add(1, std::memory_order_relaxed);
        return target()->GetChildren(path, out);
    }
    Status RemoveFile(const std::string& path) override {
        removedFiles.fetch_add(1, std::memory_order_relaxed);
        return target()->RemoveFile(path);
    }
    Status CreateDir(const std::string& path) override {
        createdDirectories.fetch_add(1, std::memory_order_relaxed);
        return target()->CreateDir(path);
    }
    Status RemoveDir(const std::string& path) override {
        removedDirectories.fetch_add(1, std::memory_order_relaxed);
        return target()->RemoveDir(path);
    }
    Status GetFileSize(const std::string& path, uint64_t* size) override {
        sizeQueries.fetch_add(1, std::memory_order_relaxed);
        return target()->GetFileSize(path, size);
    }
    Status RenameFile(const std::string& from, const std::string& to) override {
        renames.fetch_add(1, std::memory_order_relaxed);
        return target()->RenameFile(from, to);
    }
    Status LockFile(const std::string& path, leveldb::FileLock** out) override {
        locks.fetch_add(1, std::memory_order_relaxed);
        return target()->LockFile(path, out);
    }
    Status UnlockFile(leveldb::FileLock* lock) override {
        unlocks.fetch_add(1, std::memory_order_relaxed);
        return target()->UnlockFile(lock);
    }
    void Schedule(void (*work)(void*), void* argument) override {
        scheduled.fetch_add(1, std::memory_order_relaxed);
        return target()->Schedule(work, argument);
    }
    void StartThread(void (*work)(void*), void* argument) override {
        threads.fetch_add(1, std::memory_order_relaxed);
        return target()->StartThread(work, argument);
    }
    Status GetTestDirectory(std::string* path) override {
        testDirectories.fetch_add(1, std::memory_order_relaxed);
        return target()->GetTestDirectory(path);
    }
    Status NewLogger(const std::string& path, leveldb::Logger** result) override {
        loggers.fetch_add(1, std::memory_order_relaxed);
        return target()->NewLogger(path, result);
    }
    uint64_t NowMicros() override {
        clockReads.fetch_add(1, std::memory_order_relaxed);
        return target()->NowMicros();
    }
    void SleepForMicroseconds(int micros) override {
        sleeps.fetch_add(1, std::memory_order_relaxed);
        return target()->SleepForMicroseconds(micros);
    }

    void snapshot(XlLevelEnvActivity *out) const {
        out->sequentialFiles = sequentialFiles.load(std::memory_order_relaxed);
        out->randomAccessFiles = randomAccessFiles.load(std::memory_order_relaxed);
        out->writableFiles = writableFiles.load(std::memory_order_relaxed);
        out->appendableFiles = appendableFiles.load(std::memory_order_relaxed);
        out->existenceChecks = existenceChecks.load(std::memory_order_relaxed);
        out->listings = listings.load(std::memory_order_relaxed);
        out->removedFiles = removedFiles.load(std::memory_order_relaxed);
        out->createdDirectories = createdDirectories.load(std::memory_order_relaxed);
        out->removedDirectories = removedDirectories.load(std::memory_order_relaxed);
        out->sizeQueries = sizeQueries.load(std::memory_order_relaxed);
        out->renames = renames.load(std::memory_order_relaxed);
        out->locks = locks.load(std::memory_order_relaxed);
        out->unlocks = unlocks.load(std::memory_order_relaxed);
        out->scheduled = scheduled.load(std::memory_order_relaxed);
        out->threads = threads.load(std::memory_order_relaxed);
        out->testDirectories = testDirectories.load(std::memory_order_relaxed);
        out->loggers = loggers.load(std::memory_order_relaxed);
        out->clockReads = clockReads.load(std::memory_order_relaxed);
        out->sleeps = sleeps.load(std::memory_order_relaxed);
    }

private:
    std::atomic<uint64_t> sequentialFiles{0};
    std::atomic<uint64_t> randomAccessFiles{0};
    std::atomic<uint64_t> writableFiles{0};
    std::atomic<uint64_t> appendableFiles{0};
    std::atomic<uint64_t> existenceChecks{0};
    std::atomic<uint64_t> listings{0};
    std::atomic<uint64_t> removedFiles{0};
    std::atomic<uint64_t> createdDirectories{0};
    std::atomic<uint64_t> removedDirectories{0};
    std::atomic<uint64_t> sizeQueries{0};
    std::atomic<uint64_t> renames{0};
    std::atomic<uint64_t> locks{0};
    std::atomic<uint64_t> unlocks{0};
    std::atomic<uint64_t> scheduled{0};
    std::atomic<uint64_t> threads{0};
    std::atomic<uint64_t> testDirectories{0};
    std::atomic<uint64_t> loggers{0};
    std::atomic<uint64_t> clockReads{0};
    std::atomic<uint64_t> sleeps{0};
};

// All mutating file operations fail before opening the target path.
// This is a file view, not a read-only database or a sandbox.
// LevelDB 1.23 MemEnv::NewAppendableFile leaves a null map entry when
// creating a missing file. Keep the existence check and creation together
// with respect to all map mutations, including those made by DB internals.
class MemoryEnvironment final : public leveldb::EnvWrapper {
    std::unique_ptr<leveldb::Env> memory;
    std::mutex mutations;

public:
    explicit MemoryEnvironment(std::unique_ptr<leveldb::Env> env)
        : EnvWrapper(env.get()), memory(std::move(env)) {}

    Status NewAppendableFile(const std::string &path, leveldb::WritableFile **out) override
    {
        std::lock_guard<std::mutex> guard(mutations);
        if (!memory->FileExists(path)) return memory->NewWritableFile(path, out);
        return memory->NewAppendableFile(path, out);
    }

    Status NewWritableFile(const std::string &path, leveldb::WritableFile **out) override
    {
        std::lock_guard<std::mutex> guard(mutations);
        return memory->NewWritableFile(path, out);
    }

    Status RemoveFile(const std::string &path) override
    {
        std::lock_guard<std::mutex> guard(mutations);
        return memory->RemoveFile(path);
    }

    Status RenameFile(const std::string &from, const std::string &to) override
    {
        std::lock_guard<std::mutex> guard(mutations);
        if (from == to)
            return memory->FileExists(from) ? Status::OK() : Status::IOError(from, "File not found");
        return memory->RenameFile(from, to);
    }
};

class ReadOnlyEnv final : public leveldb::EnvWrapper {
    static Status denied() { return Status::NotSupported("Read-only LevelDB environment"); }

public:
    explicit ReadOnlyEnv(leveldb::Env *delegate) : EnvWrapper(delegate) {}
    Status NewWritableFile(const std::string&, leveldb::WritableFile **out) override {
        *out = nullptr;
        return denied();
    }
    Status NewAppendableFile(const std::string&, leveldb::WritableFile **out) override {
        *out = nullptr;
        return denied();
    }
    Status RemoveFile(const std::string&) override { return denied(); }
    Status CreateDir(const std::string&) override { return denied(); }
    Status RemoveDir(const std::string&) override { return denied(); }
    Status RenameFile(const std::string&, const std::string&) override { return denied(); }
    Status LockFile(const std::string&, leveldb::FileLock **out) override {
        *out = nullptr;
        return denied();
    }
    Status UnlockFile(leveldb::FileLock*) override { return denied(); }
    Status NewLogger(const std::string&, leveldb::Logger **out) override {
        *out = nullptr;
        return denied();
    }
    // Some backends create a directory lazily during this query.
    Status GetTestDirectory(std::string *out) override {
        out->clear();
        return denied();
    }
};

// LevelDB 1.23 deliberately skips its block cache for uncompressed
// memory-mapped regions. An opt-in wrapper may instead return the caller's
// scratch buffer. Never expose a pointer owned by the wrapped file.
class BufferedRandomFile final : public leveldb::RandomAccessFile {
    std::unique_ptr<leveldb::RandomAccessFile> target;
public:
    explicit BufferedRandomFile(leveldb::RandomAccessFile *file) : target(file) {}

    Status Read(uint64_t offset, size_t count, Slice *out, char *scratch) const override
    {
        *out = Slice();
        size_t length = 0;
        Status status = copy_read(scratch, count, &length, [&](Slice *data, char *buffer, size_t size) {
            return target->Read(offset, size, data, buffer);
        }, true);
        if (scratch && (status.ok() || length)) *out = Slice(scratch, length);
        return status;
    }
};

class BufferedReadEnv final : public leveldb::EnvWrapper {
public:
    explicit BufferedReadEnv(leveldb::Env *env) : EnvWrapper(env) {}

    Status NewRandomAccessFile(const std::string &path, leveldb::RandomAccessFile **out) override
    {
        *out = nullptr;
        PendingFile<leveldb::RandomAccessFile> owner;
        Status status = target()->NewRandomAccessFile(path, &owner.value);
        if (!status.ok()) return status;
        if (!owner.value) return Status::IOError("Missing random access file");
        auto *copy = new (std::nothrow) BufferedRandomFile(owner.value);
        if (!copy) return Status::IOError("Cannot allocate buffered read wrapper");
        owner.release();
        *out = copy;
        return Status::OK();
    }
};

static leveldb::Env *buffered_reads(void *, leveldb::Env *delegate)
{
    return new BufferedReadEnv(delegate);
}

const XlLevelCppEnvironment *xl_leveldb_env_buffered_reads(void)
{
    static const XlLevelCppEnvironment factory{nullptr, buffered_reads};
    return &factory;
}

static leveldb::Env *read_only_environment(void *, leveldb::Env *delegate)
{
    return new ReadOnlyEnv(delegate);
}

const XlLevelCppEnvironment *xl_leveldb_env_read_only(void)
{
    static const XlLevelCppEnvironment factory{nullptr, read_only_environment};
    return &factory;
}

static bool unused_environment(const XlLevelEnvWrapper *wrapper)
{
    return wrapper && wrapper->holder && wrapper->holder->is_default &&
           wrapper->delegate && wrapper->delegate->rep && !wrapper->tracker;
}

void *xl_leveldb_env_install(void *opaque, const XlLevelCppEnvironment *provider)
{
    return capture([&] {
        auto *wrapper = static_cast<XlLevelEnvWrapper *>(opaque);
        if (!unused_environment(wrapper) || !provider || !provider->create)
            return Status::InvalidArgument("Expected an unused environment wrapper and a factory");
        auto *delegate = wrapper->delegate->rep;
        auto *env = provider->create(provider->state, delegate);
        if (!env || env == delegate || env == leveldb::Env::Default() ||
            (wrapper->base && env == wrapper->base->rep))
            return Status::InvalidArgument("Environment factory must return a new owned Env");
        wrapper->holder->rep = env;
        wrapper->holder->is_default = false;
        if (provider->create == read_only_environment) wrapper->read_only = 1;
        return Status::OK();
    });
}

void *xl_leveldb_env_observe(void *opaque)
{
    return capture([&] {
        auto *wrapper = static_cast<XlLevelEnvWrapper *>(opaque);
        if (!unused_environment(wrapper))
            return Status::InvalidArgument("Expected an unused environment wrapper");
        auto *env = new ObservedEnv(wrapper->delegate->rep);
        wrapper->holder->rep = env;
        wrapper->holder->is_default = false;
        wrapper->tracker = env;
        return Status::OK();
    });
}

int xl_leveldb_env_activity(void *opaque, XlLevelEnvActivity *result)
{
    const auto *wrapper = static_cast<const XlLevelEnvWrapper *>(opaque);
    if (!wrapper || !wrapper->tracker || !result) return 0;
    static_cast<const ObservedEnv *>(wrapper->tracker)->snapshot(result);
    return 1;
}

// Only replace an unpublished default handle. The C library will later
// delete both the owned Env and its wrapper when the last dependency drops.
void *xl_leveldb_env_memory(void *environment)
{
    return capture([&] {
        auto *holder = static_cast<leveldb_env_t *>(environment);
        if (!holder || !holder->is_default)
            return Status::InvalidArgument("Expected a fresh default environment");
        std::unique_ptr<leveldb::Env> memory(leveldb::NewMemEnv(holder->rep));
        if (!memory) throw std::bad_alloc();
        holder->rep = new MemoryEnvironment(std::move(memory));
        holder->is_default = false;
        return Status::OK();
    });
}

int xl_leveldb_env_exists(const char *path)
{
    return xl_leveldb_env_exists_in(nullptr, path);
}

int xl_leveldb_env_exists_in(void *environment, const char *path)
{
    bool exists = false;
    try {
        with_path(path, [&](const char *local) {
            exists = selected_env(environment)->FileExists(local);
            return Status::OK();
        });
    } catch (...) {
        return 0;
    }
    return exists;
}

void *xl_leveldb_env_create_dir(const char *path)
{
    return xl_leveldb_env_create_dir_in(nullptr, path);
}

void *xl_leveldb_env_create_dir_in(void *environment, const char *path)
{
    return env_operation(environment, path, &leveldb::Env::CreateDir);
}

void *xl_leveldb_env_remove_dir(const char *path)
{
    return xl_leveldb_env_remove_dir_in(nullptr, path);
}

void *xl_leveldb_env_remove_dir_in(void *environment, const char *path)
{
    return env_operation(environment, path, &leveldb::Env::RemoveDir);
}

void *xl_leveldb_env_remove_file(const char *path)
{
    return xl_leveldb_env_remove_file_in(nullptr, path);
}

void *xl_leveldb_env_remove_file_in(void *environment, const char *path)
{
    return env_operation(environment, path, &leveldb::Env::RemoveFile);
}

void *xl_leveldb_env_rename(const char *source, const char *target)
{
    return xl_leveldb_env_rename_in(nullptr, source, target);
}

void *xl_leveldb_env_rename_in(void *environment, const char *source, const char *target)
{
    return xl_leveldb_env_rename_with_base(environment, nullptr, source, target);
}

void *xl_leveldb_env_rename_with_base(void *environment, void *opaque, const char *source, const char *target)
{
    const auto *wrapper = static_cast<const XlLevelEnvWrapper *>(opaque);
    auto *base = selected_env(wrapper ? wrapper->base : environment);
    return env_path(environment, source, [&](leveldb::Env *env, const char *from) {
        return with_path(target, [&](const char *to) {
            // MemEnv removes the target before looking up the source again.
            // A self-rename would delete the live FileState.
            if (base != leveldb::Env::Default() && (!wrapper || !wrapper->read_only) &&
                std::strcmp(from, to) == 0)
                return env->FileExists(from) ? Status::OK() : Status::IOError(from, "File not found");
            return env->RenameFile(from, to);
        });
    });
}

void xl_leveldb_env_children(const char *path, void **result, size_t *count, void **error)
{
    xl_leveldb_env_children_in(nullptr, path, result, count, error);
}

void xl_leveldb_env_children_in(void *environment, const char *path, void **result, size_t *count, void **error)
{
    *result = nullptr;
    *count = 0;
    *error = env_path(environment, path, [&](leveldb::Env *env, const char *local) {
        std::unique_ptr<Children> names(new Children());
        Status status = env->GetChildren(local, names.get());
        if (status.ok()) status = names_to_utf8(*names);
        if (status.ok()) {
            *count = names->size();
            *result = names.release();
        }
        return status;
    });
}

void xl_leveldb_env_child(void *children, size_t index, void **data, size_t *size)
{
    const auto *names = static_cast<const Children *>(children);
    if (index >= names->size()) {
        *size = 0;
        *data = nullptr;
        return;
    }
    const std::string& name = (*names)[index];
    *size = name.size();
    *data = copy_bytes(name);
}

void xl_leveldb_env_children_drop(void *children) { delete static_cast<Children *>(children); }

void *xl_leveldb_env_write_file(const char *path, const char *data, size_t size)
{
    return xl_leveldb_env_write_file_in(nullptr, path, data, size);
}

void *xl_leveldb_env_write_file_in(void *environment, const char *path, const char *data, size_t size)
{
    return env_path(environment, path, [&](leveldb::Env *env, const char *local) {
        return leveldb::WriteStringToFile(env, counted(data, size), local);
    });
}

void xl_leveldb_env_read_file(const char *path, void **data, size_t *size, void **error)
{
    xl_leveldb_env_read_file_in(nullptr, path, data, size, error);
}

void xl_leveldb_env_read_file_in(void *environment, const char *path, void **data, size_t *size, void **error)
{
    *data = nullptr;
    *size = 0;
    *error = env_path(environment, path, [&](leveldb::Env *env, const char *local) {
        std::string bytes;
        Status status = leveldb::ReadFileToString(env, local, &bytes);
        if (status.ok()) {
            *data = copy_bytes(bytes);
            if (!*data) throw std::bad_alloc();
            *size = bytes.size();
        }
        return status;
    });
}

void xl_leveldb_env_lock(const char *path, void **result, void **error)
{
    xl_leveldb_env_lock_in(nullptr, path, result, error);
}

void xl_leveldb_env_lock_in(void *environment, const char *path, void **result, void **error)
{
    *result = nullptr;
    *error = env_path(environment, path, [&](leveldb::Env *env, const char *local) {
        std::unique_ptr<Lock> holder(new Lock());
        holder->environment = env;
        Status status = env->LockFile(local, &holder->native);
        if (!status.ok()) return status;
        if (!holder->native) return Status::IOError("Missing file lock");
        *result = holder.release();
        return status;
    });
}

void *xl_leveldb_env_unlock(void *lock)
{
    return capture([&] { return static_cast<Lock *>(lock)->unlock(); });
}

void xl_leveldb_env_lock_drop(void *lock) { delete static_cast<Lock *>(lock); }

void xl_leveldb_env_file_logger(void *environment, void *lease, const char *path, void **provider, void **error)
{
    *provider = nullptr;
    *error = env_path(environment, path, [&](leveldb::Env *env, const char *local) {
        std::unique_ptr<LogProviderOwner> owner(new LogProviderOwner);
        owner->lease.hold(static_cast<XlLevelEnvWrapper *>(lease));
        Status status = env->NewLogger(local, &owner->handle.rep);
        if (!status.ok()) return status;
        if (!owner->handle.rep) return Status::IOError("LevelDB environment returned no logger");
        *provider = owner.release()->publish();
        return Status::OK();
    });
}

void *xl_leveldb_logger_write(void *logger, const char *message)
{
    auto *handle = static_cast<leveldb_logger_t *>(logger);
    if (!handle || !handle->rep || !message) {
        return capture([] { return Status::InvalidArgument("Invalid LevelDB logger or message"); });
    }
    return xl_leveldb_env_log_line(handle->rep, message);
}

void xl_leveldb_env_logger(const char *path, void **result, void **error)
{
    xl_leveldb_env_logger_in(nullptr, path, result, error);
}

void xl_leveldb_env_logger_in(void *environment, const char *path, void **result, void **error)
{
    *result = nullptr;
    *error = env_path(environment, path, [&](leveldb::Env *env, const char *local) {
        PendingFile<leveldb::Logger> logger;
        Status status = env->NewLogger(local, &logger.value);
        if (!status.ok()) return status;
        if (!logger.value) return Status::IOError("Missing file logger");
        *result = logger.release();
        return status;
    });
}

void *xl_leveldb_env_log_line(void *logger, const char *message)
{
    return capture_action([&] { log_line(static_cast<leveldb::Logger *>(logger), "%s", message); });
}

void xl_leveldb_env_logger_drop(void *logger) { delete static_cast<leveldb::Logger *>(logger); }

uint64_t xl_leveldb_env_now(void)
{
    return xl_leveldb_env_now_in(nullptr);
}

uint64_t xl_leveldb_env_now_in(void *environment)
{
    return selected_env(environment)->NowMicros();
}

void xl_leveldb_env_sleep(int microseconds)
{
    xl_leveldb_env_sleep_in(nullptr, microseconds);
}

void xl_leveldb_env_sleep_in(void *environment, int microseconds)
{
    selected_env(environment)->SleepForMicroseconds(microseconds);
}

void xl_leveldb_env_test_directory(void **data, size_t *size, void **error)
{
    xl_leveldb_env_test_directory_in(nullptr, data, size, error);
}

void xl_leveldb_env_test_directory_in(void *environment, void **data, size_t *size, void **error)
{
    *data = nullptr;
    *size = 0;
    *error = capture([&] {
        std::string directory;
        Status status = selected_env(environment)->GetTestDirectory(&directory);
#ifdef _WIN32
        if (status.ok()) status = filename_to_utf8(directory, file_code_page());
#endif
        if (status.ok()) {
            *data = copy_bytes(directory);
            if (!*data) throw std::bad_alloc();
            *size = directory.size();
        }
        return status;
    });
}

void *xl_leveldb_env_submit_tracked(void *lease, int dedicated, void *argument,
                                    XlLevelBackgroundWork function, void *context,
                                    const XlLevelCleanupOwner *owner)
{
    try {
        std::unique_ptr<WorkTicket> ticket(new WorkTicket(std::make_shared<WorkSignal>()));
        if (!(*ticket)->valid()) return nullptr;
        auto *view = static_cast<XlLevelEnvWrapper *>(lease);
        SubmitWork submit = dedicated ? &leveldb::Env::StartThread : &leveldb::Env::Schedule;
        if (submit_work(submit, view ? view->holder : nullptr, argument, function, context,
                        owner, view, *ticket) != ok) return nullptr;
        return ticket.release();
    } catch (...) { return nullptr; }
}

int xl_leveldb_work_wait(void *handle, int timeout_ms)
{
    if (!handle || timeout_ms < 0) return -1;
    try { return (*static_cast<WorkTicket *>(handle))->wait(timeout_ms); }
    catch (...) { return -1; }
}

void xl_leveldb_work_close(void *handle)
{
    delete static_cast<WorkTicket *>(handle);
}

int xl_leveldb_env_schedule(void *argument, XlLevelBackgroundWork function, void *context,
                            const XlLevelCleanupOwner *owner)
{
    return xl_leveldb_env_schedule_in(nullptr, argument, function, context, owner);
}

int xl_leveldb_env_schedule_owned(void *lease, void *argument,
    XlLevelBackgroundWork function, void *context, const XlLevelCleanupOwner *owner)
{
    auto *view = static_cast<XlLevelEnvWrapper *>(lease);
    return submit_work(&leveldb::Env::Schedule, view ? view->holder : nullptr, argument,
                       function, context, owner, view);
}

int xl_leveldb_env_schedule_in(void *environment, void *argument, XlLevelBackgroundWork function,
                                void *context, const XlLevelCleanupOwner *owner)
{
    return submit_work(&leveldb::Env::Schedule, environment, argument, function, context, owner);
}

int xl_leveldb_env_start_thread(void *argument, XlLevelBackgroundWork function, void *context,
                                const XlLevelCleanupOwner *owner)
{
    return xl_leveldb_env_start_thread_in(nullptr, argument, function, context, owner);
}

int xl_leveldb_env_start_thread_owned(void *lease, void *argument,
    XlLevelBackgroundWork function, void *context, const XlLevelCleanupOwner *owner)
{
    auto *view = static_cast<XlLevelEnvWrapper *>(lease);
    return submit_work(&leveldb::Env::StartThread, view ? view->holder : nullptr, argument,
                       function, context, owner, view);
}

int xl_leveldb_env_start_thread_in(void *environment, void *argument, XlLevelBackgroundWork function,
                                void *context, const XlLevelCleanupOwner *owner)
{
    return submit_work(&leveldb::Env::StartThread, environment, argument, function, context, owner);
}

void xl_leveldb_sst_sequential(const char *path, void **result, void **error)
{
    xl_leveldb_sst_sequential_in(nullptr, path, result, error);
}

void xl_leveldb_sst_sequential_in(void *environment, const char *path, void **result, void **error)
{
    *result = nullptr;
    *error = capture([&] {
        return with_path(path, [&](const char *local) {
            PendingFile<leveldb::SequentialFile> file;
            Status status = selected_env(environment)->NewSequentialFile(local, &file.value);
            if (!status.ok()) return status;
            if (!file.value) return Status::IOError("Missing sequential file");
            *result = file.release();
            return status;
        });
    });
}

void xl_leveldb_sst_random(const char *path, void **result, void **error)
{
    xl_leveldb_sst_random_in(nullptr, path, result, error);
}

void xl_leveldb_sst_random_owned(void *lease, const char *path, void **result, void **error)
{
    auto *view = static_cast<XlLevelEnvWrapper *>(lease);
    xl_leveldb_sst_random_in(view ? view->holder : nullptr, path, result, error);
    if (*result) static_cast<RandomFile *>(*result)->lease.hold(view);
}

void xl_leveldb_sst_random_in(void *environment, const char *path, void **result, void **error)
{
    *result = nullptr;
    *error = capture([&] {
        return with_path(path, [&](const char *local) {
            std::unique_ptr<RandomFile> holder(new RandomFile());
            PendingFile<leveldb::RandomAccessFile> file;
            Status status = selected_env(environment)->NewRandomAccessFile(local, &file.value);
            if (!status.ok()) return status;
            if (!file.value) return Status::IOError("Missing random access file");
            holder->file.reset(file.release());
            *result = holder.release();
            return status;
        });
    });
}

void xl_leveldb_sst_writable(const char *path, int append, void **result, void **error)
{
    xl_leveldb_sst_writable_in(nullptr, path, append, result, error);
}

void xl_leveldb_sst_writable_owned(void *lease, const char *path, int append, void **result, void **error)
{
    auto *view = static_cast<XlLevelEnvWrapper *>(lease);
    xl_leveldb_sst_writable_in(view ? view->holder : nullptr, path, append, result, error);
    if (*result) static_cast<WritableFile *>(*result)->lease.hold(view);
}

void xl_leveldb_sst_writable_in(void *environment, const char *path, int append, void **result, void **error)
{
    *result = nullptr;
    *error = capture([&] {
        return with_path(path, [&](const char *local) {
            std::unique_ptr<WritableFile> holder(new WritableFile());
            auto *env = selected_env(environment);
            PendingFile<leveldb::WritableFile> file;
            Status status = append ? env->NewAppendableFile(local, &file.value) : env->NewWritableFile(local, &file.value);
            if (!status.ok()) return status;
            if (!file.value) return Status::IOError("Missing writable file");
            holder->file.reset(file.release());
            *result = holder.release();
            return status;
        });
    });
}

void xl_leveldb_sst_sequential_drop(void *file) { delete static_cast<leveldb::SequentialFile *>(file); }
void xl_leveldb_sst_random_drop(void *file) { release(static_cast<RandomFile *>(file)); }
void xl_leveldb_sst_writable_drop(void *file) { release(static_cast<WritableFile *>(file)); }

void xl_leveldb_sst_sequential_read_ex(void *handle, size_t wanted, int keep_partial,
                                       void **data, size_t *length, void **error)
{
    auto *file = static_cast<leveldb::SequentialFile *>(handle);
    read_file(wanted, data, length, error, [&](Slice *value, char *scratch, size_t count) {
        return file->Read(count, value, scratch);
    }, keep_partial != 0);
}

void xl_leveldb_sst_sequential_read(void *handle, size_t wanted, void **data, size_t *length, void **error)
{
    xl_leveldb_sst_sequential_read_ex(handle, wanted, 0, data, length, error);
}

void xl_leveldb_sst_random_read_ex(void *handle, uint64_t offset, size_t wanted, int keep_partial,
                                   void **data, size_t *length, void **error)
{
    const auto *file = static_cast<RandomFile *>(handle);
    read_file(wanted, data, length, error, [&](Slice *value, char *scratch, size_t count) {
        return file->file->Read(offset, count, value, scratch);
    }, keep_partial != 0);
}

void xl_leveldb_sst_random_read(void *handle, uint64_t offset, size_t wanted,
                                void **data, size_t *length, void **error)
{
    xl_leveldb_sst_random_read_ex(handle, offset, wanted, 0, data, length, error);
}

void xl_leveldb_sst_sequential_read_into_ex(void *handle, char *buffer, size_t size,
                                            int64_t start, int64_t count, int keep_partial,
                                            size_t *length, void **error)
{
    auto *file = static_cast<leveldb::SequentialFile *>(handle);
    read_into(buffer, size, start, count, length, error, [&](Slice *value, char *scratch, size_t wanted) {
        return file->Read(wanted, value, scratch);
    }, keep_partial != 0);
}

void xl_leveldb_sst_sequential_read_into(void *handle, char *buffer, size_t size,
                                         int64_t start, int64_t count, size_t *length, void **error)
{
    xl_leveldb_sst_sequential_read_into_ex(handle, buffer, size, start, count, 0, length, error);
}

void xl_leveldb_sst_random_read_into_ex(void *handle, uint64_t offset, char *buffer, size_t size,
                                        int64_t start, int64_t count, int keep_partial,
                                        size_t *length, void **error)
{
    const auto *file = static_cast<RandomFile *>(handle);
    read_into(buffer, size, start, count, length, error, [&](Slice *value, char *scratch, size_t wanted) {
        return file->file->Read(offset, wanted, value, scratch);
    }, keep_partial != 0);
}

void xl_leveldb_sst_random_read_into(void *handle, uint64_t offset, char *buffer, size_t size,
                                     int64_t start, int64_t count, size_t *length, void **error)
{
    xl_leveldb_sst_random_read_into_ex(handle, offset, buffer, size, start, count, 0, length, error);
}

void *xl_leveldb_sst_sequential_skip(void *file, uint64_t wanted)
{
    return capture([&] { return static_cast<leveldb::SequentialFile *>(file)->Skip(wanted); });
}

void *xl_leveldb_sst_writable_append(void *handle, const char *data, size_t length)
{
    return capture([&] {
        auto *writer = static_cast<WritableFile *>(handle);
        const Status status = check_writable(writer);
        return status.ok() ? writer->file->Append(counted(data, length)) : status;
    });
}

// Borrow only the selected span for the synchronous Append. Do not
// retry a failed write: the provider may already have committed a prefix.
void *xl_leveldb_sst_writable_append_range(void *handle, const char *data, size_t length,
                                           int64_t start, int64_t count)
{
    return capture([&] {
        auto *writer = static_cast<WritableFile *>(handle);
        const Status status = check_writable(writer);
        if (!status.ok()) return status;
        if (start < 0 || static_cast<uint64_t>(start) > length || count < -1 || (length && !data))
            return Status::InvalidArgument("Invalid file write buffer");
        size_t available = length - static_cast<size_t>(start);
        if (count >= 0 && static_cast<uint64_t>(count) > available)
            return Status::InvalidArgument("File write exceeds source");
        size_t wanted = count < 0 ? available : static_cast<size_t>(count);
        return writer->file->Append(wanted ? Slice(data + start, wanted) : Slice());
    });
}

void *xl_leveldb_sst_writable_flush(void *handle)
{
    return capture([&] {
        auto *writer = static_cast<WritableFile *>(handle);
        const Status status = check_writable(writer);
        return status.ok() ? writer->file->Flush() : status;
    });
}

void *xl_leveldb_sst_writable_sync(void *handle)
{
    return capture([&] {
        auto *writer = static_cast<WritableFile *>(handle);
        const Status status = check_writable(writer);
        return status.ok() ? writer->file->Sync() : status;
    });
}

void *xl_leveldb_sst_writable_close(void *handle)
{
    return capture([&] {
        auto *writer = static_cast<WritableFile *>(handle);
        if (!writer->file) return Status::OK();
        const Status status = check_writable(writer);
        if (!status.ok()) return status;
        auto file = std::move(writer->file);
        Status closed = file->Close();
        file.reset();
        writer->lease.release();
        return closed;
    });
}

void xl_leveldb_sst_file_size(const char *path, uint64_t *size, void **error)
{
    xl_leveldb_sst_file_size_in(nullptr, path, size, error);
}

void xl_leveldb_sst_file_size_in(void *environment, const char *path, uint64_t *size, void **error)
{
    *size = 0;
    *error = capture([&] {
        return with_path(path, [&](const char *local) {
            return selected_env(environment)->GetFileSize(local, size);
        });
    });
}

void *xl_leveldb_sst_dump(const char *path, void *handle)
{
    return xl_leveldb_sst_dump_in(nullptr, path, handle);
}

void *xl_leveldb_sst_dump_in(void *environment, const char *path, void *handle)
{
    return capture([&] {
        auto *writer = static_cast<WritableFile *>(handle);
        const Status status = check_writable(writer);
        if (!status.ok()) return status;
        return with_path(path, [&](const char *local) {
#ifdef _WIN32
            // DumpFile guesses the type using '/' as its only separator.
            // Use the unmodified native path for I/O, including extended paths.
            std::string name(path);
            std::replace(name.begin(), name.end(), '\\', '/');
            DumpPath env(selected_env(environment), local);
            return leveldb::DumpFile(&env, name, writer->file.get());
#else
            return leveldb::DumpFile(selected_env(environment), local, writer->file.get());
#endif
        });
    });
}

XlLevelTableOptions xl_leveldb_sst_options(void)
{
    const leveldb::Options defaults;
    return {defaults.block_size, 0, defaults.block_restart_interval, defaults.compression, 0, 0};
}

void xl_leveldb_sst_builder(void *handle, XlLevelTableOptions options, void **result, void **error)
{
    xl_leveldb_sst_builder_with(handle, options, nullptr, result, error);
}

void xl_leveldb_sst_builder_with(void *handle, XlLevelTableOptions options, void *source, void **result, void **error)
{
    const auto *owner = static_cast<const XlLevelOpenOptions *>(source);
    *result = nullptr;
    *error = capture([&] {
        auto *writer = static_cast<WritableFile *>(handle);
        Status status = check_writable(writer);
        if (status.ok()) status = check_options(options, owner);
        if (!status.ok()) return status;
        std::unique_ptr<Builder> builder(new Builder(options, owner));
        builder->native.reset(new leveldb::TableBuilder(builder->config.native, writer->file.get()));
        builder->writer = writer;
        writer->building = true;
        retain(writer);
        *result = builder.release();
        return Status::OK();
    });
}

void xl_leveldb_sst_builder_drop(void *builder) { delete static_cast<Builder *>(builder); }

void *xl_leveldb_sst_builder_add(void *handle, const char *key, size_t key_size,
                                 const char *value, size_t value_size)
{
    return xl_leveldb_sst_builder_add_views(handle, key, key_size, 0, key_size,
                                             value, value_size, 0, value_size);
}

void *xl_leveldb_sst_builder_add_views(void *handle,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n)
{
    return capture([&] {
        auto *builder = static_cast<Builder *>(handle);
        if (!builder || !builder->writer) return Status::InvalidArgument("Table builder has ended");
        // Each entry's three lengths in the table format are 32-bit varints.
        if (count > UINT32_MAX || n > UINT32_MAX)
            return Status::InvalidArgument("Table key or value exceeds the block format");
        if (!valid_slice_range(key, size, start, count) || !valid_slice_range(value, length, offset, n))
            return Status::InvalidArgument("Invalid LevelDB table field");
        const Slice input = bounded_slice(key, size, start, count);
        if (builder->seen_key && builder->config.native.comparator->Compare(input, builder->last_key) <= 0)
            return Status::InvalidArgument("Table keys must be strictly increasing");
        std::string remember = input.ToString();
        try {
            builder->native->Add(input, bounded_slice(value, length, offset, n));
        } catch (...) {
            builder->abandon();
            throw;
        }
        builder->last_key.swap(remember);
        builder->seen_key = true;
        return builder->native->status();
    });
}

void *xl_leveldb_sst_builder_options(void *handle, XlLevelTableOptions options)
{
    return capture([&] {
        auto *builder = static_cast<Builder *>(handle);
        if (!builder->writer) return Status::InvalidArgument("Table builder has ended");
        Status status = check_options(options);
        if (!status.ok()) return status;
        auto& config = builder->config;
        if (options.bloom_bits != config.values.bloom_bits || options.cache_bytes != config.values.cache_bytes)
            return Status::InvalidArgument("Cannot replace a table builder's Bloom filter or cache");
        auto changed = config.native;
        apply_options(changed, options);
        if (options.restart_interval < config.values.restart_interval) {
            // A live BlockBuilder retains the prior restart counter.
            status = builder->flush();
            if (!status.ok()) return status;
        }
        status = builder->native->ChangeOptions(changed);
        if (status.ok()) {
            config.native = changed;
            config.values = options;
        }
        return status;
    });
}

void *xl_leveldb_sst_builder_flush(void *handle)
{
    return capture([&] {
        auto *builder = static_cast<Builder *>(handle);
        if (!builder->writer) return Status::InvalidArgument("Table builder has ended");
        return builder->flush();
    });
}

void *xl_leveldb_sst_builder_finish(void *handle)
{
    return capture([&] {
        auto *builder = static_cast<Builder *>(handle);
        if (!builder->writer) return Status::InvalidArgument("Table builder has ended");
        Status status = builder->flush();
        if (!status.ok()) {
            builder->abandon();
            return status;
        }
        // Finish() flushes again and then marks the upstream builder closed.
        // The empty data block and OK status make that second flush allocation-free.
        try {
            status = builder->native->Finish();
            builder->release_writer();
            return status;
        } catch (...) {
            builder->release_writer();
            throw;
        }
    });
}

void xl_leveldb_sst_builder_abandon(void *handle)
{
    static_cast<Builder *>(handle)->abandon();
}

void *xl_leveldb_sst_builder_status(void *builder)
{
    return capture([&] { return static_cast<Builder *>(builder)->native->status(); });
}

uint64_t xl_leveldb_sst_builder_entries(void *builder)
{
    return static_cast<Builder *>(builder)->native->NumEntries();
}

uint64_t xl_leveldb_sst_builder_size(void *builder)
{
    return static_cast<Builder *>(builder)->native->FileSize();
}

void xl_leveldb_sst_table(void *handle, uint64_t size, XlLevelTableOptions options, void **result, void **error)
{
    xl_leveldb_sst_table_with(handle, size, options, nullptr, result, error);
}

void xl_leveldb_sst_table_with(void *handle, uint64_t size, XlLevelTableOptions options, void *source,
                               void **result, void **error)
{
    const auto *owner = static_cast<const XlLevelOpenOptions *>(source);
    *result = nullptr;
    *error = capture([&] {
        Status status = check_options(options, owner);
        if (!status.ok()) return status;
        auto *file = static_cast<RandomFile *>(handle);
        std::unique_ptr<Table> table(new Table(options, owner));
        leveldb::Table *native = nullptr;
        status = leveldb::Table::Open(table->config.native, file->file.get(), size, &native);
        table->native.reset(native);
        if (status.ok()) {
            table->file = file;
            retain(file);
            *result = table.release();
        }
        return status;
    });
}

void xl_leveldb_sst_table_drop(void *table) { release(static_cast<Table *>(table)); }

void xl_leveldb_sst_table_offset(void *table, const char *key, size_t size, uint64_t *offset, void **error)
{
    xl_leveldb_sst_table_offset_view(table, key, size, 0, size, offset, error);
}

void xl_leveldb_sst_table_offset_view(void *table,
    const char *key, size_t size, size_t start, size_t count, uint64_t *offset, void **error)
{
    *offset = 0;
    *error = capture([&] {
        if (!table || !valid_slice_range(key, size, start, count))
            return Status::InvalidArgument("Invalid LevelDB table lookup");
        *offset = static_cast<Table *>(table)->native->ApproximateOffsetOf(bounded_slice(key, size, start, count));
        return Status::OK();
    });
}

void xl_leveldb_sst_iterator(void *handle, int verify, int fill_cache, void **result, void **error)
{
    *result = nullptr;
    *error = capture([&] {
        auto *table = static_cast<Table *>(handle);
        leveldb::ReadOptions options;
        options.verify_checksums = verify != 0;
        options.fill_cache = fill_cache != 0;
        std::unique_ptr<TableIterator> iterator(new TableIterator());
        iterator->native.reset(table->native->NewIterator(options));
        iterator->table = table;
        retain(table);
        *result = iterator.release();
        return Status::OK();
    });
}

void xl_leveldb_iterator_new_empty(void **result, void **error)
{
    *result = nullptr;
    *error = capture_action([&] {
        std::unique_ptr<TableIterator> iterator(new TableIterator());
        iterator->native.reset(leveldb::NewEmptyIterator());
        *result = iterator.release();
    });
}

void xl_leveldb_iterator_new_error(int code, const char *first, size_t size1,
                                  const char *second, size_t size2, void **result, void **error)
{
    *result = nullptr;
    *error = capture_action([&] {
        std::unique_ptr<TableIterator> iterator(new TableIterator());
        const Status status = make_status(code, counted(first, size1), counted(second, size2));
        iterator->native.reset(leveldb::NewErrorIterator(status));
        *result = iterator.release();
    });
}

namespace {
// Own the pair outside both Iterator cleanup lists. A factory can register
// cleanups that still need the delegate when the custom iterator is deleted.
class OwnedIterator final : public Iterator {
    std::unique_ptr<Iterator> delegate;
    std::unique_ptr<Iterator> custom;

public:
    OwnedIterator(Iterator *source, std::unique_ptr<Iterator> &&view)
        : delegate(source), custom(std::move(view)) {}

    bool Valid() const override { return custom->Valid(); }
    void SeekToFirst() override { custom->SeekToFirst(); }
    void SeekToLast() override { custom->SeekToLast(); }
    void Seek(const Slice &key) override { custom->Seek(key); }
    void Next() override { custom->Next(); }
    void Prev() override { custom->Prev(); }
    Slice key() const override { return custom->key(); }
    Slice value() const override { return custom->value(); }
    Status status() const override { return custom->status(); }
};

// No bytewise ordering assumption. A custom comparator can interleave
// matching and non-matching keys or reverse their normal order.
class PrefixIterator final : public Iterator {
    Iterator *source;
    const std::string prefix;

    void forward()
    {
        while (source->Valid() && !source->key().starts_with(prefix)) source->Next();
    }
    void backward()
    {
        while (source->Valid() && !source->key().starts_with(prefix)) source->Prev();
    }

public:
    PrefixIterator(Iterator *iterator, const Slice &bytes) : source(iterator), prefix(bytes.ToString()) {}

    bool Valid() const override { return source->Valid(); }
    void SeekToFirst() override { source->SeekToFirst(); forward(); }
    void SeekToLast() override { source->SeekToLast(); backward(); }
    void Seek(const Slice &key) override { source->Seek(key); forward(); }
    void Next() override { source->Next(); forward(); }
    void Prev() override { source->Prev(); backward(); }
    Slice key() const override { return source->key(); }
    Slice value() const override { return source->value(); }
    Status status() const override { return source->status(); }
};

Iterator *prefix_view(void *state, Iterator *source)
{
    return new PrefixIterator(source, *static_cast<const Slice *>(state));
}

void *wrap_iterator(leveldb_iterator_t *db, TableIterator *table, const XlLevelCppIterator *provider)
{
    return capture([&] {
        Iterator *source = db ? db->rep : table ? table->native.get() : nullptr;
        if (!source || !provider || !provider->create || source->Valid())
            return Status::InvalidArgument("Expected an unpositioned iterator and a factory");
        Iterator *result = provider->create(provider->state, source);
        if (!result || result == source)
            return Status::InvalidArgument("Iterator factory must return a new owned iterator");
        std::unique_ptr<Iterator> view(result);
        if (view->Valid())
            return Status::InvalidArgument("Iterator factory returned a positioned iterator");
        // All throwing work precedes the transfer. A rejected factory leaves
        // the original handle and any existing cleanup registrations intact.
        auto *pair = new OwnedIterator(source, std::move(view));
        if (db) {
            db->rep = pair;
        } else {
            table->native.release();
            table->native.reset(pair);
        }
        return Status::OK();
    });
}

void *prefix_iterator(leveldb_iterator_t *db, TableIterator *table, const char *prefix, size_t size)
{
    Slice bytes = counted(prefix, size);
    const XlLevelCppIterator provider{&bytes, prefix_view};
    return wrap_iterator(db, table, &provider);
}
} // namespace

void *xl_leveldb_iterator_wrap(leveldb_iterator_t *iterator, const XlLevelCppIterator *provider)
{
    return wrap_iterator(iterator, nullptr, provider);
}
void *xl_leveldb_sst_iterator_wrap(void *iterator, const XlLevelCppIterator *provider)
{
    return wrap_iterator(nullptr, static_cast<TableIterator *>(iterator), provider);
}
void *xl_leveldb_iterator_prefix(leveldb_iterator_t *iterator, const char *prefix, size_t size)
{
    return prefix_iterator(iterator, nullptr, prefix, size);
}
void *xl_leveldb_sst_iterator_prefix(void *iterator, const char *prefix, size_t size)
{
    return prefix_iterator(nullptr, static_cast<TableIterator *>(iterator), prefix, size);
}

int xl_leveldb_iterator_register_cleanup(void *iterator, void *first, void *second,
                                         XlLevelIteratorCleanup callback, void *context,
                                         const XlLevelCleanupOwner *owner)
{
    if (!callback || !valid_callback_owner(owner))
        return invalid_argument;
    try {
        std::unique_ptr<IteratorCleanup> cleanup(new IteratorCleanup(callback, first, second, context));
        if (!cleanup->owner.hold(*owner)) return native_failure;
        static_cast<TableIterator *>(iterator)->native->RegisterCleanup(IteratorCleanup::run, cleanup.get(), nullptr);
        cleanup.release();
        return ok;
    } catch (const std::bad_alloc&) {
        return no_memory;
    } catch (...) {
        return native_failure;
    }
}

void xl_leveldb_sst_iterator_drop(void *iterator) { delete static_cast<TableIterator *>(iterator); }
int xl_leveldb_sst_iterator_valid(void *iterator) { return static_cast<TableIterator *>(iterator)->native->Valid(); }
void *xl_leveldb_sst_iterator_first(void *iterator)
{
    return capture_action([&] { static_cast<TableIterator *>(iterator)->native->SeekToFirst(); });
}
void *xl_leveldb_sst_iterator_last(void *iterator)
{
    return capture_action([&] { static_cast<TableIterator *>(iterator)->native->SeekToLast(); });
}
void *xl_leveldb_sst_iterator_seek(void *iterator, const char *key, size_t size)
{
    return xl_leveldb_sst_iterator_seek_view(iterator, key, size, 0, size);
}
void *xl_leveldb_sst_iterator_seek_view(void *iterator,
    const char *key, size_t size, size_t start, size_t count)
{
    return capture([&] {
        if (!iterator || !valid_slice_range(key, size, start, count))
            return Status::InvalidArgument("Invalid LevelDB iterator target");
        static_cast<TableIterator *>(iterator)->native->Seek(bounded_slice(key, size, start, count));
        return Status::OK();
    });
}
void *xl_leveldb_sst_iterator_next(void *iterator)
{
    return capture_action([&] { static_cast<TableIterator *>(iterator)->native->Next(); });
}
void *xl_leveldb_sst_iterator_prev(void *iterator)
{
    return capture_action([&] { static_cast<TableIterator *>(iterator)->native->Prev(); });
}
void xl_leveldb_sst_iterator_key(void *iterator, void **data, size_t *size)
{
    const Slice key = static_cast<TableIterator *>(iterator)->native->key();
    *size = key.size();
    *data = copy_bytes(key);
}
void xl_leveldb_sst_iterator_value(void *iterator, void **data, size_t *size)
{
    const Slice value = static_cast<TableIterator *>(iterator)->native->value();
    *size = value.size();
    *data = copy_bytes(value);
}
void *xl_leveldb_sst_iterator_status(void *iterator)
{
    return capture([&] { return static_cast<TableIterator *>(iterator)->native->status(); });
}

namespace {
// Keep the public C handle as the base subobject. The adapter owns this
// wrapper, so the C runtime will never delete it through a leveldb_t pointer.
struct OpenDatabase final : leveldb_t {
    std::unique_ptr<DB> original;
    std::unique_ptr<DB> custom; // destroyed first, with its delegate alive
};

void close_cpp_database(leveldb_t *database)
{
    delete static_cast<OpenDatabase *>(database);
}

class WriteGuard final : public DB {
    DB *delegate;

public:
    explicit WriteGuard(DB *database) : delegate(database) {}

    Status Put(const WriteOptions &, const Slice &, const Slice &) override
    { return Status::NotSupported("Put disabled by write guard"); }
    Status Delete(const WriteOptions &, const Slice &) override
    { return Status::NotSupported("Delete disabled by write guard"); }
    Status Write(const WriteOptions &, WriteBatch *) override
    { return Status::NotSupported("Write disabled by write guard"); }
    Status Get(const ReadOptions &options, const Slice &key, std::string *value) override
    { return delegate->Get(options, key, value); }
    Iterator *NewIterator(const ReadOptions &options) override
    { return delegate->NewIterator(options); }
    const leveldb::Snapshot *GetSnapshot() override { return delegate->GetSnapshot(); }
    void ReleaseSnapshot(const leveldb::Snapshot *snapshot) override
    { delegate->ReleaseSnapshot(snapshot); }
    bool GetProperty(const Slice &key, std::string *value) override
    { return delegate->GetProperty(key, value); }
    void GetApproximateSizes(const leveldb::Range *ranges, int count, uint64_t *sizes) override
    { delegate->GetApproximateSizes(ranges, count, sizes); }
    void CompactRange(const Slice *first, const Slice *last) override
    { delegate->CompactRange(first, last); }
};

DB *guard_writes(void *, DB *delegate)
{
    return new WriteGuard(delegate);
}

void *open_cpp_database(const char *path, leveldb_options_t *options, void *opaque,
                        const XlLevelCppDatabase *provider)
{
    auto *target = static_cast<XlLevelOpenTarget *>(opaque);
    return capture([&] {
        if (!target || !target->destination || *target->destination || target->release)
            return Status::InvalidArgument("Invalid LevelDB open target");
        if (provider && !provider->create)
            return Status::InvalidArgument("Missing LevelDB database factory");
        return with_path(path, [&](const char *local) {
            std::unique_ptr<OpenDatabase> database(new OpenDatabase{});
            Status status = DB::Open(options->rep, local, &database->rep);
            database->original.reset(database->rep);
            if (!status.ok()) return status;
            if (provider) {
                DB *custom = provider->create(provider->state, database->rep);
                if (!custom || custom == database->rep)
                    return Status::InvalidArgument("Database factory must return a new owned DB");
                database->custom.reset(custom);
                database->rep = custom;
            }
            target->release = close_cpp_database;
            *target->destination = database.release();
            return status;
        });
    });
}
} // namespace

void *xl_leveldb_cpp_open(const char *path, leveldb_options_t *options, void *target)
{
    return open_cpp_database(path, options, target, nullptr);
}

void *xl_leveldb_cpp_open_with(const char *path, leveldb_options_t *options, void *target,
                              const XlLevelCppDatabase *provider)
{
    if (!provider) return capture([] { return Status::InvalidArgument("Missing database provider"); });
    return open_cpp_database(path, options, target, provider);
}

const XlLevelCppDatabase *xl_leveldb_write_guard(void)
{
    static const XlLevelCppDatabase provider = {nullptr, guard_writes};
    return &provider;
}

void *xl_leveldb_cpp_repair(const char *path, leveldb_options_t *options)
{
    return capture([&] {
        return with_path(path, [&](const char *local) { return leveldb::RepairDB(local, options->rep); });
    });
}

void *xl_leveldb_cpp_destroy(const char *path, leveldb_options_t *options)
{
    return capture([&] {
        return with_path(path, [&](const char *local) { return leveldb::DestroyDB(local, options->rep); });
    });
}

void xl_leveldb_cpp_get(void *handle, void *settings,
                        const char *key, size_t size, void **data, size_t *length, void **error)
{
    auto db = static_cast<leveldb_t *>(handle);
    auto options = static_cast<const leveldb_readoptions_t *>(settings);
    *data = nullptr;
    *length = 0;
    *error = capture([&] {
        std::string value;
        Status status = db->rep->Get(options->rep, counted(key, size), &value);
        if (status.ok()) {
            *data = copy_bytes(value);
            if (!*data) throw std::bad_alloc();
            *length = value.size();
        }
        return status;
    });
}

void *xl_leveldb_cpp_put(void *handle, void *settings,
                         const char *key, size_t key_size, const char *value, size_t value_size)
{
    auto db = static_cast<leveldb_t *>(handle);
    auto options = static_cast<const leveldb_writeoptions_t *>(settings);
    return capture([&] {
        return db->rep->Put(options->rep, counted(key, key_size), counted(value, value_size));
    });
}

void *xl_leveldb_cpp_remove(void *handle, void *settings,
                            const char *key, size_t size)
{
    auto db = static_cast<leveldb_t *>(handle);
    auto options = static_cast<const leveldb_writeoptions_t *>(settings);
    return capture([&] { return db->rep->Delete(options->rep, counted(key, size)); });
}

// Keep the SDK call and result ownership identical to the full-byte APIs.
// Reject invalid spans before they can be mistaken for the empty key.
static void *invalid_db_view()
{
    return capture([] { return Status::InvalidArgument("Invalid LevelDB database field"); });
}

void xl_leveldb_cpp_get_view(void *handle, void *settings,
    const char *key, size_t size, size_t start, size_t count, void **data, size_t *length, void **error)
{
    if (!handle || !settings || !valid_slice_range(key, size, start, count)) {
        *data = nullptr;
        *length = 0;
        *error = invalid_db_view();
        return;
    }
    const Slice field = bounded_slice(key, size, start, count);
    xl_leveldb_cpp_get(handle, settings, field.data(), field.size(), data, length, error);
}

void *xl_leveldb_cpp_put_views(void *handle, void *settings,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n)
{
    // DB::Put and DB::Delete may encode the fields into a WriteBatch.
    if (!handle || !settings || !batch_field(key, size, start, count) ||
        !batch_field(value, length, offset, n)) return invalid_db_view();
    const Slice k = bounded_slice(key, size, start, count);
    const Slice v = bounded_slice(value, length, offset, n);
    return xl_leveldb_cpp_put(handle, settings, k.data(), k.size(), v.data(), v.size());
}

void *xl_leveldb_cpp_remove_view(void *handle, void *settings,
    const char *key, size_t size, size_t start, size_t count)
{
    if (!handle || !settings || !batch_field(key, size, start, count)) return invalid_db_view();
    const Slice k = bounded_slice(key, size, start, count);
    return xl_leveldb_cpp_remove(handle, settings, k.data(), k.size());
}

void *xl_leveldb_cpp_write(void *handle, void *settings, leveldb_writebatch_t *batch)
{
    auto db = static_cast<leveldb_t *>(handle);
    auto options = static_cast<const leveldb_writeoptions_t *>(settings);
    return capture([&] { return db->rep->Write(options->rep, &batch->rep); });
}

#include "leveldb_logging.inc"
#include "leveldb_cache.inc"
#include "leveldb_policy.inc"
