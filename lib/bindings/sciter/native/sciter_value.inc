struct Value : SciterValue {
    const ISciterAPI *api;
    Window *owner = nullptr;
    Value *previous = nullptr;
    Value *next = nullptr;
    VALUE data{};
    // The SDK text asset depends on a live DOM attachment. Keep its
    // provenance for direct text values and their ValueCopy clones.
    std::shared_ptr<SciterText> layout;
    size_t uses = 0;
    bool initialized = false;
    bool mutating = false;
    bool delete_pending = false;

    explicit Value(const ISciterAPI *engine) : SciterValue{&SCITER_OPERATIONS}, api(engine) {}

    int init()
    {
        int status = static_cast<int>(api->ValueInit(&data));
        initialized = status == HV_OK;
        return status;
    }

    void attach(Window *window)
    {
        owner = window;
        next = window->values;
        if (next) next->previous = this;
        window->values = this;
    }

    void clear()
    {
        if (owner) {
            if (previous) previous->next = next;
            else owner->values = next;
            if (next) next->previous = previous;
            owner = nullptr;
        }
        if (initialized) {
            initialized = false;
            // A release callback can close this wrapper. Clear the detached
            // SDK record so the engine never writes to the retired wrapper.
            VALUE released = data;
            data = {};
            api->ValueClear(&released);
            layout.reset();
        }
    }

    ~Value() { clear(); }
};

int value_status(const Value *value)
{
    if (value->delete_pending || !window_accepts_values(value->owner)) return XL_SCITER_CLOSED;
    if (value->mutating) return XL_SCITER_BUSY;
    return HV_OK;
}

int mutation_status(const Value *value)
{
    int status = value_status(value);
    if (status != HV_OK) return status;
    return value->uses ? static_cast<int>(XL_SCITER_BUSY) : static_cast<int>(HV_OK);
}

class ValuePin {
    Value *value;

public:
    explicit ValuePin(Value *owner) : value(owner) { ++value->uses; }
    ~ValuePin()
    {
        if (--value->uses == 0 && value->delete_pending) delete value;
    }
};

class ValueMutation {
    WindowCall call;
    ValuePin pin;
    Value *value;
    VALUE before;

public:
    explicit ValueMutation(Value *owner) : call(owner->owner), pin(owner), value(owner), before(owner->data)
    {
        value->mutating = true;
    }

    ~ValueMutation()
    {
        if (value->layout && (before.t != value->data.t || before.u != value->data.u || before.d != value->data.d))
            value->layout.reset();
        value->mutating = false;
    }
};

void clear_window_values(Window *window)
{
    while (window->values) window->values->clear();
}

int init_value(Window *window, std::unique_ptr<Value> &value)
{
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    value.reset(new (std::nothrow) Value(window->api));
    if (!value) return XL_SCITER_NO_MEMORY;
    return value->init();
}

template<typename Fill>
int create_value(Window *window, SciterValue **result, Fill fill)
{
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    WindowCall call(window);
    std::unique_ptr<Value> value;
    int status = init_value(window, value);
    if (status != HV_OK) return status;
    status = fill(&value->data);
    if (status != HV_OK) return status;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    value->attach(window);
    *result = value.release();
    return HV_OK;
}

int copy_to_stack(Value &target, const VALUE *source)
{
    int status = target.init();
    if (status != HV_OK || !source) return status;
    return static_cast<int>(target.api->ValueCopy(&target.data, source));
}

int wide_value_input(const char *source, size_t length, std::basic_string<WCHAR> &text)
{
    if ((!source && length) || length > (std::numeric_limits<UINT>::max)())
        return XL_SCITER_BAD_INPUT;
    try {
        text = wide(source, length);
        return HV_OK;
    } catch (const std::bad_alloc &) {
        return XL_SCITER_NO_MEMORY;
    } catch (...) {
        return XL_SCITER_BAD_INPUT;
    }
}

int new_value(void *opaque, SciterValue **result)
{
    auto *window = static_cast<Window *>(opaque);
    std::unique_ptr<Value> value;
    int status = init_value(window, value);
    if (status != HV_OK) return status;
    value->attach(window);
    *result = value.release();
    return HV_OK;
}

