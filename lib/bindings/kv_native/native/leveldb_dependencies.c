#include "kv_binding.h"
#include "leveldb_dependencies.h"

#include <stdatomic.h>
#include <stdlib.h>

struct XlLevelDependency {
    void *native;
    void *state;
    void (*destroy)(void *);
    atomic_size_t references;
    int cpp_policy;
    XlLevelEnvWrapper wrapper;
    XlLevelCacheView cache;
};

static XlLevelDependency *create_dependency(void (*destroy)(void *))
{
    XlLevelDependency *resource = calloc(1, sizeof(*resource));
    if (resource) {
        resource->destroy = destroy;
        atomic_init(&resource->references, 1);
    }
    return resource;
}

static void retain_dependency(XlLevelDependency *resource)
{
    if (resource) atomic_fetch_add_explicit(&resource->references, 1, memory_order_relaxed);
}

void *xl_leveldb_dependency_retain(void *handle)
{
    retain_dependency(handle);
    return handle;
}

void *xl_leveldb_dependency_native(void *handle)
{
    XlLevelDependency *dependency = handle;
    return dependency ? dependency->native : NULL;
}

void xl_leveldb_dependency_release(void *handle)
{
    XlLevelDependency *resource = handle;
    while (resource && atomic_fetch_sub_explicit(&resource->references, 1, memory_order_acq_rel) == 1) {
        XlLevelDependency *target = resource->wrapper.target;
        resource->destroy(resource->state);
        free(resource);
        resource = target;
    }
}

void xl_level_dependencies_retain(const XlLevelDependencies *dependencies)
{
    for (size_t i = 0; i < XL_LEVEL_DEPENDENCY_COUNT; ++i)
        retain_dependency(dependencies->items[i]);
}

void xl_level_dependencies_release(const XlLevelDependencies *dependencies)
{
    for (size_t i = 0; i < XL_LEVEL_DEPENDENCY_COUNT; ++i)
        xl_leveldb_dependency_release(dependencies->items[i]);
}

void *xl_leveldb_options_owner_create(void)
{
    XlLevelOpenOptions *options = calloc(1, sizeof(*options));
    if (!options) return NULL;
    options->retain = xl_level_dependencies_retain;
    options->release = xl_level_dependencies_release;
    options->native = leveldb_options_create();
    if (!options->native) {
        free(options);
        return NULL;
    }
    return options;
}

void xl_leveldb_options_owner_destroy(void *handle)
{
    XlLevelOpenOptions *options = handle;
    if (!options) return;
    leveldb_options_destroy(options->native);
    xl_level_dependencies_release(&options->dependencies);
    free(options);
}

leveldb_options_t *xl_leveldb_options_owner_native(void *handle)
{
    XlLevelOpenOptions *options = handle;
    return options->native;
}

static XlLevelDependency *own_dependency(XlLevelDependency *resource, void *native)
{
    if (!native) {
        free(resource);
        return NULL;
    }
    resource->native = native;
    resource->state = native;
    return resource;
}

static void destroy_cache(void *cache)
{
    leveldb_cache_destroy(cache);
}

void *xl_leveldb_cache_create(size_t capacity)
{
    XlLevelDependency *cache = create_dependency(destroy_cache);
    if (!cache) return NULL;
    cache = own_dependency(cache, leveldb_cache_create_lru(capacity));
    if (cache) cache->cache.holder = cache->native;
    return cache;
}

void *xl_leveldb_cache_view(void *handle)
{
    XlLevelDependency *cache = handle;
    return cache && cache->destroy == destroy_cache ? &cache->cache : NULL;
}

void *xl_leveldb_cache_wrapper(void *target)
{
    XlLevelCacheView *parent = xl_leveldb_cache_view(target);
    if (!parent) return NULL;
    XlLevelDependency *result = xl_leveldb_cache_create(0);
    if (!result) return NULL;
    /* Use the existing iterative release chain for nested caches too. */
    result->wrapper.target = xl_leveldb_dependency_retain(target);
    result->cache.parent = parent;
    return result;
}

