#ifndef XLANG_LEVELDB_DEPENDENCIES_H
#define XLANG_LEVELDB_DEPENDENCIES_H

#include "../include/leveldb_dependencies_abi.h"

typedef struct XlLevelDependency XlLevelDependency;

typedef struct XlLevelCacheView {
    leveldb_cache_t *holder;
    struct XlLevelCacheView *parent;
    void *tracker;
    int installed;
} XlLevelCacheView;

/* A wrapper retains its delegate in the C owner. The C++ adapter installs
 * its own Env on the fresh holder and borrows it for counter snapshots. */
typedef struct {
    XlLevelDependency *target;
    leveldb_env_t *holder;
    leveldb_env_t *base;
    leveldb_env_t *delegate;
    void *tracker;
    int read_only;
    /* Cross-module reference used by native files and queued work. */
    void *owner;
    void *(*retain)(void *);
    void (*release)(void *);
} XlLevelEnvWrapper;

enum {
    XL_LEVEL_CACHE, XL_LEVEL_ENVIRONMENT, XL_LEVEL_COMPARATOR,
    XL_LEVEL_FILTER, XL_LEVEL_LOGGER, XL_LEVEL_DEPENDENCY_COUNT
};

typedef struct {
    XlLevelDependency *items[XL_LEVEL_DEPENDENCY_COUNT];
} XlLevelDependencies;

typedef struct {
    leveldb_options_t *native;
    XlLevelDependencies dependencies;
    /* The separate SST module pins a snapshot without linking back to the
     * C module. The owner can be closed or reconfigured immediately. */
    void (*retain)(const XlLevelDependencies *);
    void (*release)(const XlLevelDependencies *);
} XlLevelOpenOptions;

void xl_level_dependencies_retain(const XlLevelDependencies *dependencies);
void xl_level_dependencies_release(const XlLevelDependencies *dependencies);
char *xl_level_environment_directory(void *environment);

#endif