int eval_value(void *opaque, const char *source, size_t length, SciterValue **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    WindowCall call(window);
    std::basic_string<WCHAR> script;
    int status = wide_value_input(source, length, script);
    if (status != HV_OK) return status;
    std::unique_ptr<Value> value;
    status = init_value(window, value);
    if (status != HV_OK) return status;
    static_assert(sizeof(VALUE) == sizeof(SCITER_VALUE), "Sciter value ABI");
    bool evaluated = window->api->SciterEval(window->handle, script.c_str(),
                        static_cast<UINT>(script.size()), reinterpret_cast<SCITER_VALUE *>(&value->data));
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    bool script_error = value->data.t == T_STRING && value->data.u == UT_STRING_ERROR;
    value->attach(window);
    *result = value.release();
    return evaluated && !script_error ? static_cast<int>(HV_OK) : XL_SCITER_EVAL_FAILED;
}

void close_value(SciterValue *opaque)
{
    auto *value = static_cast<Value *>(opaque);
    if (value->uses) {
        value->delete_pending = true;
        return;
    }
    if (value->owner) {
        WindowCall call(value->owner);
        delete value;
    } else {
        delete value;
    }
}

int value_type(SciterValue *opaque, unsigned *type, unsigned *units)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    return static_cast<int>(value->api->ValueType(&value->data, type, units));
}

template<auto getter, typename Native, typename Result = Native>
int read_number(const ISciterAPI *api, const VALUE *data, Result *result)
{
    if constexpr (std::is_same<Native, Result>::value) {
        return static_cast<int>((api->*getter)(data, result));
    } else {
        Native native = 0;
        int status = static_cast<int>((api->*getter)(data, &native));
        if (status == HV_OK) *result = static_cast<Result>(native);
        return status;
    }
}

template<auto getter, typename Native, typename Result = Native>
int value_get(SciterValue *opaque, Result *result)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    return read_number<getter, Native>(value->api, &value->data, result);
}

int copy_utf16(LPCWSTR text, UINT count, void **result, size_t *length)
{
    if (!count) return HV_OK;
    if (!text) return XL_SCITER_BAD_INPUT;
#ifdef _WIN32
    if (count > (std::numeric_limits<int>::max)()) return XL_SCITER_BAD_INPUT;
    const int input_size = static_cast<int>(count);
    int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, input_size,
                                   nullptr, 0, nullptr, nullptr);
    if (!size) return XL_SCITER_BAD_INPUT;
    size_t capacity = static_cast<size_t>(size);
#else
    static_assert(sizeof(WCHAR) == 2, "The Linux Sciter SDK expects UTF-16");
#if SIZE_MAX <= UINT32_MAX
    if (count > ((std::numeric_limits<size_t>::max)() - 1) / 3) return XL_SCITER_BAD_INPUT;
#endif
    size_t capacity = 3 * static_cast<size_t>(count);
#endif
    auto *output = static_cast<char *>(std::malloc(capacity + 1));
    if (!output) return XL_SCITER_NO_MEMORY;
    size_t written = capacity;
#ifdef _WIN32
    bool ok = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, input_size,
                                  output, size, nullptr, nullptr) == size;
#else
    iconv_t converter = iconv_open("UTF-8", "UTF-16LE");
    bool ok = converter != reinterpret_cast<iconv_t>(-1);
    if (ok) {
        size_t input_size = static_cast<size_t>(count) * sizeof(WCHAR);
        char *source = reinterpret_cast<char *>(const_cast<WCHAR *>(text));
        char *target = output;
        size_t remaining = capacity;
        ok = iconv(converter, &source, &input_size, &target, &remaining) != static_cast<size_t>(-1);
        iconv_close(converter);
        written -= remaining;
    }
#endif
    if (!ok) {
        std::free(output);
        return XL_SCITER_BAD_INPUT;
    }
    output[written] = '\0';
    *result = output;
    *length = written;
    return HV_OK;
}

int read_text(const ISciterAPI *api, const VALUE *data, void **result, size_t *length)
{
    LPCWSTR text = nullptr;
    UINT count = 0;
    int status = static_cast<int>(api->ValueStringData(data, &text, &count));
    if (status != HV_OK) return status;
    return copy_utf16(text, count, result, length);
}

int value_text(SciterValue *opaque, void **result, size_t *length)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    return read_text(value->api, &value->data, result, length);
}

