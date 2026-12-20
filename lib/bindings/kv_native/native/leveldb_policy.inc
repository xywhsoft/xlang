// Matched 1.23 db/c.cc stores the Options value directly and derives each
// comparator/filter handle from its corresponding interface as a single base.
XlLevelSettings xl_leveldb_settings(const leveldb_options_t *options)
{
    const auto& value = options->rep;
    return {value.write_buffer_size, value.block_size, value.max_file_size,
            value.max_open_files, value.block_restart_interval, int(value.compression),
            value.create_if_missing, value.error_if_exists, value.paranoid_checks, value.reuse_logs};
}

void xl_leveldb_reuse_logs(leveldb_options_t *options, int enabled)
{
    options->rep.reuse_logs = enabled != 0;
}

// These pointers already refer to the proper base interface. They are not
// the db/c.cc subclasses used by the C callback adapters.
void xl_leveldb_install_cpp_comparator(leveldb_options_t *options, void *implementation)
{
    options->rep.comparator = static_cast<const leveldb::Comparator *>(implementation);
}

void xl_leveldb_install_cpp_filter(leveldb_options_t *options, void *implementation)
{
    options->rep.filter_policy = static_cast<const leveldb::FilterPolicy *>(implementation);
}

void xl_leveldb_restore_bytewise(leveldb_options_t *options)
{
    options->rep.comparator = leveldb::BytewiseComparator();
}

static const leveldb::Comparator *selected_comparator(void *raw)
{
    return raw ? static_cast<const leveldb::Comparator *>(raw) : leveldb::BytewiseComparator();
}

const char *xl_leveldb_comparator_name(void *raw)
{
    return selected_comparator(raw)->Name();
}

int xl_leveldb_compare(void *raw, const char *a, size_t alen, const char *b, size_t blen)
{
    return selected_comparator(raw)->Compare(counted(a, alen), counted(b, blen));
}

void xl_leveldb_shorten(void *raw, const char *key, size_t size, const char *limit,
                        size_t length, int separator, void **data, size_t *result_size, void **error)
{
    *data = nullptr;
    *result_size = 0;
    *error = capture_action([&] {
        auto *policy = selected_comparator(raw);
        std::string result = counted(key, size).ToString();
        if (separator) policy->FindShortestSeparator(&result, counted(limit, length));
        else policy->FindShortSuccessor(&result);
        *data = copy_bytes(result);
        if (!*data) throw std::bad_alloc();
        *result_size = result.size();
    });
}

const char *xl_leveldb_filter_name(void *raw)
{
    return static_cast<const leveldb::FilterPolicy *>(raw)->Name();
}

int xl_leveldb_filter_match(void *raw, const char *key, size_t size, const char *filter, size_t length)
{
    return static_cast<const leveldb::FilterPolicy *>(raw)->KeyMayMatch(counted(key, size), counted(filter, length));
}

void xl_leveldb_filter_build(void *raw, const XlLevelKey *keys, int count,
                             const char *prefix, size_t prefix_length, void **data, size_t *size, void **error)
{
    *data = nullptr;
    *size = 0;
    *error = capture([&] {
        if (!raw || count < 0 || (count && !keys))
            return Status::InvalidArgument("Invalid LevelDB filter inputs");
        std::vector<Slice> slices;
        slices.reserve(count);
        for (int i = 0; i < count; ++i)
            slices.push_back(counted(keys[i].data, keys[i].size));
        std::string result = counted(prefix, prefix_length).ToString();
        static_cast<const leveldb::FilterPolicy *>(raw)->CreateFilter(slices.data(), count, &result);
        if (result.size() > size_t(std::numeric_limits<int>::max()))
            return Status::InvalidArgument("Filter exceeds xlang byte array limit");
        *data = copy_bytes(result);
        if (!*data) throw std::bad_alloc();
        *size = result.size();
        return Status::OK();
    });
}
