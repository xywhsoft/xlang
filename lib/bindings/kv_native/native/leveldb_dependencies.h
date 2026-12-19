#ifndef XLANG_LEVELDB_DEPENDENCIES_H
#define XLANG_LEVELDB_DEPENDENCIES_H

#include "../include/leveldb_dependencies_abi.h"

typedef struct XlLevelDependency XlLevelDependency;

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
