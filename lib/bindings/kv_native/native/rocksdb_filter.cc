// RocksDB calls both factories and filters on its own threads. Never enter
// the xlang runtime there. Attached rules are immutable, including output bytes.
#include "../include/rocksdb_filter_abi.h"
#include "rocksdb_worker_options.h"
#include <atomic>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
enum Action { Keep = 0, Remove = 1, Replace = 2 };
struct Rule {
    int action, level;
    bool exact, conditional;
    std::string key, value, replacement;
};

struct Policy {
    const bool manual_only, full_only;
    bool attached = false;
    std::vector<Rule> rules;
    std::atomic<uint64_t> created{0}, skipped{0}, failures{0}, checked{0}, removed{0}, replaced{0};

    Policy(int manual, int full) : manual_only(manual != 0), full_only(full != 0) {}
};

// One independent reference for each application handle, factory and job.
// Destroying the application handle does not cancel an installed policy.
using Ref = std::shared_ptr<Policy>;
void release(void *handle) { delete static_cast<Ref *>(handle); }
const char *factory_name(void *) { return "xlang.CompactionFilterFactory"; }
const char *filter_name(void *) { return "xlang.CompactionFilter"; }

bool matches(const std::string& pattern, const char *data, size_t size, bool exact) {
    if (size < pattern.size() || (exact && size != pattern.size())) return false;
    return pattern.empty() || !std::memcmp(pattern.data(), data, pattern.size());
}

unsigned char decide(void *handle, int level, const char *key, size_t key_size,
                     const char *value, size_t value_size, char **output, size_t *length,
                     unsigned char *changed) {
    Policy& policy = **static_cast<Ref *>(handle);
    *changed = 0;
    *length = 0;
    *output = nullptr;
    ++policy.checked;
    for (const Rule& rule : policy.rules) {
        if (rule.level >= 0 && rule.level != level) continue;
        if (!matches(rule.key, key, key_size, rule.exact)) continue;
        if (rule.conditional && !matches(rule.value, value, value_size, true)) continue;
        if (rule.action == Remove) {
            ++policy.removed;
            return 1;
        }
        if (rule.action == Replace) {
            // Both pinned db/c.cc implementations copy via std::string::assign
            // immediately after this callback and never free the pointer.
            *output = const_cast<char *>(rule.replacement.c_str());
            *length = rule.replacement.size();
            *changed = 1;
            ++policy.replaced;
        }
        break;
    }
    return 0;
}

rocksdb_compactionfilter_t *new_job(const Ref& ref, bool manual, bool full) {
    if ((ref->manual_only && !manual) || (ref->full_only && !full)) {
        ++ref->skipped;
        return nullptr;
    }
    try {
        auto job = std::make_unique<Ref>(ref);
        auto *filter = rocksdb_compactionfilter_create(job.get(), release, decide, filter_name);
        if (!filter) throw std::bad_alloc();
        job.release();
        rocksdb_compactionfilter_set_ignore_snapshots(filter, 1);
        ++ref->created;
        return filter;
    } catch (...) {
        // The C API cannot return an error for a job. Retain the records and
        // report the missed filter separately from a deliberate policy skip.
        ++ref->failures;
        return nullptr;
    }
}

rocksdb_compactionfilter_t *make_filter(void *handle, rocksdb_compactionfiltercontext_t *context) {
    return new_job(*static_cast<Ref *>(handle),
                   rocksdb_compactionfiltercontext_is_manual_compaction(context) != 0,
                   rocksdb_compactionfiltercontext_is_full_compaction(context) != 0);
}
} // namespace

void *xl_rocksdb_filter_new(int manual, int full) {
    try {
        return new Ref(std::make_shared<Policy>(manual, full));
    } catch (...) { return nullptr; }
}

void xl_rocksdb_filter_close(void *handle) { release(handle); }

int xl_rocksdb_filter_rule(void *handle, int action, int exact,
                           const void *key, size_t key_size, int conditional,
                           const void *value, size_t value_size,
                           const void *replacement, size_t replacement_size) {
    return xl_rocksdb_filter_rule_level(handle, action, exact, key, key_size, conditional,
                                        value, value_size, replacement, replacement_size, -1);
}

int xl_rocksdb_filter_rule_level(void *handle, int action, int exact,
                                 const void *key, size_t key_size, int conditional,
                                 const void *value, size_t value_size,
                                 const void *replacement, size_t replacement_size, int level) {
    if (!handle || level < -1 || action < Keep || action > Replace || (key_size && !key) ||
        (value_size && (!conditional || !value)) ||
        (replacement_size && (action != Replace || !replacement))) return -1;
    Policy& policy = **static_cast<Ref *>(handle);
    if (policy.attached) return -1;
    try {
        Rule rule{action, level, exact != 0, conditional != 0, {}, {}, {}};
        if (key_size) rule.key.assign(static_cast<const char *>(key), key_size);
        if (value_size) rule.value.assign(static_cast<const char *>(value), value_size);
        if (replacement_size) rule.replacement.assign(static_cast<const char *>(replacement), replacement_size);
        policy.rules.push_back(std::move(rule));
        return 1;
    } catch (...) { return 0; }
}

