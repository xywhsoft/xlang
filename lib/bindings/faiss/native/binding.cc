#include "xl_faiss.h"

#include <faiss/IndexFlat.h>
#include <faiss/IndexIDMap.h>
#include <faiss/IndexIVFFlat.h>
#include <faiss/impl/IDSelector.h>
#include <faiss/index_io.h>
#include <omp.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <memory>
#include <typeinfo>
#include <unordered_set>
#include <vector>

namespace {
using faiss::idx_t;
using Ids = std::unordered_set<idx_t>;

// Avoid launching a full OpenMP team for one tiny operation. Restore caller state.
struct Threads {
    int previous = omp_get_max_threads();
    explicit Threads(int jobs = 1) { omp_set_num_threads(std::min(previous, jobs)); }
    ~Threads() { omp_set_num_threads(previous); }
};

struct Store {
    std::unique_ptr<faiss::Index> index;
    faiss::IndexIVFFlat *ivf = nullptr;
    Ids ids;

    bool valid(const float *data, int n) const {
        if (!data || n <= 0 || n % index->d != 0) return false;
        const double bound = std::sqrt(8e37 / index->d);
        for (int i = 0; i < n; ++i)
            if (!std::isfinite(data[i]) || std::abs(data[i]) > bound) return false;
        return true;
    }

    // Recover application IDs after loading either supported Faiss index layout.
    bool recover() {
        if (!index || index->d < 1 || index->ntotal < 0 ||
            (index->metric_type != faiss::METRIC_L2 &&
             index->metric_type != faiss::METRIC_INNER_PRODUCT)) return false;
        if (auto *map = dynamic_cast<faiss::IndexIDMap2 *>(index.get())) {
            if (!dynamic_cast<faiss::IndexFlat *>(map->index) ||
                map->index->d != index->d || map->index->metric_type != index->metric_type ||
                map->index->ntotal != index->ntotal) return false;
            map->check_consistency();
            for (idx_t id : map->id_map)
                if (id < 0 || !ids.insert(id).second) return false;
        } else if ((ivf = dynamic_cast<faiss::IndexIVFFlat *>(index.get()))) {
            if (typeid(*ivf) != typeid(faiss::IndexIVFFlat) || !ivf->invlists ||
                !dynamic_cast<faiss::IndexFlat *>(ivf->quantizer) ||
                ivf->quantizer->d != index->d || ivf->quantizer->metric_type != index->metric_type ||
                ivf->direct_map.type != faiss::DirectMap::NoMap ||
                !ivf->nlist || ivf->nlist > std::numeric_limits<int>::max() ||
                !ivf->nprobe || ivf->nprobe > ivf->nlist) return false;
            for (size_t list = 0; list < ivf->nlist; ++list) {
                size_t count = ivf->invlists->list_size(list);
                faiss::InvertedLists::ScopedIds entries(ivf->invlists, list);
                for (size_t i = 0; i < count; ++i) {
                    idx_t id = entries[i];
                    if (id < 0 || !ids.insert(id).second) return false;
                }
            }
        } else return false;
        return ids.size() == static_cast<size_t>(index->ntotal);
    }
};

// IDs in the public API are application labels. IndexIDMap2 translates its
// internal row numbers for us. IVFFlat passes the labels stored in each list.
struct LabelFilter final : faiss::IDSelector {
    Ids labels;
    bool restricted;

    explicit LabelFilter(bool restricted) : restricted(restricted) {}

    bool is_member(idx_t id) const override {
        return (labels.count(id) != 0) == restricted;
    }
};

struct Result {
    int rows;
    int stride;
    std::vector<idx_t> ids;
    std::vector<float> scores;

    Result(int n, int k) : rows(n), stride(k), ids(size_t(n) * k), scores(ids.size()) {}
    bool valid(int row, int col) const {
        return row >= 0 && row < rows && col >= 0 && col < stride;
    }
};

using File = std::unique_ptr<FILE, decltype(&std::fclose)>;

File open_file(const char *name, bool write) {
#ifdef _WIN32
    return File(_wfopen(std::filesystem::u8path(name).c_str(), write ? L"wb" : L"rb"), std::fclose);
#else
    return File(std::fopen(name, write ? "wb" : "rb"), std::fclose);
#endif
}
}

void *xl_faiss_create(int width, int inner, int lists) {
    if (width < 1 || lists < 0) return nullptr;
    try {
        auto owner = std::make_unique<Store>();
        auto metric = inner ? faiss::METRIC_INNER_PRODUCT : faiss::METRIC_L2;
        auto flat = std::make_unique<faiss::IndexFlat>(width, metric);
        if (lists) {
            auto ivf = std::make_unique<faiss::IndexIVFFlat>(flat.get(), width, lists, metric);
            ivf->own_fields = true;
            owner->ivf = ivf.get();
            owner->index = std::move(ivf);
        } else {
            auto mapped = std::make_unique<faiss::IndexIDMap2>(flat.get());
            mapped->own_fields = true;
            owner->index = std::move(mapped);
        }
        flat.release();
        return owner.release();
    } catch (...) { return nullptr; }
}

void *xl_faiss_load(const char *filename) {
    if (!filename || !*filename) return nullptr;
    try {
        auto file = open_file(filename, false);
        if (!file) return nullptr;
        auto owner = std::make_unique<Store>();
        owner->index.reset(faiss::read_index(file.get()));
        if (!owner->recover()) return nullptr;
        return owner.release();
    } catch (...) { return nullptr; }
}

