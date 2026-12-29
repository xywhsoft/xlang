// Build this fixture against the same runtime as the bundled LevelDB.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>

struct RetireProbe {
    mutable int held = 0;
    int calls = 0;
    bool accept = true;
    void *cache = nullptr;
};

static bool acquire(const void *ptr)
{
    auto *probe = static_cast<const RetireProbe *>(ptr);
    if (!probe->accept) return false;
    ++probe->held;
    return true;
}

static bool relinquish(const void *ptr)
{
    auto *probe = static_cast<const RetireProbe *>(ptr);
    assert(probe->held > 0);
    --probe->held;
    return true;
}

static void on_delete(const char *key, size_t k, const char *value, size_t v, void *context)
{
    auto *probe = static_cast<RetireProbe *>(context);
    assert(probe->held && k == v && !std::memcmp(key, value, k));
    ++probe->calls;
    if (probe->cache) {
        // TotalCharge takes every shard mutex, so delivery under a shard lock would deadlock.
        (void)xl_leveldb_lru_charge(probe->cache);
    }
}

static void release_ref(const leveldb::Slice&, void *data)
{
    ++*static_cast<int *>(data);
}

static void compare_with_sdk(size_t capacity)
{
    RetireProbe probe;
    XlLevelCleanupOwner owner{{&probe, nullptr}, acquire, relinquish};
    int deletes = 0;
    std::unique_ptr<leveldb::Cache> sdk(leveldb::NewLRUCache(capacity));
    probe.cache = xl_leveldb_lru_create(capacity);
    assert(probe.cache && sdk->NewId() == xl_leveldb_lru_new_id(probe.cache));
    for (unsigned n = 0; n < 256; ++n) {
        const std::string key = std::string("a\0", 2) + std::to_string(n % 79);
        const size_t charge = n % 9;
        auto *direct = sdk->Insert(key, &deletes, charge, release_ref);
        void *pin = xl_leveldb_lru_pin();
        assert(!xl_leveldb_lru_insert(probe.cache, pin, key.data(), key.size(), key.data(),
                                       key.size(), charge, on_delete, &probe, &owner));
        if (n % 7 == 0) {
            sdk->Erase(key);
            xl_leveldb_lru_erase(probe.cache, key.data(), key.size());
        }
        sdk->Release(direct);
        xl_leveldb_lru_release(pin);
        direct = sdk->Lookup(key);
        pin = xl_leveldb_lru_pin();
        assert(xl_leveldb_lru_lookup(probe.cache, pin, key.data(), key.size()) == int(direct != nullptr));
        if (direct) {
            assert(sdk->Value(direct) == &deletes);
            sdk->Release(direct);
            void *data = nullptr;
            size_t length = 0;
            xl_leveldb_lru_value(pin, &data, &length);
            assert(data && std::string(static_cast<char *>(data), length) == key);
            xl_leveldb_sst_free(data);
        }
        xl_leveldb_lru_release(pin);
        assert(sdk->TotalCharge() == xl_leveldb_lru_charge(probe.cache));
        assert(deletes == probe.calls && (int)n + 1 == probe.held + probe.calls);
    }
    sdk->Prune();
    xl_leveldb_lru_prune(probe.cache);
    assert(sdk->TotalCharge() == xl_leveldb_lru_charge(probe.cache));
    assert(!probe.held && probe.calls == 256 && deletes == 256);
    probe.accept = false;
    void *pin = xl_leveldb_lru_pin();
    void *error = xl_leveldb_lru_insert(probe.cache, pin, "", 0, "", 0, 1, on_delete, &probe, &owner);
    assert(xl_leveldb_status_code(error) == invalid_argument);
    xl_leveldb_status_dispose(error);
    assert(!probe.held && probe.calls == 256 && !xl_leveldb_lru_lookup(probe.cache, pin, "", 0));
    probe.accept = true;
    assert(!xl_leveldb_lru_insert(probe.cache, pin, "", 0, "", 0, 1, on_delete, &probe, &owner));
    xl_leveldb_lru_close(probe.cache);
    probe.cache = nullptr;
    assert(probe.held == 1);
    xl_leveldb_lru_release(pin);
    assert(!probe.held && probe.calls == 257);
}

