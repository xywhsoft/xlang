// These SDKs may keep references in a live script VM after unregistering,
// and the classic SDK may refuse to unregister. A retained asset owns no
// window or VM pointer. Revoke the data before touching the registry.
struct IntegerClass {
    som_passport_t passport{};
    std::atomic<IntegerAsset *> current{nullptr};
};

struct IntegerAsset : som_asset_t {
    const ISciterAPI *api;
    IntegerClass *type;
    std::atomic<long> references{1}; // publishing window
    std::shared_ptr<const std::vector<int>> values;
    IntegerAsset *next = nullptr;

    void forget() noexcept
    {
        IntegerAsset *expected = this;
        type->current.compare_exchange_strong(expected, nullptr);
    }

    static long retain(som_asset_t *base)
    {
        return ++static_cast<IntegerAsset *>(base)->references;
    }

    static long release(som_asset_t *base)
    {
        auto *asset = static_cast<IntegerAsset *>(base);
        long remaining = --asset->references;
        if (!remaining) {
            asset->forget();
            delete asset;
        }
        return remaining;
    }

    static long interface_query(som_asset_t *, const char *, void **out)
    {
        if (out) *out = nullptr;
        return 0;
    }
    static som_passport_t *describe(som_asset_t *base)
    {
        return &static_cast<IntegerAsset *>(base)->type->passport;
    }

    static SBOOL get(som_asset_t *base, const SOM_VALUE *key, SOM_VALUE *out)
    {
        if (!key || !out) return 0;
        auto *asset = static_cast<IntegerAsset *>(base);
        auto *index_value = reinterpret_cast<const VALUE *>(key);
        int index = -1;
        if (index_value->t != T_INT || asset->api->ValueIntData(index_value, &index) != HV_OK) return 0;
        auto copy = std::atomic_load(&asset->values);
        auto *value = reinterpret_cast<VALUE *>(out);
        if (!copy || index < 0 || static_cast<size_t>(index) >= copy->size())
            return asset->api->ValueIntDataSet(value, 0, T_NULL, 0) == HV_OK;
        return asset->api->ValueIntDataSet(value, (*copy)[index], T_INT, 0) == HV_OK;
    }

    IntegerAsset(const ISciterAPI *engine, IntegerClass *descriptor,
                 std::shared_ptr<const std::vector<int>> data)
        : api(engine), type(descriptor), values(std::move(data))
    {
        static som_asset_class_t callbacks{retain, release, interface_query, describe};
        isa = &callbacks;
    }
};

// The SDK caches the class descriptor, which must outlive individual
// instances. The name atom is specific to the loaded engine.
IntegerClass *integer_class(const ISciterAPI *api, som_atom_t name)
{
    static std::mutex lock;
    // A pinned module can still drop references during process teardown.
    static auto *types = new std::map<const ISciterAPI *, std::map<som_atom_t, IntegerClass>>;
    std::lock_guard<std::mutex> guard(lock);
    auto &type = (*types)[api][name];
    if (!type.passport.name) {
        type.passport.name = name;
        type.passport.item_getter = IntegerAsset::get;
    }
    return &type;
}

int revoke_asset(IntegerAsset **slot, bool notify)
{
    IntegerAsset *asset = *slot;
    *slot = asset->next;
    asset->next = nullptr;
    std::atomic_store(&asset->values, std::shared_ptr<const std::vector<int>>{});
    bool removed = false;
    try {
        removed = notify && asset->api->SciterReleaseGlobalAsset(asset);
    } catch (...) {
        // The engine may still hold a reference. Leave its name reserved.
    }
    if (removed) asset->forget();
    IntegerAsset::release(asset);
    return removed ? int(HV_OK) : XL_SCITER_REJECTED;
}

void clear_global_assets(Window *window, bool notify)
{
    while (window->assets) revoke_asset(&window->assets, notify);
}

int global_integers(void *opaque, const int *items, int count,
                    const char *name, size_t length, bool remove)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (sciter_active_callbacks || window->loading_document || window->disposing ||
        window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    auto api = window->api;
    if (!api->SciterSetGlobalAsset || !api->SciterReleaseGlobalAsset || !api->SciterAtomValue ||
        !api->ValueIntData || !api->ValueIntDataSet) return XL_SCITER_UNSUPPORTED;
    if (!length || count < 0 || (count && !items)) return XL_SCITER_BAD_INPUT;
    std::string key;
    int status = narrow_window_name(name, length, key);
    if (status != HV_OK) return status;
    WindowCall call(window);
    som_atom_t atom = api->SciterAtomValue(key.c_str());
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!atom) return XL_SCITER_BAD_INPUT;
    IntegerAsset **slot = &window->assets;
    while (*slot && (*slot)->type->passport.name != atom) slot = &(*slot)->next;
    if (remove) return *slot ? revoke_asset(slot, true) : XL_SCITER_REJECTED;
    try {
        std::shared_ptr<const std::vector<int>> data;
        if (count) data = std::make_shared<std::vector<int>>(items, items + count);
        else data = std::make_shared<std::vector<int>>();
        if (*slot) {
            std::atomic_store(&(*slot)->values, std::move(data));
            return HV_OK;
        }
        IntegerClass *type = integer_class(api, atom);
        auto abandon = [](IntegerAsset *asset) {
            std::atomic_store(&asset->values, std::shared_ptr<const std::vector<int>>{});
            IntegerAsset::release(asset);
        };
        std::unique_ptr<IntegerAsset, decltype(abandon)> asset(
            new IntegerAsset(api, type, std::move(data)), abandon);
        IntegerAsset *empty = nullptr;
        if (!type->current.compare_exchange_strong(empty, asset.get())) return XL_SCITER_BUSY;
        if (!api->SciterSetGlobalAsset(asset.get())) return XL_SCITER_REJECTED;
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        asset->next = window->assets;
        window->assets = asset.release();
        return HV_OK;
    } catch (...) {
        return XL_SCITER_NO_MEMORY;
    }
}
