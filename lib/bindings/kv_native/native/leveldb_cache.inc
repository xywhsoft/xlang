// The database block cache stores engine-owned block pointers. Keep this
// general-purpose byte cache separate so a user key can never alias a block.
namespace {
struct ByteCache;

struct CachedBytes {
    ByteCache *cache;
    std::string key;
    std::string value;
    XlLevelCacheDelete callback;
    void *context;
    CallbackOwner owner;
    CachedBytes *next = nullptr;

    CachedBytes(ByteCache *cache, Slice key, Slice value, XlLevelCacheDelete callback, void *context)
        : cache(cache), key(callback ? key.ToString() : std::string()), value(value.ToString()),
          callback(callback), context(context) {}

    static void retire(const Slice&, void *object) noexcept;
};

struct ByteCache {
    std::unique_ptr<leveldb::Cache> cache;
    std::atomic<CachedBytes *> pending{nullptr};

    explicit ByteCache(size_t capacity) : cache(leveldb::NewLRUCache(capacity)) {}

    // Shard mutexes are held during the native deleter. Invoke the language
    // callback and drop its owner only when all LevelDB locks are released.
    void drain() noexcept
    {
        CachedBytes *list = pending.exchange(nullptr, std::memory_order_acquire);
        CachedBytes *ordered = nullptr;
        while (list) {
            auto *item = list;
            list = list->next;
            item->next = ordered;
            ordered = item;
        }
        while (ordered) {
            std::unique_ptr<CachedBytes> item(ordered);
            ordered = item->next;
            item->callback(item->key.data(), item->key.size(), item->value.data(),
                           item->value.size(), item->context);
        }
    }

    ~ByteCache()
    {
        cache.reset();
        drain();
    }
};

void CachedBytes::retire(const Slice&, void *object) noexcept
{
    auto *item = static_cast<CachedBytes *>(object);
    if (!item->callback) {
        delete item;
        return;
    }
    auto& head = item->cache->pending;
    item->next = head.load(std::memory_order_relaxed);
    while (!head.compare_exchange_weak(item->next, item, std::memory_order_release,
                                        std::memory_order_relaxed)) {}
}

using ByteCacheRef = std::shared_ptr<ByteCache>;

struct CachePin {
    ByteCacheRef parent;
    leveldb::Cache::Handle *entry = nullptr;

    ~CachePin()
    {
        if (entry) {
            parent->cache->Release(entry);
            parent->drain();
        }
    }
};
}

void *xl_leveldb_lru_create(size_t capacity)
{
    // The pinned sharded LRU rounds up by adding 15 before dividing.
    if (capacity > std::numeric_limits<size_t>::max() - 15) return nullptr;
    try {
        return new ByteCacheRef(std::make_shared<ByteCache>(capacity));
    } catch (...) {
        return nullptr;
    }
}

void xl_leveldb_lru_close(void *cache) { delete static_cast<ByteCacheRef *>(cache); }
void *xl_leveldb_lru_pin() { return new (std::nothrow) CachePin; }
void xl_leveldb_lru_release(void *pin) { delete static_cast<CachePin *>(pin); }

void *xl_leveldb_lru_insert(void *cache, void *pin, const char *key, size_t key_size,
                            const char *value, size_t value_size, size_t charge,
                            XlLevelCacheDelete callback, void *context, const XlLevelCleanupOwner *owner)
{
    ByteCacheRef ref = *static_cast<ByteCacheRef *>(cache);
    auto *result = static_cast<CachePin *>(pin);
    void *error = capture([&] {
        if (result->entry || (callback && !valid_callback_owner(owner)))
            return Status::InvalidArgument("Invalid cache entry or deleter");
        if (charge > std::numeric_limits<size_t>::max() - ref->cache->TotalCharge())
            return Status::InvalidArgument("Cache charge overflow");
        Slice input = counted(key, key_size);
        std::unique_ptr<CachedBytes> data(new CachedBytes(ref.get(), input, counted(value, value_size),
                                                         callback, context));
        if (callback && !data->owner.hold(*owner))
            return Status::InvalidArgument("Unable to retain cache deleter");
        auto *entry = ref->cache->Insert(input, data.get(), charge, CachedBytes::retire);
        if (!entry) throw std::bad_alloc();
        data.release();
        result->parent = ref;
        result->entry = entry;
        return Status::OK();
    });
    ref->drain();
    return error;
}

int xl_leveldb_lru_lookup(void *cache, void *pin, const char *key, size_t size)
{
    const auto& ref = *static_cast<ByteCacheRef *>(cache);
    auto *result = static_cast<CachePin *>(pin);
    if (result->entry) return -1;
    auto *entry = ref->cache->Lookup(counted(key, size));
    if (!entry) return 0;
    result->parent = ref;
    result->entry = entry;
    return 1;
}

void xl_leveldb_lru_value(void *pin, void **data, size_t *length)
{
    auto *item = static_cast<CachePin *>(pin);
    if (!item->entry) {
        *data = nullptr;
        *length = 0;
        return;
    }
    auto *saved = static_cast<CachedBytes *>(item->parent->cache->Value(item->entry));
    *length = saved->value.size();
    *data = copy_bytes(saved->value);
}

void xl_leveldb_lru_erase(void *cache, const char *key, size_t size)
{
    ByteCacheRef ref = *static_cast<ByteCacheRef *>(cache);
    ref->cache->Erase(counted(key, size));
    ref->drain();
}

void xl_leveldb_lru_prune(void *cache)
{
    ByteCacheRef ref = *static_cast<ByteCacheRef *>(cache);
    ref->cache->Prune();
    ref->drain();
}

uint64_t xl_leveldb_lru_new_id(void *cache) { return (*static_cast<ByteCacheRef *>(cache))->cache->NewId(); }
size_t xl_leveldb_lru_charge(void *cache) { return (*static_cast<ByteCacheRef *>(cache))->cache->TotalCharge(); }
