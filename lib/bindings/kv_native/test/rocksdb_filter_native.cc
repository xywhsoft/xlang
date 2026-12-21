// Compile only in the standalone harness, with the matched RocksDB SDK.
#include "../include/rocksdb_filter_abi.h"
#include <cassert>
#include <cstdio>
#include <new>
#include <thread>

static bool reject_job, reject_factory;
template<class... Args>
static rocksdb_compactionfilter_t *create_job(Args... args) {
    if (reject_job) throw std::bad_alloc();
    return rocksdb_compactionfilter_create(args...);
}
template<class... Args>
static rocksdb_compactionfilterfactory_t *create_factory(Args... args) {
    if (reject_factory) throw std::bad_alloc();
    return rocksdb_compactionfilterfactory_create(args...);
}
#define rocksdb_compactionfilter_create create_job
#define rocksdb_compactionfilterfactory_create create_factory
#include "../native/rocksdb_filter.cc"
#undef rocksdb_compactionfilterfactory_create
#undef rocksdb_compactionfilter_create

int main() {
    void *raw = nullptr;
    auto *shared = static_cast<Ref *>(xl_rocksdb_filter_new(0, 0));
    assert(shared && xl_rocksdb_filter_share(shared, &raw) < 0 && !raw);
    assert(xl_rocksdb_filter_rule(shared, Remove, 0, "old", 3, 0, nullptr, 0, nullptr, 0) == 1);
    reject_job = true;
    assert(!xl_rocksdb_filter_share(shared, &raw) && !raw && !(*shared)->attached);
    reject_job = false;
    assert(xl_rocksdb_filter_share(shared, &raw) == 1 && raw && (*shared)->attached);
    assert((*shared)->created == 1 && (*shared)->failures == 1);
    std::weak_ptr<Policy> shared_policy = *shared;
    auto *target = rocksdb_options_create();
    assert(target && xl_rocksdb_shared_options(raw, target) == 1);
    xl_rocksdb_filter_close(shared);
    rocksdb_options_destroy(target);
    assert(shared_policy.use_count() == 1);
    rocksdb_compactionfilter_destroy(static_cast<rocksdb_compactionfilter_t *>(raw));
    assert(shared_policy.expired());

    auto *handle = static_cast<Ref *>(xl_rocksdb_filter_new(1, 1));
    auto *options = rocksdb_options_create();
    assert(handle && options);
    std::weak_ptr<Policy> saved = *handle;
    assert(xl_rocksdb_filter_attach(handle, options) < 0);
    assert(xl_rocksdb_filter_rule(handle, Remove, 0, nullptr, 1, 0, nullptr, 0, nullptr, 0) < 0);
    char value[] = "h\0i";
    assert(xl_rocksdb_filter_rule(handle, Replace, 0, "k", 1, 1, nullptr, 0, value, 3) == 1);
    value[0] = 'x';
    reject_factory = true;
    assert(!xl_rocksdb_filter_attach(handle, options) && saved.use_count() == 1);
    reject_factory = false;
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
        assert(xl_rocksdb_filter_worker(handle, nullptr) <= 0);
        assert(xl_rocksdb_filter_worker(nullptr, config) <= 0);
        reject_factory = true;
        assert(!xl_rocksdb_filter_worker(handle, config) && saved.use_count() == 1);
        reject_factory = false;
        assert(xl_rocksdb_filter_worker(handle, config) == 1 && saved.use_count() == 2);
        assert(xl_rocksdb_filter_worker(handle, config) == 1 && saved.use_count() == 2);
#ifdef _WIN32
        rocksdb_compaction_service_options_override_destroy(config);
#endif
    }
    assert(saved.use_count() == 1);
    assert(xl_rocksdb_filter_attach(handle, options) == 1 && saved.use_count() == 2);
    auto *copy = rocksdb_options_create_copy(options);
    assert(copy && xl_rocksdb_filter_attach(nullptr, options) == 1);
    rocksdb_options_destroy(options);
    assert(!new_job(*handle, false, true) && !new_job(*handle, true, false));
    reject_job = true;
    assert(!new_job(*handle, true, true) && saved.use_count() == 2);
    reject_job = false;
    auto *job = new_job(*handle, true, true);
    assert(job && saved.use_count() == 3);
    assert((*handle)->created == 1 && (*handle)->failures == 1 && (*handle)->skipped == 2);
    xl_rocksdb_filter_close(handle);
    rocksdb_options_destroy(copy);
    assert(saved.use_count() == 1);
    auto replay = [&saved] {
        auto state = saved.lock();
        for (int i = 0; i < 1024; ++i) {
            char *out = nullptr;
            size_t length = 0;
            unsigned char changed = 0;
            assert(!decide(&state, 0, "key", 3, nullptr, 0, &out, &length, &changed));
            assert(changed && length == 3 && !std::memcmp(out, "h\0i", 3));
            assert(!decide(&state, 0, "key", 3, "x", 1, &out, &length, &changed));
            assert(!changed && !length && !out);
        }
    };
    std::thread worker(replay);
    replay();
    worker.join();
    assert(saved.lock()->checked == 4096 && saved.lock()->replaced == 2048);
    rocksdb_compactionfilter_destroy(job);
    assert(saved.expired());
    std::puts("RocksDB filter allocation, ownership and concurrent decisions ok");
}