int read_bytes(const ISciterAPI *api, const VALUE *data, void **result, size_t *length)
{
    LPCBYTE bytes = nullptr;
    UINT count = 0;
    int status = static_cast<int>(api->ValueBinaryData(data, &bytes, &count));
    if (status != HV_OK || !count) return status;
    void *copy = std::malloc(count);
    if (!copy) return XL_SCITER_NO_MEMORY;
    std::memcpy(copy, bytes, count);
    *result = copy;
    *length = count;
    return HV_OK;
}

int value_bytes(SciterValue *opaque, void **result, size_t *length)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    return read_bytes(value->api, &value->data, result, length);
}

int write_bytes(const ISciterAPI *api, VALUE *target, const char *data, size_t length, unsigned units)
{
    if ((!data && length) || length > (std::numeric_limits<UINT>::max)())
        return XL_SCITER_BAD_INPUT;
    return static_cast<int>(api->ValueBinaryDataSet(target,
                           reinterpret_cast<LPCBYTE>(data), static_cast<UINT>(length), T_BYTES, units));
}

int value_set_bytes(SciterValue *opaque, const char *data, size_t length, unsigned units)
{
    auto *value = static_cast<Value *>(opaque);
    int status = mutation_status(value);
    if (status != HV_OK) return status;
    ValueMutation mutation(value);
    return write_bytes(value->api, &value->data, data, length, units);
}

template<auto getter>
int value_element(SciterValue *opaque, int index, SciterValue **result)
{
    auto *parent = static_cast<Value *>(opaque);
    int status = value_status(parent);
    if (status != HV_OK) return status;
    WindowCall call(parent->owner);
    ValuePin pin(parent);
    return create_value(parent->owner, result, [&](VALUE *child) {
        return static_cast<int>((parent->api->*getter)(&parent->data, index, child));
    });
}

int value_isolate(SciterValue *opaque)
{
    auto *value = static_cast<Value *>(opaque);
    int status = mutation_status(value);
    if (status != HV_OK) return status;
    ValueMutation mutation(value);
    return static_cast<int>(value->api->ValueIsolate(&value->data));
}

int value_reset(SciterValue *opaque)
{
    auto *value = static_cast<Value *>(opaque);
    int status = mutation_status(value);
    if (status != HV_OK) return status;
    ValueMutation mutation(value);
    return static_cast<int>(value->api->ValueClear(&value->data));
}

int value_clone(SciterValue *opaque, SciterValue **result)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    ValuePin pin(value);
    status = create_value(value->owner, result, [&](VALUE *copy) {
        return static_cast<int>(value->api->ValueCopy(copy, &value->data));
    });
    if (status == HV_OK) static_cast<Value *>(*result)->layout = value->layout;
    return status;
}

int owner_status(const Value *first, const Value *second)
{
    int status = value_status(first);
    if (status != HV_OK) return status;
    status = value_status(second);
    if (status != HV_OK) return status;
    if (first->owner != second->owner) return HV_BAD_PARAMETER;
    return HV_OK;
}

int value_compare(SciterValue *opaque, SciterValue *other)
{
    auto *value = static_cast<Value *>(opaque);
    auto *peer = static_cast<Value *>(other);
    int status = owner_status(value, peer);
    if (status != HV_OK) return status;
    UINT result = value->api->ValueCompare(&value->data, &peer->data);
    if (result == static_cast<UINT>(HV_OK_TRUE)) return HV_OK_TRUE;
    return static_cast<int>(result);
}

template<auto setter, typename Number>
int value_set_number(SciterValue *opaque, Number number, unsigned type, unsigned units)
{
    auto *value = static_cast<Value *>(opaque);
    int status = mutation_status(value);
    if (status != HV_OK) return status;
    ValueMutation mutation(value);
    return static_cast<int>((value->api->*setter)(&value->data, number, type, units));
}

int write_text(const ISciterAPI *api, VALUE *target, const char *data, size_t length, unsigned units)
{
    std::basic_string<WCHAR> text;
    int status = wide_value_input(data, length, text);
    if (status != HV_OK) return status;
    return static_cast<int>(api->ValueStringDataSet(target, text.c_str(),
                           static_cast<UINT>(text.size()), units));
}

int value_set_text(SciterValue *opaque, const char *data, size_t length, unsigned units)
{
    auto *value = static_cast<Value *>(opaque);
    int status = mutation_status(value);
    if (status != HV_OK) return status;
    ValueMutation mutation(value);
    return write_text(value->api, &value->data, data, length, units);
}

