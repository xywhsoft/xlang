#include "rocksdb_import_bridge.h"
#include <cstdlib>
#include <cstring>
#include <memory>
#include <utility>

#ifndef _WIN32
#include <rocksdb/db.h>
#include <rocksdb/utilities/checkpoint.h>
#include <rocksdb/version.h>

// Complete only the wrappers shared with db/c.cc in the pinned 9.11.2 SDK.
// Import/export is public in C++ but absent from this release's C header.
static_assert(ROCKSDB_MAJOR == 9 && ROCKSDB_MINOR == 11 && ROCKSDB_PATCH == 2,
              "Check column import wrappers against RocksDB db/c.cc");
using namespace ROCKSDB_NAMESPACE;
struct rocksdb_t { DB *rep; };
struct rocksdb_checkpoint_t { Checkpoint *rep; };
struct rocksdb_column_family_handle_t { ColumnFamilyHandle *rep; bool immortal; };
struct rocksdb_livefiles_t { std::vector<LiveFileMetaData> rep; };

namespace {
using Metadata = ExportImportFilesMetaData;

static Metadata& data_of(void *p) { return *static_cast<Metadata *>(p); }
static std::vector<LiveFileMetaData>& files_of(void *p) {
    return static_cast<rocksdb_livefiles_t *>(p)->rep;
}
} // namespace

extern "C" {
void xl_rocksdb_file_sequence(void *files, int index, uint64_t *low, uint64_t *high) {
    const auto& item = files_of(files)[index];
    *low = item.smallest_seqno;
    *high = item.largest_seqno;
}

void *xl_rocksdb_file_directory(void *files, int index) {
    const auto& item = files_of(files)[index];
    return strdup((item.directory.empty() ? item.db_path : item.directory).c_str());
}

void xl_rocksdb_file_directory_free(void *directory) { std::free(directory); }

void *xl_rocksdb_metadata_create() {
    try { return new Metadata; } catch (...) { return nullptr; }
}
void xl_rocksdb_metadata_close(void *p) { delete static_cast<Metadata *>(p); }
void *xl_rocksdb_metadata_comparator(void *p) {
    return strdup(data_of(p).db_comparator_name.c_str());
}
void xl_rocksdb_metadata_set_comparator(void *p, const char *name) {
    (void)xli_assign_comparator(p, name);
}
void *xl_rocksdb_metadata_files(void *p) {
    try { return new rocksdb_livefiles_t{data_of(p).files}; }
    catch (...) { return nullptr; }
}
void *xl_rocksdb_files_create() {
    try { return new rocksdb_livefiles_t; } catch (...) { return nullptr; }
}
void xl_rocksdb_metadata_set_files(void *p, void *files) {
    data_of(p).files = std::move(files_of(files));
    delete static_cast<rocksdb_livefiles_t *>(files);
}
} // extern "C"

void *xli_export(rocksdb_checkpoint_t *checkpoint, rocksdb_column_family_handle_t *family,
                 const char *directory, char **error) {
    Metadata *output = nullptr;
    try {
        auto status = checkpoint->rep->ExportColumnFamily(family->rep, directory, &output);
        if (status.ok()) return output;
        *error = strdup(status.ToString().c_str());
    } catch (...) {
        *error = strdup("Unable to export RocksDB column family");
    }
    delete output;
    return nullptr;
}

rocksdb_column_family_handle_t *xli_import(rocksdb_t *database, const char *name,
                                            void *metadata, int move, char **error) {
    // Allocate before changing the database. The ordinary rocksdb C
    // destructor will delete both the handle and its non-default wrapper.
    try {
        auto result = std::make_unique<rocksdb_column_family_handle_t>();
        ImportColumnFamilyOptions options;
        options.move_files = move != 0;
        auto status = database->rep->CreateColumnFamilyWithImport(
            ColumnFamilyOptions(), name, options, data_of(metadata), &result->rep);
        if (status.ok()) return result.release();
        delete result->rep;
        *error = strdup(status.ToString().c_str());
    } catch (...) {
        *error = strdup("Unable to import RocksDB column family");
    }
    return nullptr;
}
#endif

int xli_assign_comparator(void *metadata, const char *name) {
    try {
#ifdef _WIN32
        rocksdb_export_import_files_metadata_set_db_comparator_name(
            static_cast<rocksdb_export_import_files_metadata_t *>(metadata), name);
#else
        data_of(metadata).db_comparator_name = name;
#endif
        return 1;
    } catch (...) { return 0; }
}

int xli_append_file(rocksdb_livefiles_t *files, const char *family, const char *name,
                    const char *directory, int level, size_t size,
                    const char *first, size_t first_size, const char *last, size_t last_size,
                    uint64_t low, uint64_t high, uint64_t entries, uint64_t deletions) {
    try {
#ifdef _WIN32
        // 11.1.1 moves the entry into its vector before deleting the
        // wrapper. If a string setter or push_back throws, it is still ours.
        std::unique_ptr<rocksdb_livefile_t, decltype(&rocksdb_livefile_destroy)> file(
            rocksdb_livefile_create(), rocksdb_livefile_destroy);
        if (!file) return 0;
        rocksdb_livefile_set_column_family_name(file.get(), family);
        rocksdb_livefile_set_name(file.get(), name);
        rocksdb_livefile_set_directory(file.get(), directory);
        rocksdb_livefile_set_level(file.get(), level);
        rocksdb_livefile_set_size(file.get(), size);
        rocksdb_livefile_set_smallest_key(file.get(), first, first_size);
        rocksdb_livefile_set_largest_key(file.get(), last, last_size);
        rocksdb_livefile_set_smallest_seqno(file.get(), low);
        rocksdb_livefile_set_largest_seqno(file.get(), high);
        rocksdb_livefile_set_num_entries(file.get(), entries);
        rocksdb_livefile_set_num_deletions(file.get(), deletions);
        rocksdb_livefiles_add(files, file.get());
        file.release();
#else
        LiveFileMetaData item;
        item.column_family_name = family;
        // This SDK reads both the legacy slash-prefixed name/db_path
        // and the newer relative_filename/directory pair.
        item.name = name;
        item.relative_filename = name[0] == '/' ? name + 1 : name;
        item.directory = item.db_path = directory;
        item.level = level;
        item.size = size;
        item.smallestkey.assign(first, first_size);
        item.largestkey.assign(last, last_size);
        item.smallest_seqno = low;
        item.largest_seqno = high;
        item.num_entries = entries;
        item.num_deletions = deletions;
        files->rep.emplace_back(std::move(item));
#endif
        return 1;
    } catch (...) { return 0; }
}
