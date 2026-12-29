#include "xl_hnsw.h"

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <memory>
#include <unordered_set>
#include <vector>

#include "hnswlib/hnswlib.h"

#ifndef XL_HNSW_SNAPSHOT_IO
#error "Prepare the pinned hnswlib headers using tools/check_ml_extlibs.py"
#endif

namespace {
using Space = hnswlib::SpaceInterface<float>;
using Graph = hnswlib::HierarchicalNSW<float>;
using Hits = std::vector<std::pair<float, hnswlib::labeltype>>;
static_assert(sizeof(hnswlib::labeltype) >= sizeof(long long));

struct Index {
    int width;
    std::unique_ptr<Space> space;
    Graph graph;

    Index(int n, int capacity, bool inner, int degree, int construction, int ef)
        : width(n),
          space(inner ? static_cast<Space *>(new hnswlib::InnerProductSpace(n))
                      : static_cast<Space *>(new hnswlib::L2Space(n))),
          graph(space.get(), capacity, degree, construction) {
        graph.setEf(ef);
    }

    Index(int n, bool inner, int ef, const std::string &snapshot, size_t capacity)
        : width(n),
          space(inner ? static_cast<Space *>(new hnswlib::InnerProductSpace(n))
                      : static_cast<Space *>(new hnswlib::L2Space(n))),
          graph(space.get(), snapshot, false, capacity) {
        graph.setEf(ef);
    }

    // HNSW 0.8.0 keeps marked entries in the label table. Each handle is used serially.
    bool active(long long id) const {
        auto it = graph.label_lookup_.find(id);
        return it != graph.label_lookup_.end() && !graph.isMarkedDeleted(it->second);
    }

    size_t count() {
        return graph.getCurrentElementCount() - graph.getDeletedCount();
    }

    bool valid(const float *values, int n) const {
        if (!values || width != n) return false;
        for (int i = 0; i < n; ++i)
            if (!std::isfinite(values[i])) return false;
        return true;
    }
};

// File layout of the pinned hnswlib 0.8.0 x64 writer. Keep the native
// payload intact so an upstream reader can consume the exported file.
struct Header {
    size_t level0, capacity, count, stride, label, data;
    int maxLevel;
    unsigned int entry;
    size_t maxM, maxM0, m;
    double multiplier;
    size_t construction;
};
static_assert(sizeof(Header) == 96 && sizeof(size_t) == 8 && sizeof(float) == 4);
static_assert(sizeof(hnswlib::tableint) == 4 && sizeof(hnswlib::linklistsizeint) == 4);

template <class T> T get(const char *p) {
    T value;
    std::memcpy(&value, p, sizeof(T));
    return value;
}

bool checkLinks(const char *row, size_t maximum, size_t count, size_t i) {
    size_t length = get<uint16_t>(row);
    if (length > maximum) return false;
    for (size_t j = 1; j <= length; ++j) {
        auto other = get<uint32_t>(row + j * 4);
        if (other >= count || other == i) return false;
    }
    return true;
}

// The format is intended for trusted local snapshots. Check the geometry,
// link spans and labels before the upstream loader allocates graph storage.
bool compatible(const std::string &bytes, const Header &h, int width, size_t limit, bool cosine) {
    if (!h.capacity || h.capacity > INT_MAX || h.count > h.capacity ||
        h.level0 || h.m < 2 || h.m > 10000 || h.maxM != h.m || h.maxM0 != 2 * h.m ||
        h.construction < h.m || h.construction > INT_MAX || !std::isfinite(h.multiplier) ||
        std::abs(h.multiplier - 1.0 / std::log(double(h.m))) > 1e-9 ||
        h.data != 4 + 4 * h.maxM0 || h.label != h.data + 4 * size_t(width) ||
        h.stride != h.label + sizeof(hnswlib::labeltype) ||
        h.capacity > limit / (h.stride + sizeof(std::mutex) + sizeof(char *) + sizeof(int)) ||
        h.count > (bytes.size() - sizeof(Header)) / (h.stride + 4)) return false;
    if (h.count) {
        if (h.entry >= h.count || h.maxLevel < 0 || h.maxLevel > 64) return false;
    } else if (h.maxLevel != -1 || h.entry != UINT_MAX) {
        return false;
    }

    size_t pos = sizeof(Header) + h.count * h.stride;
    const size_t layer = 4 + 4 * h.m;
    const double bound = std::sqrt(8.0e37 / width) * 1.000001;
    for (size_t i = 0; i < h.count; ++i) {
        const char *row = bytes.data() + sizeof(Header) + i * h.stride;
        if (get<uint16_t>(row + 2) > 1 || get<uint64_t>(row + h.label) > LLONG_MAX ||
            !checkLinks(row, h.maxM0, h.count, i))
            return false;
        double norm = 0;
        for (int j = 0; j < width; ++j) {
            double value = get<float>(row + h.data + size_t(j) * 4);
            if (!std::isfinite(value) || std::abs(value) > bound) return false;
            norm += value * value;
        }
        if (cosine && std::abs(norm - 1.0) > 1e-5) return false;
        if (bytes.size() - pos < 4) return false;
        size_t span = get<uint32_t>(bytes.data() + pos);
        pos += 4;
        if (span > bytes.size() - pos || span % layer || span > size_t(h.maxLevel) * layer ||
            (i == h.entry && span != size_t(h.maxLevel) * layer)) return false;
        for (size_t j = 0; j < span; j += layer)
            if (!checkLinks(bytes.data() + pos + j, h.maxM, h.count, i)) return false;
        pos += span;
    }
    return pos == bytes.size();
}
}

