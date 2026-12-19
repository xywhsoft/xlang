// Compare bridge calls on real C handles with the pinned C++ interfaces.
#include "../native/leveldb_sst.cc"

#include <cassert>
#include <cstdio>

static void check_separators()
{
    const auto *order = leveldb::BytewiseComparator();
    assert(std::strcmp(order->Name(), xl_leveldb_comparator_name(nullptr)) == 0);
    for (int i = 0; i <= 255; ++i) {
        const std::string start = std::string("a\0", 2) + char(i) + "long";
        const std::string limit = std::string("a\0", 2) + char(255) + "very long";
        assert(order->Compare(start, limit) == xl_leveldb_compare(nullptr, start.data(), start.size(),
                                                                  limit.data(), limit.size()));
        for (int separator = 0; separator <= 1; ++separator) {
            std::string expected(start);
            if (separator) order->FindShortestSeparator(&expected, limit);
            else order->FindShortSuccessor(&expected);
            size_t size = 0;
            void *data = nullptr;
            void *error = nullptr;
            xl_leveldb_shorten(nullptr, start.data(), start.size(), limit.data(), limit.size(),
                               separator, &data, &size, &error);
            assert(!error && data && std::string(static_cast<char *>(data), size) == expected);
            xl_leveldb_sst_free(data);
        }
    }
}

static void check_filters()
{
    XlLevelKey keys[] = {{"", 0}, {"alpha", 5}, {"x\0y", 3}, {"alpha", 5}};
    Slice slices[4];
    for (size_t i = 0; i < 4; ++i) slices[i] = Slice(keys[i].data, keys[i].size);
    for (int bits : {0, 1, 10, 64}) {
        auto *raw = leveldb_filterpolicy_create_bloom(bits);
        std::unique_ptr<const leveldb::FilterPolicy> ref(leveldb::NewBloomFilterPolicy(bits));
        assert(!std::strcmp(ref->Name(), xl_leveldb_filter_name(raw)));
        for (int n = 0; n <= 4; ++n) {
            std::string expected("a\0", 2);
            ref->CreateFilter(slices, n, &expected);
            void *data = nullptr;
            void *error = nullptr;
            size_t size = 0;
            xl_leveldb_filter_build(raw, keys, n, "a\0", 2, &data, &size, &error);
            assert(!error && data && std::string(static_cast<char *>(data), size) == expected);
            leveldb::Slice filter(static_cast<char *>(data) + 2, size - 2);
            for (const auto& key : slices) {
                bool hit = xl_leveldb_filter_match(raw, key.data(), key.size(), filter.data(), filter.size());
                assert(ref->KeyMayMatch(key, filter) == hit);
            }
            xl_leveldb_sst_free(data);
        }
        leveldb_filterpolicy_destroy(raw);
    }
}

static void check_slices()
{
    for (unsigned int i = 0; i <= 255; ++i) {
        const std::string raw = std::string("\0A", 2) + char(i) + std::string("\0B", 2);
        const Slice original(raw);
        for (size_t start = 0; start <= raw.size(); ++start) {
            for (size_t size = 0; size <= raw.size() - start; ++size) {
                Slice view(raw.data() + start, size);
                xbytesview out{};
                xl_leveldb_slice_data(raw.data(), raw.size(), start, size, &out);
                assert(out.Size == size && !std::memcmp(out.Data, view.data(), size));
                assert(xl_leveldb_slice_at(raw.data(), raw.size(), start, size, size) == -1);
                for (size_t k = 0; k < size; ++k)
                    assert(xl_leveldb_slice_at(raw.data(), raw.size(), start, size, k) ==
                           static_cast<unsigned char>(view[k]));
                for (size_t n = 0; n <= raw.size(); ++n) {
                    const auto check = [&](int op) {
                        return xl_leveldb_slice_test(raw.data(), raw.size(), start, size,
                                                     raw.data(), raw.size(), 0, n, op);
                    };
                    const Slice prefix(original.data(), n);
                    assert(check(1) == view.starts_with(prefix));
                    assert(check(2) == (view == prefix));
                    const int expected = view.compare(prefix);
                    assert((check(0) < 0) == (expected < 0) && (check(0) > 0) == (expected > 0));
                }
            }
        }
    }
    std::puts("leveldb native 5376 slice views and 32256 comparison pairs ok");
}

int main()
{
    check_slices();
    check_separators();
    check_filters();
    leveldb::Options expected;
    leveldb_options_t *options = leveldb_options_create();
    const auto before = xl_leveldb_settings(options);
    assert(before.max_file_size == expected.max_file_size && before.block_size == expected.block_size);
    assert(before.reuse_logs == expected.reuse_logs);
    leveldb_options_set_write_buffer_size(options, 77777);
    leveldb_options_set_max_open_files(options, 123);
    leveldb_options_set_error_if_exists(options, 1);
    xl_leveldb_reuse_logs(options, 1);
    xl_leveldb_restore_bytewise(options);
    const auto after = xl_leveldb_settings(options);
    assert(after.write_buffer_size == 77777 && after.max_open_files == 123);
    assert(after.error_if_exists && after.reuse_logs && options->rep.comparator == leveldb::BytewiseComparator());
    leveldb_options_destroy(options);
    std::puts("leveldb native policy differential and options layout ok");
}
