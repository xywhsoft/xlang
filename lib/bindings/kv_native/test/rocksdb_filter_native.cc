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

static void check_levels() {
    auto *handle = static_cast<Ref *>(xl_rocksdb_filter_new(0, 0));
    assert(handle);
    assert(xl_rocksdb_filter_rule_level(handle, Remove, 0, "k", 1, 0, nullptr, 0, nullptr, 0, -2) < 0);
    assert(xl_rocksdb_filter_rule_level(handle, Keep, 1, "keep", 4, 0, nullptr, 0, nullptr, 0, 0) == 1);
    assert(xl_rocksdb_filter_rule_level(handle, Replace, 0, "k", 1, 1, "", 0, "a\0b", 3, 2) == 1);
    assert(xl_rocksdb_filter_rule_level(handle, Remove, 0, "k", 1, 0, nullptr, 0, nullptr, 0, 0) == 1);
    assert(xl_rocksdb_filter_rule(handle, Replace, 0, "k", 1, 0, nullptr, 0, "all", 3) == 1);
    void *raw = nullptr;
    assert(xl_rocksdb_filter_share(handle, &raw) == 1);
    assert(xl_rocksdb_filter_rule_level(handle, Keep, 1, "k", 1, 0, nullptr, 0, nullptr, 0, 2) < 0);
    for (int level : {-1, 0, 1, 2, 3, 2147483647}) {
        for (const char *key : {"keep", "key"}) {
            for (size_t n : {0u, 1u}) {
                char *out = nullptr;
                size_t length = 42;
                unsigned char changed = 1;
                bool drop = decide(handle, level, key, std::strlen(key), "v", n, &out, &length, &changed);
                assert(drop == (level == 0 && !std::strcmp(key, "key")));
                if (level == 0) assert(!changed && !length && !out);
                else {
                    assert(changed && length == 3 && out);
                    assert(!std::memcmp(out, level == 2 && !n ? "a\0b" : "all", 3));
                }
            }
        }
    }
    assert((*handle)->checked == 24 && (*handle)->removed == 2 && (*handle)->replaced == 20);
    rocksdb_compactionfilter_destroy(static_cast<rocksdb_compactionfilter_t *>(raw));
    xl_rocksdb_filter_close(handle);
}

static void check_pending_factories() {
    auto *handle = static_cast<Ref *>(xl_rocksdb_filter_new(1, 0));
    assert(handle);
    std::weak_ptr<Policy> saved = *handle;
    void *pending = handle;
    assert(xl_rocksdb_factory_prepare(handle, &pending) < 0 && !pending);
    assert(xl_rocksdb_factory_prepare(nullptr, &pending) < 0 && !pending);
    assert(xl_rocksdb_factory_prepare(handle, nullptr) < 0);
    assert(xl_rocksdb_filter_rule(handle, Remove, 1, "k", 1, 0, nullptr, 0, nullptr, 0) == 1);
    reject_factory = true;
    assert(!xl_rocksdb_factory_prepare(handle, &pending) && !pending);
    assert(saved.use_count() == 1 && !(*handle)->attached);
    reject_factory = false;
    for (int i = 0; i < 64; ++i) {
        assert(xl_rocksdb_factory_prepare(handle, &pending) == 1 && pending);
        assert(saved.use_count() == 2 && (*handle)->attached);
        xl_rocksdb_factory_close(pending);
        assert(saved.use_count() == 1);
    }
    xl_rocksdb_factory_close(nullptr);
    assert(xl_rocksdb_factory_prepare(handle, &pending) == 1);
    assert(xl_rocksdb_factory_options(pending, nullptr) < 0 && saved.use_count() == 1);
    assert(xl_rocksdb_factory_prepare(handle, &pending) == 1);
    assert(xl_rocksdb_factory_worker(pending, nullptr) < 0 && saved.use_count() == 1);

    auto *target = rocksdb_options_create();
    assert(target && xl_rocksdb_factory_options(nullptr, target) < 0);
    assert(xl_rocksdb_factory_prepare(handle, &pending) == 1);
    assert(xl_rocksdb_factory_options(pending, target) == 1 && saved.use_count() == 2);
    auto *copy = rocksdb_options_create_copy(target);
    assert(copy);
    assert(xl_rocksdb_factory_prepare(handle, &pending) == 1);
    assert(xl_rocksdb_factory_options(pending, target) == 1 && saved.use_count() == 3);
    rocksdb_options_destroy(target);
    assert(saved.use_count() == 2);
    assert(xl_rocksdb_factory_prepare(handle, &pending) == 1);
    xl_rocksdb_filter_close(handle);
    rocksdb_options_destroy(copy);
    assert(saved.use_count() == 1);
    xl_rocksdb_factory_close(pending);
    assert(saved.expired());
}

int main() {
    check_pending_factories();
    check_levels();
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
        void *pending = nullptr;
        assert(xl_rocksdb_factory_prepare(handle, &pending) == 1 && pending);
        xl_rocksdb_factory_close(pending);
        assert(xl_rocksdb_filter_worker(handle, nullptr) <= 0);
        assert(xl_rocksdb_filter_worker(nullptr, config) <= 0);
        reject_factory = true;
        assert(!xl_rocksdb_filter_worker(handle, config) && saved.use_count() == 1);
        reject_factory = false;
        assert(xl_rocksdb_factory_prepare(handle, &pending) == 1);
        assert(xl_rocksdb_factory_worker(pending, config) == 1 && saved.use_count() == 2);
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