static void destroy_environment(void *environment)
{
    leveldb_env_destroy(environment);
}

void *xl_leveldb_environment_default(void)
{
    XlLevelDependency *environment = create_dependency(destroy_environment);
    if (!environment) return NULL;
    environment = own_dependency(environment, leveldb_create_default_env());
    if (environment) {
        environment->wrapper.holder = environment->native;
        environment->wrapper.owner = environment;
        environment->wrapper.retain = xl_leveldb_dependency_retain;
        environment->wrapper.release = xl_leveldb_dependency_release;
    }
    return environment;
}

void *xl_leveldb_environment_wrapper(void *target)
{
    XlLevelDependency *delegate = target;
    if (!delegate || delegate->destroy != destroy_environment) return NULL;
    XlLevelDependency *resource = xl_leveldb_environment_default();
    if (!resource) return NULL;
    resource->wrapper.target = xl_leveldb_dependency_retain(delegate);
    resource->wrapper.base = delegate->wrapper.base ? delegate->wrapper.base : delegate->native;
    resource->wrapper.delegate = delegate->native;
    resource->wrapper.read_only = delegate->wrapper.read_only;
    return resource;
}

void *xl_leveldb_environment_lease(void *handle)
{
    XlLevelDependency *resource = handle;
    return resource && resource->destroy == destroy_environment ? &resource->wrapper : NULL;
}

void *xl_leveldb_environment_view(void *handle)
{
    XlLevelDependency *resource = handle;
    return resource && resource->wrapper.target ? &resource->wrapper : NULL;
}

void *xl_leveldb_environment_target(void *handle)
{
    XlLevelEnvWrapper *view = xl_leveldb_environment_view(handle);
    return view ? view->target : NULL;
}

char *xl_level_environment_directory(void *handle)
{
    const XlLevelDependency *environment = handle;
    return leveldb_env_get_test_directory(environment->native);
}

static void destroy_filter(void *filter)
{
    leveldb_filterpolicy_destroy(filter);
}

void *xl_leveldb_bloom_filter(int bits_per_key)
{
    XlLevelDependency *filter = create_dependency(destroy_filter);
    return filter ? own_dependency(filter, leveldb_filterpolicy_create_bloom(bits_per_key)) : NULL;
}

static void keep_builtin(void *unused)
{
    (void)unused;
}

/* A null native comparator denotes the SDK singleton, never a null DB option. */
void *xl_leveldb_bytewise(void)
{
    return create_dependency(keep_builtin);
}

static void destroy_comparator(void *comparator)
{
    leveldb_comparator_destroy(comparator);
}

int xl_leveldb_comparator(const XlLevelComparatorCallbacks *callbacks, void **result)
{
    *result = NULL;
    if (!callbacks || !callbacks->destroy || !callbacks->compare || !callbacks->name) return -1;
    XlLevelDependency *resource = create_dependency(destroy_comparator);
    if (!resource) return 0;
    *result = own_dependency(resource, leveldb_comparator_create(callbacks->state, callbacks->destroy,
                                                                callbacks->compare, callbacks->name));
    return *result != NULL;
}

int xl_leveldb_filter_policy(const XlLevelFilterCallbacks *callbacks, void **result)
{
    *result = NULL;
    if (!callbacks || !callbacks->destroy || !callbacks->create_filter || !callbacks->key_may_match ||
        !callbacks->name) return -1;
    XlLevelDependency *resource = create_dependency(destroy_filter);
    if (!resource) return 0;
    *result = own_dependency(resource, leveldb_filterpolicy_create(callbacks->state, callbacks->destroy,
                                                                  callbacks->create_filter,
                                                                  callbacks->key_may_match, callbacks->name));
    return *result != NULL;
}