int value_set_item(SciterValue *opaque, int index, SciterValue *item)
{
    auto *parent = static_cast<Value *>(opaque);
    auto *child = static_cast<Value *>(item);
    int status = owner_status(parent, child);
    if (status != HV_OK) return status;
    if (parent->uses) return XL_SCITER_BUSY;
    ValueMutation mutation(parent);
    ValuePin pin(child);
    return static_cast<int>(parent->api->ValueNthElementValueSet(&parent->data, index, &child->data));
}

int value_lookup(SciterValue *opaque, SciterValue *key_handle, SciterValue **result)
{
    auto *parent = static_cast<Value *>(opaque);
    auto *key = static_cast<Value *>(key_handle);
    int status = owner_status(parent, key);
    if (status != HV_OK) return status;
    WindowCall call(parent->owner);
    ValuePin parent_pin(parent);
    ValuePin key_pin(key);
    return create_value(parent->owner, result, [&](VALUE *child) {
        return static_cast<int>(parent->api->ValueGetValueOfKey(&parent->data, &key->data, child));
    });
}

int value_set_key(SciterValue *opaque, SciterValue *key_handle, SciterValue *item)
{
    auto *parent = static_cast<Value *>(opaque);
    auto *key = static_cast<Value *>(key_handle);
    auto *child = static_cast<Value *>(item);
    int status = owner_status(parent, key);
    if (status != HV_OK) return status;
    status = owner_status(parent, child);
    if (status != HV_OK) return status;
    if (parent->uses) return XL_SCITER_BUSY;
    ValueMutation mutation(parent);
    ValuePin key_pin(key);
    ValuePin child_pin(child);
    return static_cast<int>(parent->api->ValueSetValueToKey(&parent->data, &key->data, &child->data));
}

int value_to_string(SciterValue *opaque, unsigned mode)
{
    auto *value = static_cast<Value *>(opaque);
    int status = mutation_status(value);
    if (status != HV_OK) return status;
    ValueMutation mutation(value);
    return static_cast<int>(value->api->ValueToString(&value->data, mode));
}

int64_t value_from_string(SciterValue *opaque, const char *data, size_t length, unsigned mode)
{
    auto *value = static_cast<Value *>(opaque);
    int status = mutation_status(value);
    if (status != HV_OK) return status;
    ValueMutation mutation(value);
    std::basic_string<WCHAR> text;
    status = wide_value_input(data, length, text);
    if (status != HV_OK) return status;
    return value->api->ValueFromString(&value->data, text.c_str(), static_cast<UINT>(text.size()), mode);
}

int value_is_native_functor(SciterValue *opaque, int *result)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    *result = value->api->ValueIsNativeFunctor(&value->data);
    return HV_OK;
}

class InvocationArguments {
    const ISciterAPI *api;
    VALUE inline_values[8];
    std::unique_ptr<VALUE[]> heap_values;
    VALUE *values = inline_values;
    int initialized = 0;

public:
    explicit InvocationArguments(const ISciterAPI *engine) : api(engine) {}

    ~InvocationArguments()
    {
        while (initialized) api->ValueClear(&values[--initialized]);
    }

    int read(Window *window, const VALUE *source)
    {
        if (!source) return HV_OK;
        int count = 0;
        int status = static_cast<int>(api->ValueElementsCount(source, &count));
        if (status != HV_OK) return status;
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        if (count < 0) return HV_BAD_PARAMETER;
        if (static_cast<size_t>(count) > sizeof(inline_values) / sizeof(inline_values[0])) {
            heap_values.reset(new (std::nothrow) VALUE[count]);
            if (!heap_values) return XL_SCITER_NO_MEMORY;
            values = heap_values.get();
        }
        for (int index = 0; index < count; ++index) {
            status = static_cast<int>(api->ValueInit(&values[index]));
            if (status != HV_OK) return status;
            ++initialized;
            status = static_cast<int>(api->ValueNthElementValue(source, index, &values[index]));
            if (status != HV_OK) return status;
            if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        }
        return HV_OK;
    }

    UINT count() const { return static_cast<UINT>(initialized); }
    const VALUE *data() const { return initialized ? values : nullptr; }
};

