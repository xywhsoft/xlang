#include "leveldb_providers.h"

#include <leveldb/iterator.h>
#include <leveldb/db.h>
#include <leveldb/cache.h>
#include <leveldb/comparator.h>
#include <leveldb/filter_policy.h>
#include <leveldb/slice.h>
#include <memory>
#include <string>
#include <leveldb/env.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// The pinned LevelDB 1.23 C API keeps this handle opaque. The matched native
// test provider uses its definition from db/c.cc to supply an actual Logger.
struct leveldb_logger_t {
    leveldb::Logger *rep;
};

static std::atomic<int> comparisons{0};
static std::atomic<int> filters_created{0};
static std::atomic<int> filters_checked{0};
static std::atomic<int> log_calls{0};
static std::atomic<int> worker_calls{0};
static std::atomic<int> comparators_destroyed{0};
static std::atomic<int> filters_destroyed{0};
static std::atomic<int> loggers_destroyed{0};
#ifdef _WIN32
// Avoid pulling a static pthread implementation into the shared UCRT fixture.
static DWORD thread_id() { return GetCurrentThreadId(); }
#else
static std::thread::id thread_id() { return std::this_thread::get_id(); }
#endif
static const auto caller = thread_id();

static void record_worker()
{
    if (thread_id() != caller) ++worker_calls;
}

// Keep the LevelDB interface in a secondary base. The bridge must use the
// adjusted implementation pointer, and the complete object for destruction.
struct ProviderOwner {
    virtual ~ProviderOwner() = default;
    int tag = 17;
};

static std::atomic<int> database_stats[5]{};

// A second polymorphic base requires the bridge to use the adjusted DB*.
// The decorator must be destroyed while the original DB is still alive.
class StockDatabase final : public ProviderOwner, public leveldb::DB {
    leveldb::DB *db;

public:
    explicit StockDatabase(leveldb::DB *delegate) : db(delegate) { ++database_stats[0]; }
    ~StockDatabase() override
    {
        std::string value;
        if (tag == 17 && db->GetProperty("leveldb.stats", &value)) ++database_stats[3];
        ++database_stats[4];
    }
    leveldb::Status Put(const leveldb::WriteOptions &opts, const leveldb::Slice &key,
                        const leveldb::Slice &value) override
    { return db->Put(opts, key, value); }
    leveldb::Status Delete(const leveldb::WriteOptions &opts, const leveldb::Slice &key) override
    { return db->Delete(opts, key); }
    leveldb::Status Write(const leveldb::WriteOptions &opts, leveldb::WriteBatch *updates) override
    { return db->Write(opts, updates); }
    leveldb::Status Get(const leveldb::ReadOptions &opts, const leveldb::Slice &key,
                        std::string *value) override
    {
        ++database_stats[1];
        return db->Get(opts, key, value);
    }
    leveldb::Iterator *NewIterator(const leveldb::ReadOptions &opts) override
    { return db->NewIterator(opts); }
    const leveldb::Snapshot *GetSnapshot() override { return db->GetSnapshot(); }
    void ReleaseSnapshot(const leveldb::Snapshot *snapshot) override
    {
        db->ReleaseSnapshot(snapshot);
        ++database_stats[2];
    }
    bool GetProperty(const leveldb::Slice &name, std::string *out) override
    { return db->GetProperty(name, out); }
    void GetApproximateSizes(const leveldb::Range *ranges, int count, uint64_t *sizes) override
    { db->GetApproximateSizes(ranges, count, sizes); }
    void CompactRange(const leveldb::Slice *first, const leveldb::Slice *last) override
    { db->CompactRange(first, last); }
};

static leveldb::DB *make_stock_database(void *state, leveldb::DB *delegate)
{
    switch (*static_cast<int *>(state)) {
        case 1: return nullptr;
        case 2: return delegate;
        case 3: throw std::bad_alloc();
        case 4: throw 42;
        default: return new StockDatabase(delegate);
    }
}

