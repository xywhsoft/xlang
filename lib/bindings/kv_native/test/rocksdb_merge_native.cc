// Compile separately with C++17 and the SDK selected for this platform.
#include "../include/rocksdb_merge_abi.h"
#include <cassert>
#include <cstdio>
#include <new>
#include <thread>

static bool reject_operator;
template<class... Args>
static rocksdb_mergeoperator_t *create_operator(Args... args) {
    if (reject_operator) throw std::bad_alloc();
    return rocksdb_mergeoperator_create(args...);
}
#define rocksdb_mergeoperator_create create_operator
#include "../native/rocksdb_merge.cc"
#undef rocksdb_mergeoperator_create

static void *reject_output(size_t) { return nullptr; }

static void check_callbacks() {
    Reference state = std::make_shared<MergeState>(Append, "|", 1);
    const char *values[] = {"a", "", "b\0c"};
    size_t sizes[] = {1, 0, 3};
    unsigned char ok = 1;
    size_t size = 10;
    char *failed = combine(*state, nullptr, 0, values, sizes, 3, &ok, &size, reject_output);
    assert(!ok && failed && !size);
    release_value(&state, failed, size);
    size_t lengths[] = {SIZE_MAX - 1, 2};
    failed = partial_merge(&state, "", 0, values, lengths, 2, &ok, &size);
    assert(!ok && failed && !size);
    release_value(&state, failed, size);
    failed = full_merge(&state, "", 0, nullptr, 1, values, sizes, 3, &ok, &size);
    assert(!ok && failed && !size && state->failures == 3);
    release_value(&state, failed, size);

    auto worker = [&]() {
        for (int i = 0; i < 100; ++i) {
            unsigned char valid;
            size_t n, m;
            char *joined = partial_merge(&state, "", 0, values, sizes, 3, &valid, &n);
            assert(valid && n == 6 && !std::memcmp(joined, "a||b\0c", 6));
            const char *one[] = {joined};
            char *complete = full_merge(&state, "", 0, "X", 1, one, &n, 1, &valid, &m);
            release_value(&state, joined, n);
            assert(valid && m == 8 && !std::memcmp(complete, "X|a||b\0c", 8));
            release_value(&state, complete, m);

            // Empty existing values still contribute a separator.
            complete = full_merge(&state, "", 0, "", 0, values, sizes, 1, &valid, &m);
            assert(valid && m == 2 && !std::memcmp(complete, "|a", 2));
            release_value(&state, complete, m);
        }
    };
    std::thread a(worker), b(worker), c(worker);
    worker();
    a.join();
    b.join();
    c.join();
    assert(state->full == 801 && state->partial == 401 && state->failures == 3);
}

int main() {
    assert(!xl_rocksdb_merge_new(-1, nullptr, 0));
    assert(!xl_rocksdb_merge_new(Append, nullptr, 1));
    reject_operator = true;
    assert(!xl_rocksdb_merge_new(Append, nullptr, 0));
    reject_operator = false;
    auto *owner = static_cast<MergeOwner *>(xl_rocksdb_merge_new(Latest, nullptr, 0));
    assert(owner);
    std::weak_ptr<MergeState> held = owner->state;
    xl_rocksdb_merge_close(owner);
    assert(held.expired());

    char separator[] = {'x', '\0', 'z'};
    owner = static_cast<MergeOwner *>(xl_rocksdb_merge_new(Append, separator, sizeof(separator)));
    assert(owner);
    held = owner->state;
    separator[0] = 'y';
    assert(owner->state->separator == std::string("x\0z", 3));
    auto *settings = rocksdb_options_create();
    assert(!xl_rocksdb_merge_attach(owner, nullptr));
    assert(xl_rocksdb_merge_attach(owner, settings));
    auto *copy = rocksdb_options_create_copy(settings);
    assert(copy && held.use_count() == 2);
    reject_operator = true;
    assert(!xl_rocksdb_merge_attach(owner, settings) && held.use_count() == 2);
    reject_operator = false;
    {
#ifdef _WIN32
        auto *config = rocksdb_compaction_service_options_override_create();
#else
        ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride override_options;
        auto *config = &override_options;
#endif
#ifdef _WIN32
        assert(config);
#endif
        assert(xl_rocksdb_merge_worker(owner, nullptr) <= 0);
        assert(xl_rocksdb_merge_worker(nullptr, config) <= 0);
        reject_operator = true;
        assert(!xl_rocksdb_merge_worker(owner, config) && held.use_count() == 2);
        reject_operator = false;
        assert(xl_rocksdb_merge_worker(owner, config) == 1 && held.use_count() == 3);
        assert(xl_rocksdb_merge_worker(owner, config) == 1 && held.use_count() == 3);
#ifdef _WIN32
        rocksdb_compaction_service_options_override_destroy(config);
#endif
    }
    assert(held.use_count() == 2);
    assert(xl_rocksdb_merge_attach(owner, settings) && held.use_count() == 3);
    xl_rocksdb_merge_close(owner);
    rocksdb_options_destroy(settings);
    assert(held.use_count() == 1);
    rocksdb_options_destroy(copy);
    assert(held.expired());
    check_callbacks();
    puts("RocksDB merge callback ownership and concurrency ok");
}
