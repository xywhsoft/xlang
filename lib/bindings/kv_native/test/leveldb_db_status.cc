// Direct C++ reference for errors that a normal database cannot trigger on demand.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>

namespace {
class Probe final : public leveldb::DB {
public:
    Status Put(const WriteOptions& options, const Slice& key, const Slice& value) override
    {
        assert(options.sync && key == Slice("k\0", 2) && value.empty());
        return Status::IOError(Slice("put\0log", 7));
    }
    Status Delete(const WriteOptions& options, const Slice& key) override
    {
        assert(options.sync && key == Slice("k\0", 2));
        return Status::InvalidArgument(Slice("bad\0key", 7));
    }
    Status Write(const WriteOptions& options, WriteBatch *batch) override
    {
        assert(options.sync && batch);
        return Status::NotSupported(Slice("no\0batch", 8));
    }
    Status Get(const ReadOptions& options, const Slice& key, std::string *value) override
    {
        assert(options.verify_checksums && !options.fill_cache);
        value->assign("stale data");
        if (key == "bad") return Status::Corruption(Slice("key\0block", 9));
        if (key == "missing") return Status::NotFound("gone");
        if (key == "oom") throw std::bad_alloc();
        if (key == "exception") throw 42;
        if (key.empty()) value->clear();
        else value->assign(key.data(), key.size());
        return Status::OK();
    }
    Iterator *NewIterator(const ReadOptions&) override { return nullptr; }
    const leveldb::Snapshot *GetSnapshot() override { return nullptr; }
    void ReleaseSnapshot(const leveldb::Snapshot *) override {}
    bool GetProperty(const Slice&, std::string *) override { return false; }
    void GetApproximateSizes(const leveldb::Range *, int, uint64_t *) override {}
    void CompactRange(const Slice *, const Slice *) override {}
};

void check(void *failure, int category, const Status& expected)
{
    assert(xl_leveldb_status_code(failure) == category);
    size_t length = 0;
    void *data = nullptr;
    xl_leveldb_status_bytes(failure, &data, &length);
    xl_leveldb_status_dispose(failure);
    assert(data && std::string(static_cast<char *>(data), length) == expected.ToString());
    std::free(data);
}
}

static void check_open_and_repair()
{
    std::unique_ptr<leveldb::Env> memory(leveldb::NewMemEnv(leveldb::Env::Default()));
    leveldb_options_t options{};
    options.rep.env = memory.get();
    const char *path = "/private-probe";
    leveldb_t *handle = nullptr;
    XlLevelOpenTarget slot{&handle, nullptr};
    leveldb::DB *reference = nullptr;
    auto missing = leveldb::DB::Open(options.rep, path, &reference);
    assert(missing.IsInvalidArgument() && !reference);
    check(xl_leveldb_cpp_open(path, &options, &slot), invalid_argument, missing);
    assert(!handle && !slot.release);
    auto repair = leveldb::RepairDB(path, options.rep);
    assert(!repair.ok());
    check(xl_leveldb_cpp_repair(path, &options), classify(repair), repair);

    options.rep.create_if_missing = true;
    assert(!xl_leveldb_cpp_open(path, &options, &slot));
    assert(handle && slot.release);
    auto *first = handle;
    check(xl_leveldb_cpp_open(path, &options, &slot), invalid_argument,
          Status::InvalidArgument("Invalid LevelDB open target"));
    assert(handle == first);
    assert(handle->rep->Put(WriteOptions(), "item", "one").ok());
    slot.release(handle);
    handle = nullptr;
    slot.release = nullptr;

    options.rep.error_if_exists = true;
    auto exists = leveldb::DB::Open(options.rep, path, &reference);
    assert(exists.IsInvalidArgument() && !reference);
    check(xl_leveldb_cpp_open(path, &options, &slot), invalid_argument, exists);
    assert(!handle && !slot.release);
    options.rep.error_if_exists = false;
    options.rep.create_if_missing = false;
    assert(!xl_leveldb_cpp_repair(path, &options));
    assert(leveldb::DB::Open(options.rep, path, &reference).ok());
    std::string value;
    assert(reference->Get(ReadOptions(), "item", &value).ok() && value == "one");
    delete reference;
    assert(!xl_leveldb_cpp_destroy(path, &options));
    check(xl_leveldb_cpp_open(path, &options, &slot), invalid_argument, missing);
    assert(!handle && !slot.release);
}

