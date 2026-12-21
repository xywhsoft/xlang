// Intercept individual allocation sites in the Windows 11.1.1 C API while
// keeping real SDK objects, including the SDK's ownership transfer on add.
#include "../native/rocksdb_import_bridge.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

static int fail_at, created, consumed, released;

static rocksdb_livefile_t *create_entry() {
    if (fail_at == 1) return nullptr;
    if (fail_at == 2) throw std::bad_alloc();
    auto *entry = rocksdb_livefile_create();
    assert(entry);
    ++created;
    return entry;
}
static void set_name(rocksdb_livefile_t *entry, const char *name) {
    if (fail_at == 3) throw std::bad_alloc();
    rocksdb_livefile_set_name(entry, name);
}
static void append_entry(rocksdb_livefiles_t *files, rocksdb_livefile_t *entry) {
    if (fail_at == 4) throw std::bad_alloc();
    rocksdb_livefiles_add(files, entry);
    ++consumed;
}
static void destroy_entry(rocksdb_livefile_t *entry) {
    assert(entry && created > consumed + released);
    ++released;
    rocksdb_livefile_destroy(entry);
}
static void set_comparator(rocksdb_export_import_files_metadata_t *m, const char *text) {
    if (fail_at == 5) throw std::bad_alloc();
    rocksdb_export_import_files_metadata_set_db_comparator_name(m, text);
}
#define rocksdb_livefile_create create_entry
#define rocksdb_livefile_set_name set_name
#define rocksdb_livefiles_add append_entry
#define rocksdb_livefile_destroy destroy_entry
#define rocksdb_export_import_files_metadata_set_db_comparator_name set_comparator
#include "../native/rocksdb_import.cc"

static int append(rocksdb_livefiles_t *files) {
    return xli_append_file(files, "picks", "/001234.sst", "store", 1, 80,
                           "A\0B", 3, "Z", 1, 2, 11, 10, 1);
}

int main() {
    auto *files = rocksdb_livefiles_create();
    assert(files && append(files));
    for (fail_at = 1; fail_at <= 4; ++fail_at) {
        assert(!append(files));
        assert(rocksdb_livefiles_count(files) == 1);
        assert(created == consumed + released);
    }
    fail_at = 0;
    assert(append(files) && consumed == 2 && released == 2);
    auto *metadata = rocksdb_export_import_files_metadata_create();
    assert(metadata && xli_assign_comparator(metadata, "old"));
    fail_at = 5;
    assert(!xli_assign_comparator(metadata, "new"));
    char *text = rocksdb_export_import_files_metadata_get_db_comparator_name(metadata);
    assert(text && std::strcmp(text, "old") == 0);
    rocksdb_free(text);
    fail_at = 0;
    assert(xli_assign_comparator(metadata, "new"));
    rocksdb_export_import_files_metadata_set_files(metadata, files);
    files = rocksdb_export_import_files_metadata_get_files(metadata);
    rocksdb_export_import_files_metadata_destroy(metadata);
    assert(files && rocksdb_livefiles_count(files) == 2);
    size_t length = 0;
    const char *key = rocksdb_livefiles_smallestkey(files, 1, &length);
    assert(length == 3 && !std::memcmp(key, "A\0B", 3));
    rocksdb_livefiles_destroy(files);
    puts("RocksDB import entry ownership and retry ok");
}
