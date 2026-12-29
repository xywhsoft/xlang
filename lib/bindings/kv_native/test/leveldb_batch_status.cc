// Compile this fixture by itself against the pinned SDK, with the same
// C++ runtime as the SST bridge. A synthetic error iterator is deterministic.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>

static int check_entry(void *context, const char *key, size_t key_size, const char *value,
                       size_t value_size, int put)
{
    int& count = *static_cast<int *>(context);
    ++count;
    assert(put && key_size == 3 && !std::memcmp(key, "x\0y", 3));
    assert(value_size == 200 && value[199] == 'v');
    return 41;
}

static void check_batch_views()
{
    auto *batch = leveldb_writebatch_create();
    std::string line = std::string("#x\0y:", 5) + std::string(200, 'v') + "|z";
    const char *data = line.data();
    const size_t length = line.size();
    assert(!xl_leveldb_batch_put_views(batch, data, length, 1, 3, data, length, 5, 200));
    assert(!xl_leveldb_batch_delete_view(batch, data, length, 206, 1));
    line.assign(length, '?');
    WriteBatch expected;
    expected.Put(Slice("x\0y", 3), std::string(200, 'v'));
    expected.Delete("z");
    auto invalid = [&](void *failure) {
        assert(failure && xl_leveldb_status_code(failure) == invalid_argument);
        xl_leveldb_status_dispose(failure);
        assert(xl_leveldb_batch_size(batch) == expected.ApproximateSize());
    };
    invalid(xl_leveldb_batch_delete_view(batch, nullptr, 1, 0, 1));
    invalid(xl_leveldb_batch_delete_view(batch, "a", 1, SIZE_MAX, 1));
    invalid(xl_leveldb_batch_delete_view(batch, "a", 1, 1, SIZE_MAX));
    invalid(xl_leveldb_batch_put_views(batch, "", 0, 0, 0, "ab", 2, 1, 2));
    invalid(xl_leveldb_batch_put_views(nullptr, nullptr, 0, 0, 0, nullptr, 0, 0, 0));
    if (SIZE_MAX > UINT32_MAX) {
        const size_t too_long = static_cast<size_t>(UINT32_MAX) + 1;
        invalid(xl_leveldb_batch_put_views(batch, "a", 1, 0, 1, "b", too_long, 0, too_long));
    }
    int count = 0, result = 0;
    void *error = nullptr;
    xl_leveldb_batch_iterate(batch, check_entry, &count, &error, &result);
    assert(!error && result == 41 && count == 1);
    assert(!xl_leveldb_batch_put_views(batch, "", 0, 0, 0, nullptr, 0, 0, 0));
    assert(!xl_leveldb_batch_delete_view(batch, "ok", 2, 2, 0));
    assert(xl_leveldb_batch_size(batch) == expected.ApproximateSize() + 5);
    leveldb_writebatch_destroy(batch);
}

int main()
{
    check_batch_views();
    using leveldb::Slice;
    std::string payload(200, 'v');
    auto *original = leveldb_writebatch_create();
    auto *copy = leveldb_writebatch_create();
    leveldb_writebatch_put(original, "x\0y", 3, payload.data(), payload.size());
    leveldb_writebatch_delete(original, "z", 1);
    WriteBatch reference;
    reference.Put(Slice("x\0y", 3), payload);
    reference.Delete("z");
    assert(!xl_leveldb_batch_assign(copy, original));
    leveldb_writebatch_clear(original);
    leveldb_writebatch_destroy(original);
    assert(xl_leveldb_batch_size(copy) == reference.ApproximateSize());
    int count = 0, result = 0;
    void *error = nullptr;
    xl_leveldb_batch_iterate(copy, check_entry, &count, &error, &result);
    assert(!error);
    assert(count == 1 && result == 41);
    leveldb_writebatch_destroy(copy);

    for (int category = 1; category <= 5; ++category) {
        const leveldb::Status status = make_status(category, Slice("a\0b", 3), Slice("file"));
        leveldb_iterator_t iterator = {leveldb::NewErrorIterator(status)};
        assert(!leveldb_iter_valid(&iterator));
        void *failure = xl_leveldb_iterator_status(&iterator);
        delete iterator.rep;
        assert(xl_leveldb_status_code(failure) == category);
        void *data = nullptr;
        size_t length = 0;
        xl_leveldb_status_bytes(failure, &data, &length);
        xl_leveldb_status_dispose(failure);
        assert(data && std::string(static_cast<const char *>(data), length) == status.ToString());
        xl_leveldb_sst_free(data);
    }
    std::puts("leveldb native batch and five iterator status categories ok");
}