int xl_faiss_save(void *handle, const char *filename) {
    if (!handle || !filename || !*filename) return 0;
    try {
        auto file = open_file(filename, true);
        if (!file) return 0;
        faiss::write_index(static_cast<Store *>(handle)->index.get(), file.get());
        return std::fclose(file.release()) == 0;
    } catch (...) { return 0; }
}

void xl_faiss_close(void *handle) { delete static_cast<Store *>(handle); }

int xl_faiss_width(void *handle) {
    return handle ? static_cast<Store *>(handle)->index->d : 0;
}

int xl_faiss_lists(void *handle) {
    auto *s = static_cast<Store *>(handle);
    return s && s->ivf ? static_cast<int>(s->ivf->nlist) : 0;
}

int xl_faiss_inner(void *handle) {
    return handle && static_cast<Store *>(handle)->index->metric_type == faiss::METRIC_INNER_PRODUCT;
}

int xl_faiss_trained(void *handle) {
    return handle && static_cast<Store *>(handle)->index->is_trained;
}

int xl_faiss_probes(void *handle, int probes) {
    auto *s = static_cast<Store *>(handle);
    if (!s || !s->ivf || probes < 1 || size_t(probes) > s->ivf->nlist) return 0;
    s->ivf->nprobe = probes;
    return 1;
}

long long xl_faiss_count(void *handle) {
    return handle ? static_cast<Store *>(handle)->index->ntotal : 0;
}

int xl_faiss_contains(void *handle, long long id) {
    return handle && static_cast<Store *>(handle)->ids.count(id);
}

int xl_faiss_remove(void *handle, long long id) {
    if (!xl_faiss_contains(handle, id)) return 0;
    try {
        auto *s = static_cast<Store *>(handle);
        idx_t key = id;
        Threads one;
        if (s->index->remove_ids(faiss::IDSelectorArray(1, &key)) != 1) return -1;
        s->ids.erase(key);
        return 1;
    } catch (...) { return -1; }
}

int xl_faiss_train(void *handle, const float *data, int length) {
    auto *s = static_cast<Store *>(handle);
    if (!s || !s->ivf || s->index->is_trained || !s->valid(data, length) ||
        size_t(length / s->index->d) < s->ivf->nlist) return 0;
    try {
        Threads threads(length / s->index->d < 1024 ? 1 : 4);
        s->index->train(length / s->index->d, data);
        return s->index->is_trained ? 1 : -1;
    } catch (...) { return -1; }
}

int xl_faiss_add(void *handle, const size_t *ids, int count, const float *data, int length) {
    static_assert(sizeof(size_t) == sizeof(idx_t));
    auto *s = static_cast<Store *>(handle);
    if (!s || !s->index->is_trained || !ids || count < 1 || !s->valid(data, length) ||
        count != length / s->index->d) return 0;
    try {
        std::vector<idx_t> keys(ids, ids + count);
        Ids batch;
        for (idx_t key : keys)
            if (key < 0 || s->ids.count(key) || !batch.insert(key).second) return 0;
        Threads threads(count < 1024 ? 1 : 4);
        s->index->add_with_ids(count, data, keys.data());
        s->ids.merge(batch);
        return 1;
    } catch (...) { return -1; }
}

void *xl_faiss_search(void *handle, const float *data, int length, int k) {
    return xl_faiss_subset(handle, data, length, k, nullptr, 0, -1);
}

void *xl_faiss_subset(void *handle, const float *data, int length, int k,
                      const size_t *labels, int count, int allowed) {
    auto *s = static_cast<Store *>(handle);
    if (!s || !s->index->is_trained || k < 1 || !s->valid(data, length) ||
        count < 0 || (count && !labels) || allowed < -1 || allowed > count) return nullptr;
    try {
        // A negative split means no allow-list. Expire unknown labels before
        // sizing the result matrix, and let exclusions take precedence.
        LabelFilter filter(allowed >= 0);
        for (int i = 0; i < count; ++i) {
            if (labels[i] > size_t(std::numeric_limits<idx_t>::max())) return nullptr;
            const auto id = static_cast<idx_t>(labels[i]);
            if (!s->ids.count(id)) continue;
            if (filter.restricted && i >= allowed)
                filter.labels.erase(id);
            else
                filter.labels.insert(id);
        }
        const size_t eligible = filter.restricted ? filter.labels.size() : s->ids.size() - filter.labels.size();
        const int n = length / s->index->d;
        const int stride = static_cast<int>(std::min<size_t>(k, eligible));
        auto result = std::make_unique<Result>(n, stride);
        if (stride) {
            Threads threads(std::min(4, n));
            faiss::IVFSearchParameters params;
            if (s->ivf) params.nprobe = s->ivf->nprobe;
            if (eligible != s->ids.size()) params.sel = &filter;
            s->index->search(n, data, stride, result->scores.data(), result->ids.data(),
                             params.sel ? &params : nullptr);
            for (size_t i = 0; i < result->ids.size(); ++i)
                if (result->ids[i] >= 0 && !std::isfinite(result->scores[i])) return nullptr;
        }
        return result.release();
    } catch (...) { return nullptr; }
}

int xl_faiss_stride(void *result) {
    return result ? static_cast<Result *>(result)->stride : 0;
}

long long xl_faiss_id(void *result, int row, int column) {
    auto *r = static_cast<Result *>(result);
    return r && r->valid(row, column) ? r->ids[size_t(row) * r->stride + column] : -1;
}

double xl_faiss_score(void *result, int row, int column) {
    auto *r = static_cast<Result *>(result);
    return r && r->valid(row, column) ? r->scores[size_t(row) * r->stride + column] :
           std::numeric_limits<double>::quiet_NaN();
}

void xl_faiss_free(void *result) { delete static_cast<Result *>(result); }
