// This test executable links to Faiss directly, without the xlang bridge.
#include <faiss/IndexFlat.h>
#include <faiss/IndexIDMap.h>
#include <faiss/index_io.h>
#include <memory>
#include <string>

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    if (std::string(argv[1]) == "produce") {
        faiss::IndexFlatIP flat(2);
        faiss::IndexIDMap2 index(&flat);
        const float rows[] = {3, 2, -1, 1};
        const faiss::idx_t ids[] = {5000000000LL, 42};
        index.add_with_ids(2, rows, ids);
        faiss::write_index(&index, argv[2]);
        return 0;
    }
    if (std::string(argv[1]) != "inspect") return 2;
    std::unique_ptr<faiss::Index> index(faiss::read_index(argv[2]));
    if (index->d != 2 || index->ntotal != 2 || index->metric_type != faiss::METRIC_INNER_PRODUCT)
        return 3;
    const float query[] = {2, 1};
    faiss::idx_t ids[2];
    float scores[2];
    index->search(1, query, 2, scores, ids);
    return ids[0] == 33 && ids[1] == 42 && scores[0] == 11 && scores[1] == -1 ? 0 : 4;
}