int xl_hnsw_save(void *handle, const char *path) {
    if (!handle || !path || !*path) return 0;
    try {
        static_cast<Index *>(handle)->graph.saveIndex(path);
        return 1;
    } catch (...) { return 0; }
}

void *xl_hnsw_load(const char *path, int width, int metric, int ef, long long maxBytes) {
    if (!path || !*path || width <= 0 || metric < 0 || metric > 2 || ef <= 0 || maxBytes <= 0)
        return nullptr;
    try {
        std::ifstream file(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
        if (!file) return nullptr;
        std::streamoff n = file.tellg();
        if (n < static_cast<std::streamoff>(sizeof(Header)) || n > maxBytes) return nullptr;
        file.seekg(0);
        std::string snapshot(static_cast<size_t>(n), '\0');
        if (!file.read(snapshot.data(), n)) return nullptr;
        auto header = get<Header>(snapshot.data());
        if (!compatible(snapshot, header, width, static_cast<size_t>(maxBytes), metric == 2))
            return nullptr;
        auto index = std::make_unique<Index>(width, metric != 0, ef, snapshot, header.capacity);
        const auto &graph = index->graph;
        if (graph.label_lookup_.size() != header.count) return nullptr;
        for (size_t i = 0; i < header.count; ++i) {
            for (int level = 1; level <= graph.element_levels_[i]; ++level) {
                const auto *links = graph.get_linklist_at_level(i, level);
                size_t length = get<uint16_t>(reinterpret_cast<const char *>(links));
                for (size_t j = 1; j <= length; ++j)
                    if (graph.element_levels_[links[j]] < level) return nullptr;
            }
        }
        return index.release();
    } catch (...) { return nullptr; }
}

void *xl_hnsw_create(int width, int capacity, int inner, int degree, int construction, int ef) {
    if (width < 1 || capacity < 1 || degree < 2 || degree > 10000 || construction < degree || ef <= 0)
        return nullptr;
    try { return new Index(width, capacity, inner != 0, degree, construction, ef); }
    catch (...) { return nullptr; }
}

void xl_hnsw_close(void *handle) {
    delete static_cast<Index *>(handle);
}

int xl_hnsw_count(void *handle) {
    return handle ? static_cast<int>(static_cast<Index *>(handle)->count()) : 0;
}

int xl_hnsw_contains(void *handle, long long id) {
    return handle && id >= 0 && static_cast<Index *>(handle)->active(id);
}

int xl_hnsw_put(void *handle, long long id, const float *values, int width) {
    auto *index = static_cast<Index *>(handle);
    if (!index || id < 0 || !index->valid(values, width)) return 0;
    Graph &graph = index->graph;
    if (graph.getCurrentElementCount() == graph.max_elements_ &&
        graph.label_lookup_.find(id) == graph.label_lookup_.end()) return 0;
    try {
        graph.addPoint(values, static_cast<hnswlib::labeltype>(id));
        return 1;
    } catch (...) { return -1; }
}

int xl_hnsw_remove(void *handle, long long id) {
    if (!xl_hnsw_contains(handle, id)) return 0;
    try {
        static_cast<Index *>(handle)->graph.markDelete(id);
        return 1;
    } catch (...) { return -1; }
}

int xl_hnsw_grow(void *handle, int capacity) {
    if (!handle || capacity < 1) return 0;
    auto &graph = static_cast<Index *>(handle)->graph;
    if (static_cast<size_t>(capacity) <= graph.max_elements_) return 0;
    try {
        graph.resizeIndex(capacity);
        return 1;
    } catch (...) { return -1; }
}

void xl_hnsw_ef(void *handle, int ef) {
    if (handle && ef > 0) static_cast<Index *>(handle)->graph.setEf(ef);
}

namespace {
using Batch = std::vector<Hits>;

// The graph can still traverse nodes that cannot appear in the result.
struct LabelFilter final : hnswlib::BaseFilterFunctor {
    bool restricted;
    std::unordered_set<hnswlib::labeltype> labels;

    explicit LabelFilter(bool only) : restricted(only) {}

    bool operator()(hnswlib::labeltype id) override {
        return (labels.find(id) != labels.end()) == restricted;
    }
};

bool nearest(Index &index, const float *query, size_t limit,
             hnswlib::BaseFilterFunctor *filter, Hits &hits) {
    if (!limit) return true;
    auto queue = index.graph.searchKnn(query, limit, filter);
    hits.reserve(queue.size());
    while (!queue.empty()) {
        if (!std::isfinite(queue.top().first)) return false;
        hits.push_back(queue.top());
        queue.pop();
    }
    std::reverse(hits.begin(), hits.end());
    return true;
}
}

void *xl_hnsw_query(void *handle, const float *query, int width, int k) {
    auto *index = static_cast<Index *>(handle);
    if (!index || !index->valid(query, width) || k < 1) return nullptr;
    try {
        auto hits = std::make_unique<Hits>();
        size_t limit = std::min(index->count(), static_cast<size_t>(k));
        if (!nearest(*index, query, limit, nullptr, *hits)) return nullptr;
        return hits.release();
    } catch (...) { return nullptr; }
}

void *xl_hnsw_batch(void *handle, const float *values, int length, int k,
                    const size_t *labels, int count, int allowed) {
    auto *index = static_cast<Index *>(handle);
    if (!index || length < 0 || length % index->width || (length && !values) || k < 1 ||
        count < 0 || (count && !labels) || allowed < -1 || allowed > count) return nullptr;
    try {
        LabelFilter filter(allowed >= 0);
        for (int i = 0; i < count; ++i) {
            const auto id = labels[i];
            if (id > LLONG_MAX) return nullptr;
            if (filter.restricted && i >= allowed) {
                filter.labels.erase(id);
            } else if (index->active(static_cast<long long>(id))) {
                filter.labels.insert(id);
            }
        }
        const size_t eligible = filter.restricted ? filter.labels.size() : index->count() - filter.labels.size();
        const size_t limit = std::min(eligible, static_cast<size_t>(k));
        const size_t rows = length / index->width;
        auto output = std::make_unique<Batch>(rows);
        auto *selection = eligible == index->count() ? nullptr : &filter;
        for (size_t i = 0; i < rows; ++i) {
            const float *query = values + i * index->width;
            if (!index->valid(query, index->width) ||
                !nearest(*index, query, limit, selection, (*output)[i])) return nullptr;
        }
        return output.release();
    } catch (...) { return nullptr; }
}

void *xl_hnsw_batch_row(void *batch, int index) {
    auto *rows = static_cast<Batch *>(batch);
    if (!rows || index < 0 || static_cast<size_t>(index) >= rows->size()) return nullptr;
    return &(*rows)[index];
}

void xl_hnsw_batch_free(void *batch) {
    delete static_cast<Batch *>(batch);
}

int xl_hnsw_size(void *hits) {
    return hits ? static_cast<int>(static_cast<Hits *>(hits)->size()) : 0;
}

long long xl_hnsw_label(void *hits, int index) {
    if (index < 0 || index >= xl_hnsw_size(hits)) return -1;
    return static_cast<long long>((*static_cast<Hits *>(hits))[index].second);
}

double xl_hnsw_distance(void *hits, int index) {
    if (index < 0 || index >= xl_hnsw_size(hits)) return std::numeric_limits<double>::quiet_NaN();
    return (*static_cast<Hits *>(hits))[index].first;
}

void xl_hnsw_free(void *hits) {
    delete static_cast<Hits *>(hits);
}
