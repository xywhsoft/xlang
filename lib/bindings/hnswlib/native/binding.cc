#include "xl_hnsw.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <vector>

#include "hnswlib/hnswlib.h"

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

void *xl_hnsw_query(void *handle, const float *query, int width, int k) {
    auto *index = static_cast<Index *>(handle);
    if (!index || !index->valid(query, width) || k < 1) return nullptr;
    try {
        auto hits = std::make_unique<Hits>();
        size_t limit = std::min(index->count(), static_cast<size_t>(k));
        if (!limit) return hits.release();
        auto queue = index->graph.searchKnn(query, limit);
        hits->reserve(queue.size());
        while (!queue.empty()) {
            if (!std::isfinite(queue.top().first)) return nullptr;
            hits->push_back(queue.top());
            queue.pop();
        }
        std::reverse(hits->begin(), hits->end());
        return hits.release();
    } catch (...) { return nullptr; }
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