namespace {
using Factory = rocksdb_compactionfilterfactory_t;
struct FactoryDeleter {
    void operator()(Factory *factory) const { rocksdb_compactionfilterfactory_destroy(factory); }
};
using PendingFactory = std::unique_ptr<Factory, FactoryDeleter>;

PendingFactory prepare_factory(const Ref& ref) {
    auto state = std::make_unique<Ref>(ref);
    PendingFactory factory(rocksdb_compactionfilterfactory_create(
        state.get(), release, make_filter, factory_name));
    if (factory) state.release();
    return factory;
}

// Both pinned setters construct a shared_ptr from the supplied pointer.
// Ownership passes at entry, even if allocating its control block fails.
void install_options(rocksdb_options_t *options, PendingFactory factory) {
    rocksdb_options_set_compaction_filter_factory(options, factory.release());
    rocksdb_options_set_compaction_filter(options, nullptr);
}

void install_worker(void *config, PendingFactory factory) {
#ifdef _WIN32
    auto *worker = static_cast<rocksdb_compaction_service_options_override_t *>(config);
    rocksdb_compaction_service_options_override_set_compaction_filter_factory(worker, factory.release());
#else
    // The factory stays guarded if constructing temporary options throws.
    rocksdb_options_t options;
    install_options(&options, std::move(factory));
    static_cast<ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride *>(config)->compaction_filter_factory =
        std::move(options.rep.compaction_filter_factory);
#endif
}
} // namespace

int xl_rocksdb_factory_prepare(void *handle, void **output) {
    if (!output) return -1;
    *output = nullptr;
    if (!handle) return -1;
    const Ref& ref = *static_cast<Ref *>(handle);
    if (ref->rules.empty()) return -1;
    try {
        auto factory = prepare_factory(ref);
        if (!factory) return 0;
        ref->attached = true;
        *output = factory.release();
        return 1;
    } catch (...) { return 0; }
}

void xl_rocksdb_factory_close(void *factory) {
    PendingFactory unused(static_cast<Factory *>(factory));
}

int xl_rocksdb_factory_options(void *raw, rocksdb_options_t *options) {
    PendingFactory factory(static_cast<Factory *>(raw));
    if (!factory || !options) return -1;
    try {
        install_options(options, std::move(factory));
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_factory_worker(void *raw, void *config) {
    PendingFactory factory(static_cast<Factory *>(raw));
    if (!factory || !config) return -1;
    try {
        install_worker(config, std::move(factory));
        return 1;
    } catch (...) { return 0; }
}

template<class Setter>
static int attach_filter(void *handle, Setter install) {
    try {
        const Ref& ref = *static_cast<Ref *>(handle);
        if (ref->rules.empty()) return -1;
        auto factory = prepare_factory(ref);
        if (!factory) return 0;
        install(std::move(factory));
        ref->attached = true;
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_filter_attach(void *handle, rocksdb_options_t *options) {
    if (!options) return -1;
    if (!handle) {
        try {
            rocksdb_options_set_compaction_filter_factory(options, nullptr);
            rocksdb_options_set_compaction_filter(options, nullptr);
            return 1;
        } catch (...) { return 0; }
    }
    return attach_filter(handle, [options](PendingFactory factory) {
        install_options(options, std::move(factory));
    });
}

int xl_rocksdb_filter_share(void *handle, void **output) {
    *output = nullptr;
    if (!handle) return -1;
    const Ref& ref = *static_cast<Ref *>(handle);
    // A direct callback has no per-job context. Never silently widen a policy.
    if (ref->manual_only || ref->full_only || ref->rules.empty()) return -1;
    *output = new_job(ref, false, false);
    if (!*output) return 0;
    ref->attached = true;
    return 1;
}

int xl_rocksdb_shared_options(void *filter, rocksdb_options_t *options) {
    if (!filter || !options) return 0;
    try {
        rocksdb_options_set_compaction_filter_factory(options, nullptr);
        rocksdb_options_set_compaction_filter(options, static_cast<rocksdb_compactionfilter_t *>(filter));
        return 1;
    } catch (...) { return 0; }
}

int xl_rocksdb_shared_worker(void *filter, void *config) {
    if (!filter || !config) return 0;
    auto *direct = static_cast<rocksdb_compactionfilter_t *>(filter);
#ifdef _WIN32
    auto *worker = static_cast<rocksdb_compaction_service_options_override_t *>(config);
    rocksdb_compaction_service_options_override_set_compaction_filter(worker, direct);
#else
    try {
        rocksdb_options_t options;
        rocksdb_options_set_compaction_filter(&options, direct);
        static_cast<ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride *>(config)->compaction_filter =
            options.rep.compaction_filter;
    } catch (...) { return 0; }
#endif
    return 1;
}

int xl_rocksdb_filter_worker(void *handle, void *config) {
    if (!handle || !config) return -1;
    return attach_filter(handle, [config](PendingFactory factory) {
        install_worker(config, std::move(factory));
    });
}

void xl_rocksdb_filter_stats(void *handle, uint64_t *created, uint64_t *skipped,
                            uint64_t *failures, uint64_t *checked,
                            uint64_t *removed, uint64_t *replaced) {
    const Policy& p = **static_cast<Ref *>(handle);
    *created = p.created.load();
    *skipped = p.skipped.load();
    *failures = p.failures.load();
    *checked = p.checked.load();
    *removed = p.removed.load();
    *replaced = p.replaced.load();
}