static int adopt_policy(void *implementation, void *state, void (*destroy)(void *), void **result)
{
    *result = NULL;
    if (!implementation || !destroy) return -1;
    XlLevelDependency *resource = create_dependency(destroy);
    if (!resource) return 0;
    resource->native = implementation;
    resource->state = state;
    resource->cpp_policy = 1;
    *result = resource;
    return 1;
}

int xl_leveldb_cpp_comparator(const XlLevelCppComparator *provider, void **result)
{
    if (!provider) { *result = NULL; return -1; }
    return adopt_policy(provider->implementation, provider->state, provider->destroy, result);
}

int xl_leveldb_cpp_filter(const XlLevelCppFilter *provider, void **result)
{
    if (!provider) { *result = NULL; return -1; }
    return adopt_policy(provider->implementation, provider->state, provider->destroy, result);
}

void *xl_leveldb_cpp_policy(void *handle)
{
    XlLevelDependency *resource = handle;
    return resource && resource->cpp_policy ? resource->native : NULL;
}

int xl_leveldb_logger(const XlLevelLoggerProvider *provider, void **result)
{
    *result = NULL;
    if (!provider || !provider->logger || !provider->destroy) return -1;
    XlLevelDependency *logger = create_dependency(provider->destroy);
    if (!logger) return 0;
    logger->native = provider->logger;
    logger->state = provider->state;
    *result = logger;
    return 1;
}

void *xl_leveldb_logger_adopt(void *opaque)
{
    const XlLevelLoggerProvider *provider = opaque;
    void *resource = NULL;
    if (provider && xl_leveldb_logger(provider, &resource) != 1 && provider->destroy)
        provider->destroy(provider->state);
    return resource;
}

static void replace_dependency(XlLevelDependency **slot, XlLevelDependency *next)
{
    XlLevelDependency *previous = *slot;
    *slot = next;
    xl_leveldb_dependency_release(previous);
}

void xl_leveldb_options_cache(void *handle, void *resource)
{
    XlLevelOpenOptions *options = handle;
    XlLevelDependency *cache = resource;
    retain_dependency(cache);
    leveldb_options_set_cache(options->native, cache->native);
    replace_dependency(&options->dependencies.items[XL_LEVEL_CACHE], cache);
}

void xl_leveldb_options_environment(void *handle, void *resource)
{
    XlLevelOpenOptions *options = handle;
    XlLevelDependency *environment = resource;
    retain_dependency(environment);
    leveldb_options_set_env(options->native, environment->native);
    replace_dependency(&options->dependencies.items[XL_LEVEL_ENVIRONMENT], environment);
}

void xl_leveldb_options_comparator(void *handle, void *resource)
{
    XlLevelOpenOptions *options = handle;
    XlLevelDependency *comparator = resource;
    retain_dependency(comparator);
    /* The C++ adapter installs raw virtual interfaces and the bytewise
     * singleton before the C owner releases the previous dependency. */
    if (comparator->native && !comparator->cpp_policy)
        leveldb_options_set_comparator(options->native, comparator->native);
    replace_dependency(&options->dependencies.items[XL_LEVEL_COMPARATOR], comparator);
}

void xl_leveldb_options_filter(void *handle, void *resource)
{
    XlLevelOpenOptions *options = handle;
    XlLevelDependency *filter = resource;
    retain_dependency(filter);
    if (!filter || !filter->cpp_policy)
        leveldb_options_set_filter_policy(options->native, filter ? filter->native : NULL);
    replace_dependency(&options->dependencies.items[XL_LEVEL_FILTER], filter);
}

void xl_leveldb_options_logger(void *handle, void *resource)
{
    XlLevelOpenOptions *options = handle;
    XlLevelDependency *logger = resource;
    retain_dependency(logger);
    leveldb_options_set_info_log(options->native, logger ? logger->native : NULL);
    replace_dependency(&options->dependencies.items[XL_LEVEL_LOGGER], logger);
}