const XlLevelCppDatabase *xl_leveldb_fixture_database(int mode)
{
    static int modes[] = {0, 1, 2, 3, 4};
    static const XlLevelCppDatabase factories[] = {
        {modes, make_stock_database}, {modes + 1, make_stock_database},
        {modes + 2, make_stock_database}, {modes + 3, make_stock_database},
        {modes + 4, make_stock_database}, {nullptr, nullptr}
    };
    return &factories[mode < 0 || mode > 5 ? 5 : mode];
}

int xl_leveldb_fixture_database_stat(int index)
{
    return index >= 0 && index < 5 ? database_stats[index].load() : -1;
}

static std::atomic<int> iterator_stats[4]{};

static void observe_source(void *source, void *)
{
    if (static_cast<leveldb::Iterator *>(source)->status().ok()) ++iterator_stats[2];
}

// Exercise an adjusted base pointer, including a cleanup that uses the
// original delegate after this object's derived destructor has returned.
class StockIterator final : public ProviderOwner, public leveldb::Iterator {
    leveldb::Iterator *source;
    bool positioned;

public:
    StockIterator(leveldb::Iterator *it, bool valid) : source(it), positioned(valid)
    {
        ++iterator_stats[0];
        RegisterCleanup(observe_source, it, nullptr);
    }
    ~StockIterator() override
    {
        if (tag == 17 && source->status().ok()) ++iterator_stats[1];
    }
    bool Valid() const override { return positioned || source->Valid(); }
    void SeekToFirst() override { source->SeekToFirst(); }
    void SeekToLast() override { source->SeekToLast(); }
    void Seek(const leveldb::Slice &key) override { source->Seek(key); }
    void Next() override { source->Next(); }
    void Prev() override { source->Prev(); }
    leveldb::Slice key() const override { return source->key(); }
    leveldb::Slice value() const override
    {
        ++iterator_stats[3];
        return leveldb::Slice("sealed");
    }
    leveldb::Status status() const override { return source->status(); }
};

static leveldb::Iterator *make_stock_iterator(void *state, leveldb::Iterator *source)
{
    switch (*static_cast<int *>(state)) {
        case 1: return nullptr;
        case 2: return source;
        case 3: throw std::bad_alloc();
        case 4: throw 42;
        case 6: return new StockIterator(source, true);
        default: return new StockIterator(source, false);
    }
}

const XlLevelCppIterator *xl_leveldb_fixture_iterator(int mode)
{
    static int modes[] = {0, 1, 2, 3, 4, 5, 6};
    static const XlLevelCppIterator factories[] = {
        {modes, make_stock_iterator}, {modes + 1, make_stock_iterator},
        {modes + 2, make_stock_iterator}, {modes + 3, make_stock_iterator},
        {modes + 4, make_stock_iterator}, {nullptr, nullptr}, {modes + 6, make_stock_iterator}
    };
    return &factories[mode < 0 || mode > 6 ? 5 : mode];
}

int xl_leveldb_fixture_iterator_stat(int index)
{
    return index >= 0 && index < 4 ? iterator_stats[index].load() : -1;
}

static std::atomic<int> cache_stats[5]{};

// Put the Cache interface after a separate polymorphic base. The virtual
// destructor must receive the adjusted pointer and a live delegate.
class StockCache final : public ProviderOwner, public leveldb::Cache {
    leveldb::Cache *delegate;
public:
    explicit StockCache(leveldb::Cache *cache) : delegate(cache) { ++cache_stats[0]; }
    ~StockCache() override
    {
        if (delegate->NewId() && tag == 17) ++cache_stats[3];
        ++cache_stats[4];
    }
    Handle *Insert(const leveldb::Slice &key, void *value, size_t charge,
                   void (*deleter)(const leveldb::Slice &, void *)) override
    {
        ++cache_stats[1];
        return delegate->Insert(key, value, charge, deleter);
    }
    Handle *Lookup(const leveldb::Slice &key) override
    {
        auto *result = delegate->Lookup(key);
        if (result) ++cache_stats[2];
        return result;
    }
    void *Value(Handle *pin) override { return delegate->Value(pin); }
    void Release(Handle *pin) override { delegate->Release(pin); }
    void Erase(const leveldb::Slice &key) override { delegate->Erase(key); }
    uint64_t NewId() override { return delegate->NewId(); }
    void Prune() override { delegate->Prune(); }
    size_t TotalCharge() const override { return delegate->TotalCharge(); }
};

