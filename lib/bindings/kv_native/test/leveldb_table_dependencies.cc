// Exercise table ownership and cache use without a filesystem or a database.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>

struct XlLevelDependency {
    int references;
};

static void pin_resources(const XlLevelDependencies *dependencies)
{
    ++dependencies->items[XL_LEVEL_CACHE]->references;
}

static void unpin_resources(const XlLevelDependencies *dependencies)
{
    auto *pin = dependencies->items[XL_LEVEL_CACHE];
    assert(pin->references > 0);
    --pin->references;
}

static void expect_invalid(void *status)
{
    assert(status && xl_leveldb_status_code(status) == invalid_argument);
    xl_leveldb_status_dispose(status);
}

int main()
{
    std::unique_ptr<leveldb::Env> memory(leveldb::NewMemEnv(leveldb::Env::Default()));
    leveldb_env_t env{memory.get(), false};
    const char *path = "price-table.ldb";
    for (int pass = 0; pass < 16; ++pass) {
        std::unique_ptr<leveldb::Cache> cache(leveldb::NewLRUCache(1 << 20));
        std::unique_ptr<const leveldb::FilterPolicy> filter(leveldb::NewBloomFilterPolicy(8));
        leveldb_options_t native{};
        native.rep.env = memory.get();
        native.rep.block_cache = cache.get();
        native.rep.filter_policy = filter.get();
        XlLevelDependency live{0};
        XlLevelOpenOptions owner{};
        owner.native = &native;
        owner.dependencies.items[XL_LEVEL_CACHE] = &live;
        owner.retain = pin_resources;
        owner.release = unpin_resources;
        auto options = xl_leveldb_sst_options();

        void *writer, *builder, *error;
        xl_leveldb_sst_writable_in(&env, path, 0, &writer, &error);
        assert(writer && !error);
        options.bloom_bits = 4;
        xl_leveldb_sst_builder_with(writer, options, &owner, &builder, &error);
        assert(!builder && xl_leveldb_status_code(error) == invalid_argument && !live.references);
        xl_leveldb_status_dispose(error);
        options.bloom_bits = 0;
        xl_leveldb_sst_builder_with(writer, options, &owner, &builder, &error);
        assert(builder && !error && live.references == 1);
        // Invalid views must not become empty fields or advance the builder.
        expect_invalid(xl_leveldb_sst_builder_add_views(builder, "tea", 3, SIZE_MAX, 1, "x", 1, 0, 1));
        expect_invalid(xl_leveldb_sst_builder_add_views(builder, "tea", 3, 1, 2, "x", 1, 1, SIZE_MAX));
        expect_invalid(xl_leveldb_sst_builder_add_views(builder, "tea", 3, 0, 3, nullptr, 1, 0, 1));
        expect_invalid(xl_leveldb_sst_builder_add_views(builder, "x", SIZE_MAX, 0, SIZE_MAX, nullptr, 0, 0, 0));
        assert(!xl_leveldb_sst_builder_entries(builder));
        assert(!xl_leveldb_sst_builder_add_views(builder, "tea", 3, 3, 0, nullptr, 0, 0, 0));
        assert(!xl_leveldb_sst_builder_add(builder, "tea", 3, "240", 3));
        assert(!xl_leveldb_sst_builder_finish(builder));
        const auto size = xl_leveldb_sst_builder_size(builder);
        assert(size && !xl_leveldb_sst_writable_close(writer));
        xl_leveldb_sst_writable_drop(writer);
        xl_leveldb_sst_builder_drop(builder);
        assert(!live.references);

        void *file, *table, *first, *last;
        xl_leveldb_sst_random_in(&env, path, &file, &error);
        assert(file && !error);
        xl_leveldb_sst_table_with(file, 1, options, &owner, &table, &error);
        assert(!table && error && !live.references);
        xl_leveldb_status_dispose(error);
        xl_leveldb_sst_table_with(file, size, options, &owner, &table, &error);
        assert(table && !error && live.references == 1);
        uint64_t offset = UINT64_MAX;
        xl_leveldb_sst_table_offset_view(table, "tea", 3, 1, SIZE_MAX, &offset, &error);
        expect_invalid(error);
        assert(!offset);
        xl_leveldb_sst_table_offset_view(table, "[tea]", 5, 1, 3, &offset, &error);
        assert(!error && offset < size);
        xl_leveldb_sst_random_drop(file);
        // Changing the source options must not change the table or the pin to release.
        native.rep.block_cache = nullptr;
        native.rep.filter_policy = nullptr;
        owner.dependencies.items[XL_LEVEL_CACHE] = nullptr;
        xl_leveldb_sst_iterator(table, 1, 0, &first, &error);
        assert(!error && first);
        xl_leveldb_sst_iterator(table, 1, 1, &last, &error);
        assert(!error && last);
        xl_leveldb_sst_table_drop(table);
        assert(!xl_leveldb_sst_iterator_first(first));
        assert(xl_leveldb_sst_iterator_valid(first) && cache->TotalCharge() == 0);
        xl_leveldb_sst_iterator_drop(first);
        assert(live.references == 1);
        assert(!xl_leveldb_sst_iterator_seek(last, "tea", 3));
        assert(xl_leveldb_sst_iterator_valid(last) && cache->TotalCharge() > 0);
        expect_invalid(xl_leveldb_sst_iterator_seek_view(last, "x", 1, 1, 1));
        expect_invalid(xl_leveldb_sst_iterator_seek_view(last, nullptr, 3, 0, 3));
        auto *it = static_cast<TableIterator *>(last)->native.get();
        assert(it->Valid() && it->key() == "tea");
        assert(!xl_leveldb_sst_iterator_seek_view(last, nullptr, 0, 0, 0));
        assert(it->Valid() && it->key().empty());
        assert(!xl_leveldb_sst_iterator_seek_view(last, "#tea:", 5, 1, 3));
        assert(it->Valid() && it->key() == "tea");
        xl_leveldb_sst_iterator_drop(last);
        assert(!live.references);
    }
    std::puts("leveldb retained table providers ok");
}