static void test_cache_views()
{
    RetireProbe probe;
    XlLevelCleanupOwner owner{{&probe, nullptr}, acquire, relinquish};
    probe.cache = xl_leveldb_lru_create(4096);
    void *pin = xl_leveldb_lru_pin();
    void *hit = xl_leveldb_lru_pin();
    assert(probe.cache && pin && hit);
    char record[] = "#a\0b:a\0b!";
    const size_t len = sizeof(record) - 1;
    auto insert = [&](size_t start, size_t count, size_t offset, size_t n) {
        return xl_leveldb_lru_insert_views(probe.cache, pin, record, len, start, count,
            record, len, offset, n, 6, on_delete, &probe, &owner);
    };
    for (auto *error : {insert(SIZE_MAX, 2, 5, 3), insert(1, SIZE_MAX, 5, 3),
                        insert(1, 3, len, 1), insert(1, 3, 5, SIZE_MAX)}) {
        assert(xl_leveldb_status_code(error) == invalid_argument);
        xl_leveldb_status_dispose(error);
    }
    assert(probe.held == 0 && !probe.calls && xl_leveldb_lru_charge(probe.cache) == 0);
    assert(!insert(1, 3, 5, 3));
    assert(probe.held == 1 && xl_leveldb_lru_charge(probe.cache) == 6);
    std::memset(record, '!', len);
    assert(xl_leveldb_lru_lookup_view(probe.cache, hit, nullptr, 5, 0, 3) == -1);
    assert(xl_leveldb_lru_lookup_view(probe.cache, hit, "a\0b", 3, 1, SIZE_MAX) == -1);
    assert(xl_leveldb_lru_erase_view(probe.cache, "a\0b", 3, 0, 4) == -1);
    assert(xl_leveldb_lru_lookup_view(probe.cache, hit, "@a\0b", 4, 1, 3) == 1);
    assert(xl_leveldb_lru_lookup_view(probe.cache, hit, "a\0b", 3, 0, 3) == -1);
    assert(xl_leveldb_lru_erase_view(probe.cache, "!a\0b?", 5, 1, 3) == 0);
    assert(!xl_leveldb_lru_charge(probe.cache));
    xl_leveldb_lru_release(pin);
    xl_leveldb_lru_close(probe.cache);
    probe.cache = nullptr;
    assert(probe.held == 1 && !probe.calls);
    void *data = nullptr;
    size_t length = 0;
    xl_leveldb_lru_value(hit, &data, &length);
    assert(data && length == 3 && !std::memcmp(data, "a\0b", 3));
    xl_leveldb_sst_free(data);
    xl_leveldb_lru_release(hit);
    assert(!probe.held && probe.calls == 1);
}

// Simulate both kinds of random reads without depending on mmap support.
class BorrowedFile final : public leveldb::RandomAccessFile {
    int *destroyed;
public:
    explicit BorrowedFile(int *count) : destroyed(count) {}
    ~BorrowedFile() override { ++*destroyed; }

    Status Read(uint64_t offset, size_t size, Slice *out, char *scratch) const override
    {
        if (offset == 0) *out = Slice("a\0b", 3);
        else if (offset == 1) {
            assert(size >= 2);
            std::memcpy(scratch, "OK", 2);
            *out = Slice(scratch, 2);
        } else if (offset == 2) return Status::IOError("read failed");
        else *out = Slice();
        return Status::OK();
    }
};

static void test_buffered_cache()
{
    int destroyed = 0;
    {
        BufferedRandomFile file(new BorrowedFile(&destroyed));
        char scratch[4]{};
        Slice view;
        assert(file.Read(0, 4, &view, scratch).ok());
        assert(view.data() == scratch && view == Slice("a\0b", 3));
        assert(file.Read(1, 4, &view, scratch).ok());
        assert(view.data() == scratch && view == Slice("OK"));
        assert(file.Read(0, 1, &view, scratch).IsCorruption() && view.empty());
        assert(file.Read(2, 4, &view, scratch).IsIOError() && view.empty());
        assert(file.Read(3, 0, &view, nullptr).ok() && view.empty());
    }
    assert(destroyed == 1);

    std::unique_ptr<leveldb::Cache> raw(leveldb::NewLRUCache(65536));
    ObservedBlockCache calls(raw.get());
    int removed = 0;
    auto cleanup = [](const Slice &, void *value) { ++*static_cast<int *>(value); };
    Slice key("B\0", 2);
    assert(calls.NewId() != raw->NewId());
    assert(!calls.Lookup(key));
    auto *pin = calls.Insert(key, &removed, 17, cleanup);
    auto *other = calls.Lookup(key);
    assert(other && calls.Value(other) == &removed);
    calls.Erase(key);
    calls.Prune();
    assert(!calls.Lookup(key) && removed == 0);
    calls.Release(other);
    assert(removed == 0);
    calls.Release(pin);
    assert(removed == 1);
    XlLevelBlockCacheActivity counts{};
    calls.snapshot(counts);
    assert(counts.hits == 1 && counts.misses == 2 && counts.insertions == 1);
    assert(counts.prunes == 1 && counts.erases == 1 && counts.releases == 2);
    assert(counts.charge == 0 && counts.ids == 1);
}

int main()
{
    test_cache_views();
    test_buffered_cache();
    assert(!xl_leveldb_lru_create(SIZE_MAX));
    for (size_t capacity : {0, 1, 128, 65536}) compare_with_sdk(capacity);
    std::puts("leveldb native LRU differential and deleter ownership ok");
}
