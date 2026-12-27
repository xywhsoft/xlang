#ifndef XLANG_LEVELDB_TEST_PROVIDERS_H
#define XLANG_LEVELDB_TEST_PROVIDERS_H

#include <leveldb_dependencies_abi.h>

#ifdef _WIN32
#ifdef XL_LEVELDB_FIXTURE_BUILD
#define XL_PROVIDER_FIXTURE __declspec(dllexport)
#else
#define XL_PROVIDER_FIXTURE __declspec(dllimport)
#endif
#else
#define XL_PROVIDER_FIXTURE
#endif

typedef struct XlLevelProviderStats {
    int comparisons;
    int filters_created;
    int filters_checked;
    int log_calls;
    int worker_calls;
    int comparators_destroyed;
    int filters_destroyed;
    int loggers_destroyed;
} XlLevelProviderStats;

#ifdef __cplusplus
extern "C" {
#endif

XL_PROVIDER_FIXTURE const XlLevelCppIterator *xl_leveldb_fixture_iterator(int mode);
XL_PROVIDER_FIXTURE int xl_leveldb_fixture_iterator_stat(int index);
XL_PROVIDER_FIXTURE const XlLevelCppDatabase *xl_leveldb_fixture_database(int mode);
XL_PROVIDER_FIXTURE int xl_leveldb_fixture_database_stat(int index);
XL_PROVIDER_FIXTURE const XlLevelCppCache *xl_leveldb_fixture_cache(int mode);
XL_PROVIDER_FIXTURE int xl_leveldb_fixture_cache_stat(int index);
XL_PROVIDER_FIXTURE const XlLevelCppEnvironment *xl_leveldb_fixture_environment(int mode);
XL_PROVIDER_FIXTURE int xl_leveldb_fixture_environment_stat(int index);
XL_PROVIDER_FIXTURE const XlLevelCppComparator *xl_leveldb_fixture_cpp_comparator(void);
XL_PROVIDER_FIXTURE const XlLevelCppFilter *xl_leveldb_fixture_cpp_filter(void);
XL_PROVIDER_FIXTURE const XlLevelCppComparator *xl_leveldb_fixture_missing_cpp_comparator(void);
XL_PROVIDER_FIXTURE const XlLevelCppFilter *xl_leveldb_fixture_missing_cpp_filter(void);
XL_PROVIDER_FIXTURE const XlLevelComparatorCallbacks *xl_leveldb_fixture_comparator(void);
XL_PROVIDER_FIXTURE const XlLevelComparatorCallbacks *xl_leveldb_fixture_invalid_comparator(void);
XL_PROVIDER_FIXTURE const XlLevelFilterCallbacks *xl_leveldb_fixture_filter(void);
XL_PROVIDER_FIXTURE const XlLevelLoggerProvider *xl_leveldb_fixture_logger(void);
XL_PROVIDER_FIXTURE XlLevelProviderStats xl_leveldb_fixture_stats(void);

#ifdef __cplusplus
}
#endif
#undef XL_PROVIDER_FIXTURE

#endif
