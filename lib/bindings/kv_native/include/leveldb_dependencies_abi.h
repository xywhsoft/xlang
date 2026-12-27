#ifndef XLANG_LEVELDB_DEPENDENCIES_ABI_H
#define XLANG_LEVELDB_DEPENDENCIES_ABI_H

#include <leveldb/c.h>

#ifdef XL_KV_API
#define XL_LEVELDB_API XL_KV_API
#else
#define XL_LEVELDB_API
#endif

typedef struct XlLevelComparatorCallbacks {
    void *state;
    void (*destroy)(void *);
    int (*compare)(void *, const char *, size_t, const char *, size_t);
    const char *(*name)(void *);
} XlLevelComparatorCallbacks;

typedef struct XlLevelFilterCallbacks {
    void *state;
    void (*destroy)(void *);
    char *(*create_filter)(void *, const char *const *, const size_t *, int, size_t *);
    uint8_t (*key_may_match)(void *, const char *, size_t, const char *, size_t);
    const char *(*name)(void *);
} XlLevelFilterCallbacks;

/* Supply the precise base subobject, including any adjustment required by
 * multiple inheritance. Ownership of state transfers only on success. */
#ifdef __cplusplus
namespace leveldb { class DB; class Iterator; class Cache; class Comparator; class FilterPolicy; class Env; }
#endif

typedef struct XlLevelCppComparator {
#ifdef __cplusplus
    leveldb::Comparator *implementation;
#else
    void *implementation;
#endif
    void *state;
    void (*destroy)(void *);
} XlLevelCppComparator;

typedef struct XlLevelCppFilter {
#ifdef __cplusplus
    leveldb::FilterPolicy *implementation;
#else
    void *implementation;
#endif
    void *state;
    void (*destroy)(void *);
} XlLevelCppFilter;

/* Called synchronously with an unpositioned delegate. Return a fresh
 * unpositioned iterator. Borrow the delegate through destruction, including
 * registered cleanups. Never delete, reposition or publish it in create(). */
typedef struct XlLevelCppIterator {
    void *state;
#ifdef __cplusplus
    leveldb::Iterator *(*create)(void *state, leveldb::Iterator *delegate);
#else
    void *(*create)(void *state, void *delegate);
#endif
} XlLevelCppIterator;

/* Called once after opening the delegate. Return a fresh owned DB.
 * The factory borrows state and the delegate for this call. The new DB can
 * borrow the delegate through its destructor. Never delete the delegate. */
typedef struct XlLevelCppDatabase {
    void *state;
#ifdef __cplusplus
    leveldb::DB *(*create)(void *state, leveldb::DB *delegate);
#else
    void *(*create)(void *state, void *delegate);
#endif
} XlLevelCppDatabase;

/* The factory borrows state for the duration of create(). Return a fresh
 * heap-allocated Env. The owner retains delegate until after virtual deletion. */
typedef struct XlLevelCppEnvironment {
    void *state;
#ifdef __cplusplus
    leveldb::Env *(*create)(void *state, leveldb::Env *delegate);
#else
    void *(*create)(void *state, void *delegate);
#endif
} XlLevelCppEnvironment;

/* create borrows the delegate. Return a new owned Cache or NULL.
 * The matched LevelDB runtime deletes it before releasing the delegate. */
typedef struct XlLevelCppCache {
    void *state;
#ifdef __cplusplus
    leveldb::Cache *(*create)(void *state, leveldb::Cache *delegate);
#else
    void *(*create)(void *state, void *delegate);
#endif
} XlLevelCppCache;

typedef struct XlLevelLoggerProvider {
    leveldb_logger_t *logger;
    void *state;
    void (*destroy)(void *);
} XlLevelLoggerProvider;

#ifdef __cplusplus
extern "C" {
#endif

XL_LEVELDB_API void *xl_leveldb_options_owner_create(void);
XL_LEVELDB_API void xl_leveldb_options_owner_destroy(void *options);
XL_LEVELDB_API leveldb_options_t *xl_leveldb_options_owner_native(void *options);
XL_LEVELDB_API void *xl_leveldb_open_with_dependencies(const char *path, void *options, int sync);
XL_LEVELDB_API void *xl_leveldb_cache_create(size_t capacity);
XL_LEVELDB_API void *xl_leveldb_cache_wrapper(void *target);
XL_LEVELDB_API void *xl_leveldb_cache_view(void *handle);
XL_LEVELDB_API void *xl_leveldb_environment_wrapper(void *target);
XL_LEVELDB_API void *xl_leveldb_environment_lease(void *environment);
XL_LEVELDB_API void *xl_leveldb_environment_view(void *environment);
XL_LEVELDB_API void *xl_leveldb_environment_target(void *environment);
XL_LEVELDB_API void *xl_leveldb_environment_default(void);
XL_LEVELDB_API void *xl_leveldb_environment_test_directory(void *environment);
XL_LEVELDB_API void xl_leveldb_environment_free_directory(void *directory);
XL_LEVELDB_API void *xl_leveldb_bloom_filter(int bits_per_key);
XL_LEVELDB_API int xl_leveldb_comparator(const XlLevelComparatorCallbacks *callbacks, void **result);
XL_LEVELDB_API int xl_leveldb_filter_policy(const XlLevelFilterCallbacks *callbacks, void **result);
XL_LEVELDB_API int xl_leveldb_cpp_comparator(const XlLevelCppComparator *provider, void **result);
XL_LEVELDB_API int xl_leveldb_cpp_filter(const XlLevelCppFilter *provider, void **result);
XL_LEVELDB_API void *xl_leveldb_cpp_policy(void *resource);
/* Consumes the provider returned by xl_leveldb_env_file_logger, including
 * on allocation failure. Caller-supplied providers use xl_leveldb_logger. */
XL_LEVELDB_API void *xl_leveldb_logger_adopt(void *provider);
XL_LEVELDB_API int xl_leveldb_logger(const XlLevelLoggerProvider *provider, void **result);
XL_LEVELDB_API void *xl_leveldb_bytewise(void);
XL_LEVELDB_API void *xl_leveldb_dependency_native(void *resource);
XL_LEVELDB_API void *xl_leveldb_dependency_retain(void *resource);
XL_LEVELDB_API void xl_leveldb_dependency_release(void *resource);
XL_LEVELDB_API void xl_leveldb_options_cache(void *options, void *cache);
XL_LEVELDB_API void xl_leveldb_options_environment(void *options, void *environment);
XL_LEVELDB_API void xl_leveldb_options_comparator(void *options, void *comparator);
XL_LEVELDB_API void xl_leveldb_options_filter(void *options, void *filter);
XL_LEVELDB_API void xl_leveldb_options_logger(void *options, void *logger);

#ifdef __cplusplus
}
#endif
#undef XL_LEVELDB_API
#endif
