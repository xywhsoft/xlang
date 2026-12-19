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

int main()
{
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