int value_invoke(SciterValue *opaque, SciterValue *arguments, SciterValue *receiver,
                  const char *url, size_t url_length, bool has_url, SciterValue **result)
{
    auto *value = static_cast<Value *>(opaque);
    auto *args = static_cast<Value *>(arguments);
    auto *self_source = static_cast<Value *>(receiver);
    int ready = value_status(value);
    if (ready != HV_OK) return ready;
    Window *window = value->owner;
    WindowCall call(window);
    if (args) {
        int status = owner_status(value, args);
        if (status != HV_OK) return status;
    }
    if (self_source) {
        int status = owner_status(value, self_source);
        if (status != HV_OK) return status;
    }

    std::basic_string<WCHAR> name;
    if (has_url) {
        int status = wide_value_input(url, url_length, name);
        if (status != HV_OK) return status;
        if (name.find(static_cast<WCHAR>(0)) != name.npos) return XL_SCITER_BAD_INPUT;
    }

    const ISciterAPI *api = window->api;
    Value target(api);
    int status = copy_to_stack(target, &value->data);
    if (status != HV_OK) return status;
    Value self(api);
    status = copy_to_stack(self, self_source ? &self_source->data : nullptr);
    if (status != HV_OK) return status;
    Value arguments_value(api);
    status = copy_to_stack(arguments_value, args ? &args->data : nullptr);
    if (status != HV_OK) return status;
    InvocationArguments native_args(api);
    status = native_args.read(window, args ? &arguments_value.data : nullptr);
    if (status != HV_OK) return status;
    std::unique_ptr<Value> returned;
    status = init_value(window, returned);
    if (status != HV_OK) return status;
    status = static_cast<int>(api->ValueInvoke(&target.data, &self.data, native_args.count(),
                              native_args.data(), &returned->data, has_url ? name.c_str() : nullptr));
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    returned->attach(window);
    *result = returned.release();
    return status;
}

class CallbackBoundary {
public:
    CallbackBoundary() { ++sciter_active_callbacks; }
    ~CallbackBoundary() { --sciter_active_callbacks; }
};

struct Enumeration {
    Window *window;
    xl_sciter_value_visitor visit;
    void *user;
};

SBOOL SC_CALLBACK visit_element(void *opaque, const VALUE *key, const VALUE *item)
{
    auto *enumeration = static_cast<Enumeration *>(opaque);
    Window *window = enumeration->window;
    if (!window_accepts_values(window)) return false;
    xl_sciter_value_view key_view{&SCITER_OPERATIONS, window, key};
    xl_sciter_value_view item_view{&SCITER_OPERATIONS, window, item};
    int next = enumeration->visit(key ? &key_view : nullptr, item ? &item_view : nullptr,
                                  enumeration->user);
    return next != 0 && window_accepts_values(window);
}

int value_enumerate(SciterValue *opaque, xl_sciter_value_visitor visit, void *user)
{
    auto *value = static_cast<Value *>(opaque);
    int ready = value_status(value);
    if (ready != HV_OK) return ready;
    Window *window = value->owner;
    if (!visit) return HV_BAD_PARAMETER;
    // The active native iterator keeps a reference even if a visitor closes
    // its source value. Keep the engine live until that reference is cleared.
    WindowCall call(window);
    CallbackBoundary boundary;
    Value source(window->api);
    int status = source.init();
    if (status != HV_OK) return status;
    status = static_cast<int>(window->api->ValueCopy(&source.data, &value->data));
    if (status != HV_OK) return status;
    Enumeration context{window, visit, user};
    status = static_cast<int>(window->api->ValueEnumElements(&source.data, visit_element, &context));
    return window_accepts_values(window) ? status : XL_SCITER_CLOSED;
}

int view_type(const xl_sciter_value_view *view, unsigned *type, unsigned *units)
{
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return static_cast<int>(window->api->ValueType(static_cast<const VALUE *>(view->data), type, units));
}

template<auto getter, typename Native, typename Result = Native>
int view_get(const xl_sciter_value_view *view, Result *result)
{
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return read_number<getter, Native>(window->api, static_cast<const VALUE *>(view->data), result);
}

int view_text(const xl_sciter_value_view *view, void **result, size_t *length)
{
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return read_text(window->api, static_cast<const VALUE *>(view->data), result, length);
}

int view_bytes(const xl_sciter_value_view *view, void **result, size_t *length)
{
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return read_bytes(window->api, static_cast<const VALUE *>(view->data), result, length);
}

int view_copy(const xl_sciter_value_view *view, SciterValue **result)
{
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return create_value(window, result, [&](VALUE *owned) {
        return static_cast<int>(window->api->ValueCopy(owned, static_cast<const VALUE *>(view->data)));
    });
}