static leveldb::Cache *make_stock_cache(void *state, leveldb::Cache *delegate)
{
    switch (*static_cast<int *>(state)) {
        case 1: return nullptr;
        case 2: return delegate;
        case 3: throw std::bad_alloc();
        case 4: throw 42;
        default: return new StockCache(delegate);
    }
}

const XlLevelCppCache *xl_leveldb_fixture_cache(int mode)
{
    static int modes[] = {0, 1, 2, 3, 4};
    static const XlLevelCppCache factories[] = {
        {modes, make_stock_cache}, {modes + 1, make_stock_cache}, {modes + 2, make_stock_cache},
        {modes + 3, make_stock_cache}, {modes + 4, make_stock_cache}, {nullptr, nullptr}
    };
    return &factories[mode < 0 || mode > 5 ? 5 : mode];
}

int xl_leveldb_fixture_cache_stat(int index)
{
    return index >= 0 && index < 5 ? cache_stats[index].load() : -1;
}

static std::atomic<int> env_stats[10]{};

// Return a scratch subview from sequential reads and a borrowed constant
// from positional reads. Both providers report an error after the prefix.
class DamagedFile final : public leveldb::SequentialFile, public leveldb::RandomAccessFile {
    bool consumed = false;
public:
    leveldb::Status Read(size_t n, leveldb::Slice *out, char *scratch) override
    {
        *out = leveldb::Slice();
        if (!consumed && n >= 4) {
            std::memcpy(scratch, "ZA\0B", 4);
            *out = leveldb::Slice(scratch + 1, 3);
            consumed = true;
        }
        return leveldb::Status::IOError("damaged page");
    }

    leveldb::Status Read(uint64_t offset, size_t n, leveldb::Slice *out, char *) const override
    {
        *out = (offset == 7 && n >= 3) ? leveldb::Slice("C\0D", 3) : leveldb::Slice();
        return leveldb::Status::IOError("damaged page");
    }

    leveldb::Status Skip(uint64_t) override { return leveldb::Status::NotSupported("skip"); }
};

// A real memory file accepts one byte, then its wrapper reports failure.
// Count every invocation to catch implicit retries and double closes.
class DamagedWriter final : public leveldb::WritableFile {
    std::unique_ptr<leveldb::WritableFile> file;
public:
    explicit DamagedWriter(leveldb::WritableFile *owned) : file(owned) {}
    ~DamagedWriter() override { ++env_stats[9]; }

    leveldb::Status Append(const leveldb::Slice& data) override {
        ++env_stats[4];
        if (data.empty()) {
            ++env_stats[5];
            return leveldb::Status::OK();
        }
        auto status = file->Append(leveldb::Slice(data.data(), 1));
        if (!status.ok()) return status;
        return leveldb::Status::IOError(leveldb::Slice("short\0write", 11));
    }

    leveldb::Status Flush() override {
        ++env_stats[6];
        return leveldb::Status::IOError("flush failed");
    }

    leveldb::Status Sync() override {
        ++env_stats[7];
        return leveldb::Status::NotSupported("sync disabled");
    }

    leveldb::Status Close() override {
        ++env_stats[8];
        auto status = file->Close();
        if (!status.ok()) return status;
        return leveldb::Status::IOError("close failed");
    }
};

class StockEnv final : public ProviderOwner, public leveldb::EnvWrapper {
public:
    explicit StockEnv(leveldb::Env *delegate) : EnvWrapper(delegate) { ++env_stats[0]; }
    ~StockEnv() override {
        if (target()->FileExists("/lease/marker")) ++env_stats[2];
        ++env_stats[3];
    }

    leveldb::Status NewSequentialFile(const std::string& path, leveldb::SequentialFile **out) override {
        if (path != "/lease/partial") return target()->NewSequentialFile(path, out);
        *out = new DamagedFile();
        return leveldb::Status::OK();
    }

