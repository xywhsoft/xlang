// Build against the unmodified upstream headers, before preparing the DLL.
#include <array>
#include <cstdint>
#include <string>
#include "hnswlib/hnswlib.h"

int main(int argc, char **argv) {
    if (argc != 3) return 1;
    hnswlib::L2Space space(4);
    using Graph = hnswlib::HierarchicalNSW<float>;
    constexpr uint64_t base = 5000000000ULL;
    if (std::string(argv[1]) == "produce") {
        Graph graph(&space, 400, 8, 80);
        for (unsigned i = 0; i < 257; ++i) {
            std::array<float, 4> row = {float(i), float(i % 3), float(i % 7), float(i % 11)};
            graph.addPoint(row.data(), base + i);
        }
        graph.markDelete(base + 12);
        graph.saveIndex(argv[2]);
        return 0;
    }
    if (std::string(argv[1]) != "inspect") return 2;
    Graph graph(&space, std::string(argv[2]));
    if (graph.getCurrentElementCount() != 258 || graph.getDeletedCount() != 1 ||
        graph.max_elements_ != 420 || graph.M_ != 8 || graph.maxlevel_ < 1) return 3;
    if (!graph.isMarkedDeleted(graph.label_lookup_.at(base + 13))) return 4;
    if (graph.getDataByLabel<float>(base + 12).at(0) != 999.0f) return 5;
    graph.setEf(100);
    const float query[] = {1200, 2, 3, 4};
    auto hits = graph.searchKnn(query, 1);
    return hits.size() == 1 && hits.top().first == 0 && hits.top().second == base + 1000 ? 0 : 6;
}