static void check_database_views()
{
    Probe probe;
    leveldb_t db{&probe};
    leveldb_writeoptions_t writes;
    leveldb_readoptions_t reads;
    writes.rep.sync = true;
    reads.rep.verify_checksums = true;
    reads.rep.fill_cache = false;
    char row[] = "!k\0-a\0b-bad-missing-oom-exception";
    const size_t size = sizeof(row) - 1;
    void *data = nullptr, *error = nullptr;
    size_t length = 0;
    xl_leveldb_cpp_get_view(&db, &reads, row, size, 4, 3, &data, &length, &error);
    row[4] = 'X';
    assert(!error && data && length == 3 && !std::memcmp(data, "a\0b", 3));
    xl_leveldb_sst_free(data);
    xl_leveldb_cpp_get_view(&db, &reads, row, size, size, 0, &data, &length, &error);
    assert(!error && data && length == 0);
    xl_leveldb_sst_free(data);

    check(xl_leveldb_cpp_put_views(&db, &writes, row, size, 1, 2, row, size, size, 0),
          io_error, Status::IOError(Slice("put\0log", 7)));
    check(xl_leveldb_cpp_remove_view(&db, &writes, row, size, 1, 2),
          invalid_argument, Status::InvalidArgument(Slice("bad\0key", 7)));
    auto get_error = [&](size_t start, size_t n, int code) {
        data = &probe;
        length = size;
        xl_leveldb_cpp_get_view(&db, &reads, row, size, start, n, &data, &length, &error);
        assert(!data && length == 0 && error && xl_leveldb_status_code(error) == code);
        xl_leveldb_status_dispose(error);
    };
    get_error(8, 3, corruption);
    get_error(12, 7, not_found);
    get_error(20, 3, no_memory);
    get_error(24, 9, native_failure);
    get_error(size, 1, invalid_argument);
    get_error(SIZE_MAX, 1, invalid_argument);
    get_error(1, SIZE_MAX, invalid_argument);
    const auto invalid = Status::InvalidArgument("Invalid LevelDB database field");
    check(xl_leveldb_cpp_put_views(&db, &writes, row, size, 1, 2, row, size, size, 1),
          invalid_argument, invalid);
    check(xl_leveldb_cpp_put_views(&db, &writes, nullptr, 1, 0, 1, row, size, size, 0),
          invalid_argument, invalid);
    check(xl_leveldb_cpp_remove_view(&db, &writes, row, size, 0, SIZE_MAX),
          invalid_argument, invalid);
    check(xl_leveldb_cpp_remove_view(&db, &writes, row, SIZE_MAX, 0, SIZE_MAX),
          invalid_argument, invalid);
}

int main()
{
    check_database_views();
    check_open_and_repair();
    void *failures[5];
    {
        Probe probe;
        leveldb_t db{&probe};
        leveldb_writeoptions_t writes;
        leveldb_readoptions_t reads;
        leveldb_writebatch_t batch;
        writes.rep.sync = true;
        reads.rep.verify_checksums = true;
        reads.rep.fill_cache = false;
        failures[0] = xl_leveldb_cpp_put(&db, &writes, "k\0", 2, nullptr, 0);
        failures[1] = xl_leveldb_cpp_remove(&db, &writes, "k\0", 2);
        failures[2] = xl_leveldb_cpp_write(&db, &writes, &batch);
        void *data = &probe;
        size_t length = 42;
        xl_leveldb_cpp_get(&db, &reads, "bad", 3, &data, &length, &failures[3]);
        assert(!data && !length);
        xl_leveldb_cpp_get(&db, &reads, "missing", 7, &data, &length, &failures[4]);
        assert(!data && !length);
        void *error = nullptr;
        xl_leveldb_cpp_get(&db, &reads, "oom", 3, &data, &length, &error);
        assert(!data && !length && xl_leveldb_status_code(error) == no_memory);
        xl_leveldb_status_dispose(error);
        xl_leveldb_cpp_get(&db, &reads, "exception", 9, &data, &length, &error);
        assert(!data && !length && xl_leveldb_status_code(error) == native_failure);
        xl_leveldb_status_dispose(error);
        xl_leveldb_cpp_get(&db, &reads, nullptr, 0, &data, &length, &error);
        assert(!error && data && length == 0);
        std::free(data);
        xl_leveldb_cpp_get(&db, &reads, "a\0b", 3, &data, &length, &error);
        assert(!error && length == 3 && !std::memcmp(data, "a\0b", 3));
        std::free(data);
    }
    check(failures[0], io_error, Status::IOError(Slice("put\0log", 7)));
    check(failures[1], invalid_argument, Status::InvalidArgument(Slice("bad\0key", 7)));
    check(failures[2], not_supported, Status::NotSupported(Slice("no\0batch", 8)));
    check(failures[3], corruption, Status::Corruption(Slice("key\0block", 9)));
    check(failures[4], not_found, Status::NotFound("gone"));
    std::puts("LevelDB database, open, repair, destroy status and output ownership ok");
}