    leveldb::Status NewRandomAccessFile(const std::string& path, leveldb::RandomAccessFile **out) override {
        if (path != "/lease/partial") return target()->NewRandomAccessFile(path, out);
        *out = new DamagedFile();
        return leveldb::Status::OK();
    }

    leveldb::Status NewWritableFile(const std::string& path, leveldb::WritableFile **out) override {
        ++env_stats[1];
        if (path != "/lease/output") return target()->NewWritableFile(path, out);
        *out = nullptr;
        leveldb::WritableFile *file = nullptr;
        auto status = target()->NewWritableFile(path, &file);
        std::unique_ptr<leveldb::WritableFile> pending(file);
        if (!status.ok()) return status;
        if (!pending) return leveldb::Status::IOError("missing delegate");
        *out = new DamagedWriter(pending.get());
        pending.release();
        return status;
    }

    leveldb::Status GetTestDirectory(std::string *path) override {
        *path = "/lease";
        return leveldb::Status::OK();
    }
};

static leveldb::Env *make_stock_env(void *state, leveldb::Env *delegate)
{
    switch (*static_cast<int *>(state)) {
        case 1: return nullptr;
        case 2: return delegate;
        case 3: return leveldb::Env::Default();
        case 4: throw std::bad_alloc();
        default: return new StockEnv(delegate);
    }
}

const XlLevelCppEnvironment *xl_leveldb_fixture_environment(int mode)
{
    static int modes[] = {0, 1, 2, 3, 4};
    static const XlLevelCppEnvironment factories[] = {
        {modes, make_stock_env}, {modes + 1, make_stock_env}, {modes + 2, make_stock_env},
        {modes + 3, make_stock_env}, {modes + 4, make_stock_env}, {nullptr, nullptr}
    };
    return &factories[mode < 0 || mode > 5 ? 5 : mode];
}

int xl_leveldb_fixture_environment_stat(int index)
{
    return index >= 0 && index < 10 ? env_stats[index].load() : -1;
}

class ShelfOrder final : public ProviderOwner, public leveldb::Comparator {
public:
    XlLevelCppComparator provider{};
    const char *Name() const override { return "xlang.test.shelf-order"; }
    int Compare(const leveldb::Slice& a, const leveldb::Slice& b) const override
    {
        ++comparisons;
        return a.compare(b);
    }
    void FindShortestSeparator(std::string* start, const leveldb::Slice& limit) const override
    {
        leveldb::BytewiseComparator()->FindShortestSeparator(start, limit);
    }
    void FindShortSuccessor(std::string* key) const override
    {
        leveldb::BytewiseComparator()->FindShortSuccessor(key);
    }
};

class Initials final : public ProviderOwner, public leveldb::FilterPolicy {
public:
    XlLevelCppFilter provider{};
    const char *Name() const override { return "xlang.test.initials"; }
    void CreateFilter(const leveldb::Slice* keys, int count, std::string* dst) const override
    {
        ++filters_created;
        // A literal list of first bytes, mapping empty keys to NUL.
        for (int i = 0; i < count; ++i)
            dst->push_back(keys[i].empty() ? '\0' : keys[i].data()[0]);
    }
    bool KeyMayMatch(const leveldb::Slice& key, const leveldb::Slice& filter) const override
    {
        ++filters_checked;
        return !filter.empty() && std::memchr(filter.data(), key.empty() ? 0 : key.data()[0], filter.size());
    }
};

const XlLevelCppComparator *xl_leveldb_fixture_cpp_comparator()
{
    auto *object = new ShelfOrder;
    object->provider = {object, object, [](void *p) {
        delete static_cast<ShelfOrder *>(p);
        ++comparators_destroyed;
    }};
    return &object->provider;
}

const XlLevelCppFilter *xl_leveldb_fixture_cpp_filter()
{
    auto *object = new Initials;
    object->provider = {object, object, [](void *p) {
        delete static_cast<Initials *>(p);
        ++filters_destroyed;
    }};
    return &object->provider;
}

const XlLevelCppComparator *xl_leveldb_fixture_missing_cpp_comparator()
{
    static const XlLevelCppComparator invalid{};
    return &invalid;
}

