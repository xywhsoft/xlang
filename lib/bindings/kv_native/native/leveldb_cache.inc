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
    return xl_leveldb_lru_insert_views(cache, pin, key, key_size, 0, key_size,
        value, value_size, 0, value_size, charge, callback, context, owner);
}

void *xl_leveldb_lru_insert_views(void *cache, void *pin,
    const char *key, size_t size, size_t start, size_t count,
    const char *value, size_t length, size_t offset, size_t n, size_t charge,
    XlLevelCacheDelete callback, void *context, const XlLevelCleanupOwner *owner)
{
    ByteCacheRef ref = *static_cast<ByteCacheRef *>(cache);
    auto *result = static_cast<CachePin *>(pin);
    void *error = capture([&] {
        if (!valid_slice_range(key, size, start, count) || !valid_slice_range(value, length, offset, n))
            return Status::InvalidArgument("Invalid cache key or value range");
        if (result->entry || (callback && !valid_callback_owner(owner)))
            return Status::InvalidArgument("Invalid cache entry or deleter");
        if (charge > std::numeric_limits<size_t>::max() - ref->cache->TotalCharge())
            return Status::InvalidArgument("Cache charge overflow");
        Slice input = bounded_slice(key, size, start, count);
        Slice bytes = bounded_slice(value, length, offset, n);
        std::unique_ptr<CachedBytes> data(new CachedBytes(ref.get(), input, bytes, callback, context));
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
    return xl_leveldb_lru_lookup_view(cache, pin, key, size, 0, size);
}

int xl_leveldb_lru_lookup_view(void *cache, void *pin,
    const char *key, size_t size, size_t start, size_t count)
{
    const auto& ref = *static_cast<ByteCacheRef *>(cache);
    auto *result = static_cast<CachePin *>(pin);
    if (result->entry || !valid_slice_range(key, size, start, count)) return -1;
    auto *entry = ref->cache->Lookup(bounded_slice(key, size, start, count));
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
    xl_leveldb_lru_erase_view(cache, key, size, 0, size);
}

int xl_leveldb_lru_erase_view(void *cache,
    const char *key, size_t size, size_t start, size_t count)
{
    if (!valid_slice_range(key, size, start, count)) return -1;
    ByteCacheRef ref = *static_cast<ByteCacheRef *>(cache);
    ref->cache->Erase(bounded_slice(key, size, start, count));
    ref->drain();
    return 0;
}

void xl_leveldb_lru_prune(void *cache)
{
    ByteCacheRef ref = *static_cast<ByteCacheRef *>(cache);
    ref->cache->Prune();
    ref->drain();
}

uint64_t xl_leveldb_lru_new_id(void *cache) { return (*static_cast<ByteCacheRef *>(cache))->cache->NewId(); }
size_t xl_leveldb_lru_charge(void *cache) { return (*static_cast<ByteCacheRef *>(cache))->cache->TotalCharge(); }

// Forward the engine's opaque handles unchanged. Cache callbacks may run on
// arbitrary LevelDB threads, so this layer never calls the language runtime.
namespace {
class ObservedBlockCache final : public leveldb::Cache {
    leveldb::Cache *target;
    std::atomic<uint64_t> hits{0}, misses{0}, insertions{0}, releases{0}, erases{0}, prunes{0}, ids{0};

public:
    explicit ObservedBlockCache(leveldb::Cache *delegate) : target(delegate) {}

    Handle *Lookup(const Slice &key) override
    {
        auto *pin = target->Lookup(key);
        (pin ? hits : misses).fetch_add(1, std::memory_order_relaxed);
        return pin;
    }

    Handle *Insert(const Slice &key, void *value, size_t charge,
                   void (*deleter)(const Slice &, void *)) override
    {
        auto *pin = target->Insert(key, value, charge, deleter);
        insertions.fetch_add(1, std::memory_order_relaxed);
        return pin;
    }

    void Release(Handle *pin) override
    {
        target->Release(pin);
        releases.fetch_add(1, std::memory_order_relaxed);
    }

    void *Value(Handle *pin) override { return target->Value(pin); }

    void Erase(const Slice &key) override
    {
        target->Erase(key);
        erases.fetch_add(1, std::memory_order_relaxed);
    }

    uint64_t NewId() override
    {
        ids.fetch_add(1, std::memory_order_relaxed);
        return target->NewId();
    }

    void Prune() override
    {
        target->Prune();
        prunes.fetch_add(1, std::memory_order_relaxed);
    }

    size_t TotalCharge() const override { return target->TotalCharge(); }

    void snapshot(XlLevelBlockCacheActivity &out) const
    {
        out.hits = hits.load(std::memory_order_relaxed);
        out.misses = misses.load(std::memory_order_relaxed);
        out.insertions = insertions.load(std::memory_order_relaxed);
        out.releases = releases.load(std::memory_order_relaxed);
        out.erases = erases.load(std::memory_order_relaxed);
        out.prunes = prunes.load(std::memory_order_relaxed);
        out.ids = ids.load(std::memory_order_relaxed);
        out.charge = TotalCharge();
    }
};

static void *install_block_cache(void *opaque, const XlLevelCppCache *provider, bool observe)
{
    return capture([&] {
        auto *view = static_cast<XlLevelCacheView *>(opaque);
        if (!view || !view->parent || view->installed || !view->holder ||
            (!observe && (!provider || !provider->create)))
            return Status::InvalidArgument("Expected an unused LevelDB cache wrapper");
        auto *delegate = view->parent->holder->rep;
        leveldb::Cache *next = observe ? new ObservedBlockCache(delegate)
                                        : provider->create(provider->state, delegate);
        if (!next) return Status::InvalidArgument("Cache factory returned no cache");
        for (auto *node = view; node; node = node->parent)
            if (node->holder->rep == next)
                return Status::InvalidArgument("Cache factory must return a new owned Cache");
        // Only replace our fresh zero-capacity LRU once construction succeeded.
        delete view->holder->rep;
        view->holder->rep = next;
        view->installed = 1;
        if (observe) view->tracker = static_cast<ObservedBlockCache *>(next);
        return Status::OK();
    });
}
} // namespace

void *xl_leveldb_block_cache_install(void *view, const XlLevelCppCache *provider)
{
    return install_block_cache(view, provider, false);
}

void *xl_leveldb_block_cache_observe(void *view)
{
    return install_block_cache(view, nullptr, true);
}

int xl_leveldb_block_cache_activity(void *opaque, XlLevelBlockCacheActivity *result)
{
    auto *view = static_cast<XlLevelCacheView *>(opaque);
    if (!view || !view->tracker || !result) return 0;
    static_cast<ObservedBlockCache *>(view->tracker)->snapshot(*result);
    return 1;
}

void *xl_leveldb_block_cache_prune(void *opaque)
{
    return capture([&] {
        auto *view = static_cast<XlLevelCacheView *>(opaque);
        if (!view || !view->holder) return Status::InvalidArgument("Missing LevelDB block cache");
        view->holder->rep->Prune();
        return Status::OK();
    });
}
