// RocksDB runs these callbacks inside reads and background compactions.
// Each operation is associative and uses only immutable native state.
#include "../include/rocksdb_merge_abi.h"
#include "rocksdb_worker_options.h"
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <utility>

namespace {
enum Mode { Append, Latest, Minimum, Maximum };

struct MergeState {
    const int mode;
    const std::string separator;
    std::atomic<uint64_t> full{0}, partial{0}, failures{0};

    MergeState(int m, const char *bytes, size_t size) : mode(m), separator(bytes, size) {}
};

using Reference = std::shared_ptr<MergeState>;

void destroy_state(void *context) {
    delete static_cast<Reference *>(context);
}

const char *operator_name(void *context) {
    static const char *const names[] = {"xlang.Append", "xlang.Latest", "xlang.ByteMin", "xlang.ByteMax"};
    return names[(*static_cast<Reference *>(context))->mode];
}

// Both pinned C wrappers call string::assign even on failure. A zero-length
// response always points to real storage, and must never be freed.
char empty_value;
void release_value(void *, const char *data, size_t) {
    if (data != &empty_value) std::free(const_cast<char *>(data));
}

int compare_bytes(const char *left, size_t n, const char *right, size_t m) {
    size_t common = n < m ? n : m;
    int order = common ? std::memcmp(left, right, common) : 0;
    return order ? order : (n > m) - (n < m);
}

char *combine(MergeState& state, const char *base, size_t base_size,
              const char *const *parts, const size_t *sizes, int count,
              unsigned char *success, size_t *length, void *(*allocate)(size_t) = std::malloc) {
    *success = 0;
    *length = 0;
    auto fail = [&state]() {
        ++state.failures;
        return &empty_value;
    };
    if ((base_size && !base) || count <= 0 || !parts || !sizes) return fail();

    const char *selected = base;
    size_t total = base_size;
    bool present = base != nullptr;
    for (int i = 0; i < count; ++i) {
        const char *data = parts[i];
        size_t size = sizes[i];
        if (size && !data) return fail();
        if (state.mode == Append) {
            const size_t gap = present ? state.separator.size() : 0;
            if (gap > SIZE_MAX - total || size > SIZE_MAX - total - gap) return fail();
            total += size + gap;
        } else {
            const int order = !present || state.mode == Latest ? 0 : compare_bytes(data, size, selected, total);
            if (!present || state.mode == Latest ||
                (state.mode == Maximum ? order > 0 : order < 0)) {
                selected = data;
                total = size;
            }
        }
        present = true;
    }
    if (total > static_cast<size_t>(PTRDIFF_MAX)) return fail();
    char *output = total ? static_cast<char *>(allocate(total)) : &empty_value;
    if (!output) return fail();
    if (state.mode == Append) {
        size_t offset = 0;
        auto put = [&](const char *data, size_t size) {
            if (size) std::memcpy(output + offset, data, size);
            offset += size;
        };
        put(base, base_size);
        for (int i = 0; i < count; ++i) {
            if (base || i) put(state.separator.data(), state.separator.size());
            put(parts[i], sizes[i]);
        }
    } else if (total) {
        std::memcpy(output, selected, total);
    }
    *length = total;
    *success = 1;
    return output;
}

char *full_merge(void *context, const char *, size_t, const char *base, size_t size,
                 const char *const *parts, const size_t *sizes, int count,
                 unsigned char *success, size_t *length) {
    MergeState& state = **static_cast<Reference *>(context);
    ++state.full;
    return combine(state, base, size, parts, sizes, count, success, length);
}

char *partial_merge(void *context, const char *, size_t, const char *const *parts,
                    const size_t *sizes, int count, unsigned char *success, size_t *length) {
    MergeState& state = **static_cast<Reference *>(context);
    ++state.partial;
    return combine(state, nullptr, 0, parts, sizes, count, success, length);
}

rocksdb_mergeoperator_t *make_operator(const Reference& state) {
    auto context = std::make_unique<Reference>(state);
    auto native = rocksdb_mergeoperator_create(context.get(), destroy_state, full_merge,
                                               partial_merge, release_value, operator_name);
    if (native) context.release();
    return native;
}

struct MergeOwner {
    Reference state;
    rocksdb_mergeoperator_t *pending;

    explicit MergeOwner(Reference value) : state(std::move(value)), pending(make_operator(state)) {}
    ~MergeOwner() {
        if (pending) rocksdb_mergeoperator_destroy(pending);
    }
};
} // namespace

void *xl_rocksdb_merge_new(int mode, const void *separator, size_t size) {
    if (mode < Append || mode > Maximum || (size && (!separator || mode != Append))) return nullptr;
    try {
        const char *data = size ? static_cast<const char *>(separator) : "";
        auto owner = std::make_unique<MergeOwner>(std::make_shared<MergeState>(mode, data, size));
        if (!owner->pending) return nullptr;
        return owner.release();
    } catch (...) {
        return nullptr;
    }
}

void xl_rocksdb_merge_close(void *handle) {
    delete static_cast<MergeOwner *>(handle);
}

template<class Setter>
static int attach_merge(void *handle, Setter install) {
    if (!handle) return 0;
    auto& owner = *static_cast<MergeOwner *>(handle);
    try {
        // This setter constructs a new shared_ptr from the raw operator.
        // Passing the same pointer twice would double-delete it.
        auto native = owner.pending ? std::exchange(owner.pending, nullptr) : make_operator(owner.state);
        if (!native) return 0;
        install(native);
        return 1;
    } catch (...) {
        return 0;
    }
}

int xl_rocksdb_merge_attach(void *handle, rocksdb_options_t *options) {
    if (!options) return 0;
    return attach_merge(handle, [options](auto *native) {
        rocksdb_options_set_merge_operator(options, native);
    });
}

int xl_rocksdb_merge_worker(void *handle, void *config) {
    if (!handle || !config) return 0;
#ifdef _WIN32
    auto *worker = static_cast<rocksdb_compaction_service_options_override_t *>(config);
    return attach_merge(handle, [worker](auto *native) {
        rocksdb_compaction_service_options_override_set_merge_operator(worker, native);
    });
#else
    try {
        rocksdb_options_t options;
        if (!xl_rocksdb_merge_attach(handle, &options)) return 0;
        static_cast<ROCKSDB_NAMESPACE::CompactionServiceOptionsOverride *>(config)->merge_operator =
            std::move(options.rep.merge_operator);
        return 1;
    } catch (...) { return 0; }
#endif
}

void xl_rocksdb_merge_stats(void *handle, uint64_t *full, uint64_t *partial, uint64_t *failures) {
    const auto& state = *static_cast<MergeOwner *>(handle)->state;
    *full = state.full.load();
    *partial = state.partial.load();
    *failures = state.failures.load();
}