const XlLevelCppFilter *xl_leveldb_fixture_missing_cpp_filter()
{
    static const XlLevelCppFilter invalid{};
    return &invalid;
}

static int compare_reverse(void *, const char *left, size_t left_size,
                           const char *right, size_t right_size)
{
    ++comparisons;
    record_worker();
    const size_t prefix = std::min(left_size, right_size);
    const int result = prefix ? std::memcmp(left, right, prefix) : 0;
    if (result != 0) return result < 0 ? 1 : -1;
    return (left_size < right_size) - (left_size > right_size);
}

static const char *comparator_name(void *)
{
    return "xlang.test.reverse-bytes";
}

static void destroy_comparator(void *state)
{
    delete static_cast<XlLevelComparatorCallbacks *>(state);
    ++comparators_destroyed;
}

static char *allocate_filter(size_t size)
{
#ifdef _WIN32
    // The matched Windows DLL imports UCRT's free. The fixture compiler's
    // default CRT is independent, so allocate the transferred buffer in UCRT.
    using Allocate = void *(*)(size_t);
    static const Allocate allocate = [] {
        HMODULE runtime = GetModuleHandleW(L"ucrtbase.dll");
        FARPROC address = runtime ? GetProcAddress(runtime, "malloc") : nullptr;
        if (!address) std::abort();
        Allocate result;
        static_assert(sizeof(result) == sizeof(address), "Windows function pointer size");
        std::memcpy(&result, &address, sizeof(result));
        return result;
    }();
    return static_cast<char *>(allocate(size));
#else
    return static_cast<char *>(std::malloc(size));
#endif
}

static char *create_filter(void *, const char *const *keys, const size_t *lengths,
                           int count, size_t *filter_size)
{
    ++filters_created;
    record_worker();
    if (count <= 0 || !keys || !lengths || (!keys[0] && lengths[0])) std::abort();
    char *filter = allocate_filter(1);
    if (!filter) std::abort();
    filter[0] = 'Y';
    *filter_size = 1;
    return filter;
}

static uint8_t key_may_match(void *, const char *, size_t, const char *filter, size_t filter_size)
{
    ++filters_checked;
    if (filter_size != 1 || filter[0] != 'Y') std::abort();
    return 1;
}

static const char *filter_name(void *)
{
    return "xlang.test.matches-everything";
}

static void destroy_filter(void *state)
{
    delete static_cast<XlLevelFilterCallbacks *>(state);
    ++filters_destroyed;
}

class CountingLogger final : public leveldb::Logger {
public:
    leveldb_logger_t handle{this};
    XlLevelLoggerProvider provider{};

    void Logv(const char *, std::va_list) override
    {
        ++log_calls;
        record_worker();
    }
};

static void destroy_logger(void *state)
{
    delete static_cast<CountingLogger *>(state);
    ++loggers_destroyed;
}

const XlLevelComparatorCallbacks *xl_leveldb_fixture_comparator()
{
    // Each construction transfers one distinct state to the bridge.
    auto *callbacks = new XlLevelComparatorCallbacks{};
    *callbacks = {callbacks, destroy_comparator, compare_reverse, comparator_name};
    return callbacks;
}

const XlLevelComparatorCallbacks *xl_leveldb_fixture_invalid_comparator()
{
    static const XlLevelComparatorCallbacks callbacks{};
    return &callbacks;
}

const XlLevelFilterCallbacks *xl_leveldb_fixture_filter()
{
    auto *callbacks = new XlLevelFilterCallbacks{};
    *callbacks = {callbacks, destroy_filter, create_filter, key_may_match, filter_name};
    return callbacks;
}

const XlLevelLoggerProvider *xl_leveldb_fixture_logger()
{
    auto *logger = new CountingLogger();
    logger->provider = {&logger->handle, logger, destroy_logger};
    return &logger->provider;
}

XlLevelProviderStats xl_leveldb_fixture_stats()
{
    return {comparisons.load(), filters_created.load(), filters_checked.load(), log_calls.load(),
            worker_calls.load(), comparators_destroyed.load(), filters_destroyed.load(),
            loggers_destroyed.load()};
}
