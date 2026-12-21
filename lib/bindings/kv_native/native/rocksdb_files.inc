#include "../include/rocksdb_files_abi.h"

void *xl_rocksdb_live_files(void *database)
{
    return (void *)rocksdb_livefiles(((XlKvDatabase *)database)->database);
}

int xl_rocksdb_files_count(void *files)
{
    return rocksdb_livefiles_count(files);
}

void xl_rocksdb_files_close(void *files)
{
    if (files) rocksdb_livefiles_destroy(files);
}

const char *xl_rocksdb_file_name(void *files, int index)
{
    return rocksdb_livefiles_name(files, index);
}

const char *xl_rocksdb_file_family(void *files, int index)
{
    return rocksdb_livefiles_column_family_name(files, index);
}

void xl_rocksdb_file_info(void *files, int index, int *level, size_t *size, uint64_t *entries, uint64_t *deletions)
{
    *level = rocksdb_livefiles_level(files, index);
    *size = rocksdb_livefiles_size(files, index);
    *entries = rocksdb_livefiles_entries(files, index);
    *deletions = rocksdb_livefiles_deletions(files, index);
}

void xl_rocksdb_file_key(void *files, int index, int largest, xbytesview *out)
{
    size_t length = 0;
    const char *key = largest ? rocksdb_livefiles_largestkey(files, index, &length)
                              : rocksdb_livefiles_smallestkey(files, index, &length);
    *out = (xbytesview){(const unsigned char *)(length ? key : ""), length};
}

#ifdef XL_ROCKSDB_COLUMN_EXPORT
void xl_rocksdb_file_sequence(void *files, int index, uint64_t *low, uint64_t *high)
{
    *low = rocksdb_livefiles_smallest_seqno(files, index);
    *high = rocksdb_livefiles_largest_seqno(files, index);
}

void *xl_rocksdb_file_directory(void *files, int index)
{
    const char *path = rocksdb_livefiles_directory(files, index);
    return convert_text(path, file_code_page(), CP_UTF8);
}

void xl_rocksdb_file_directory_free(void *directory)
{
    free(directory);
}

void *xl_rocksdb_metadata_create(void)
{
    return rocksdb_export_import_files_metadata_create();
}

void xl_rocksdb_metadata_close(void *metadata)
{
    if (metadata) rocksdb_export_import_files_metadata_destroy(metadata);
}

void *xl_rocksdb_metadata_comparator(void *metadata)
{
    return rocksdb_export_import_files_metadata_get_db_comparator_name(metadata);
}

void xl_rocksdb_metadata_set_comparator(void *metadata, const char *name)
{
    rocksdb_export_import_files_metadata_set_db_comparator_name(metadata, name);
}

void *xl_rocksdb_metadata_files(void *metadata)
{
    return rocksdb_export_import_files_metadata_get_files(metadata);
}

void *xl_rocksdb_files_create(void)
{
    return rocksdb_livefiles_create();
}

void xl_rocksdb_metadata_set_files(void *metadata, void *files)
{
    rocksdb_export_import_files_metadata_set_files(metadata, files); /* Takes ownership. */
}

#endif

#ifdef XL_ROCKSDB_IMPORT_BRIDGE
#include "rocksdb_import_bridge.h"

int xl_rocksdb_metadata_assign(void *metadata, const char *name)
{
    return xli_assign_comparator(metadata, name);
}

void *xl_rocksdb_files_add(void *files, const char *family, const char *name, const char *directory,
                          int level, size_t size, const char *first, size_t first_size,
                          const char *last, size_t last_size, uint64_t low, uint64_t high,
                          uint64_t entries, uint64_t deletions)
{
    XlKvStatus status = {0};
    XlKvPath path = prepare_path(directory, &status);
    int ok = !path.text || xli_append_file(files, family, name, path.text, level, size,
                                           first ? first : "", first_size, last ? last : "", last_size,
                                           low, high, entries, deletions);
    finish_path(path, &status);
    return ok ? rocks_status(status) : &rocks_no_memory;
}
#endif

#if defined(XL_ROCKSDB_COLUMN_EXPORT) || defined(XL_ROCKSDB_IMPORT_BRIDGE)
void *xl_rocksdb_checkpoint_database(void *handle)
{
    return ((XlRocksCheckpoint *)handle)->database;
}

void xl_rocksdb_export_family(void *handle, void *column, const char *directory, void **out, void **failure)
{
    XlRocksCheckpoint *owner = handle;
    XlRocksFamily *family = column;
    XlKvStatus status = {0};
    XlKvPath path = prepare_path(directory, &status);
    *out = NULL;
    if (path.text && family->database == owner->database) {
#ifdef XL_ROCKSDB_COLUMN_EXPORT
        *out = rocksdb_checkpoint_export_column_family(owner->checkpoint, family->native, path.text, &status.error);
#else
        *out = xli_export(owner->checkpoint, family->native, path.text, &status.error);
#endif
    }
    finish_path(path, &status);
    *failure = rocks_status(status);
}

void xl_rocksdb_import_family(void *handle, const char *name, void *metadata, int move, void **out, void **failure)
{
    XlKvDatabase *db = handle;
    *out = NULL;
    *failure = NULL;
    XlRocksFamily *family = malloc(sizeof(*family));
    if (!family) return;
#ifdef XL_ROCKSDB_COLUMN_EXPORT
    rocksdb_options_t *settings = rocksdb_options_create();
    rocksdb_import_column_family_options_t *options = rocksdb_import_column_family_options_create();
    if (settings && options) {
        rocksdb_import_column_family_options_set_move_files(options, move != 0);
        char *err = NULL;
        rocksdb_column_family_handle_t *created =
            rocksdb_create_column_family_with_import(db->database, settings, name, options, metadata, &err);
        *failure = err;
        if (created) *out = adopt_rocks_family(family, db, created);
    }
    if (settings) rocksdb_options_destroy(settings);
    if (options) rocksdb_import_column_family_options_destroy(options);
#else
    char *err = NULL;
    rocksdb_column_family_handle_t *created = xli_import(db->database, name, metadata, move, &err);
    *failure = err;
    if (created) *out = adopt_rocks_family(family, db, created);
#endif
    if (!*out) free(family);
}
#endif
