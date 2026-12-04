struct Value : SciterValue {
    const ISciterAPI *api;
    Window *owner = nullptr;
    Value *previous = nullptr;
    Value *next = nullptr;
    VALUE data{};
    bool initialized = false;

    explicit Value(const ISciterAPI *engine) : SciterValue{&SCITER_OPERATIONS}, api(engine) {}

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
            api->ValueClear(&data);
        }
    }

    ~Value() { clear(); }
};

void clear_window_values(Window *window)
{
    while (window->values) window->values->clear();
}

int init_value(Window *window, std::unique_ptr<Value> &value)
{
    if (!window->handle) return XL_SCITER_CLOSED;
    value.reset(new (std::nothrow) Value(window->api));
    if (!value) return XL_SCITER_NO_MEMORY;
    int status = static_cast<int>(value->api->ValueInit(&value->data));
    value->initialized = status == HV_OK;
    return status;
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
    if (!window->handle) return XL_SCITER_CLOSED;
    if ((!source && length) || length > (std::numeric_limits<UINT>::max)())
        return XL_SCITER_BAD_INPUT;
    try {
        auto script = wide(source, length);
        std::unique_ptr<Value> value;
        int status = init_value(window, value);
        if (status != HV_OK) return status;
        static_assert(sizeof(VALUE) == sizeof(SCITER_VALUE), "Sciter value ABI");
        bool evaluated = window->api->SciterEval(window->handle, script.c_str(),
                            static_cast<UINT>(script.size()), reinterpret_cast<SCITER_VALUE *>(&value->data));
        if (!window->handle) return XL_SCITER_CLOSED;
        bool script_error = value->data.t == T_STRING && value->data.u == UT_STRING_ERROR;
        value->attach(window);
        *result = value.release();
        return evaluated && !script_error ? static_cast<int>(HV_OK) : XL_SCITER_EVAL_FAILED;
    } catch (const std::bad_alloc &) {
        return XL_SCITER_NO_MEMORY;
    } catch (...) {
        return XL_SCITER_BAD_INPUT;
    }
}

void close_value(SciterValue *opaque)
{
    delete static_cast<Value *>(opaque);
}

int value_type(SciterValue *opaque, unsigned *type, unsigned *units)
{
    auto *value = static_cast<Value *>(opaque);
    if (!value->owner) return XL_SCITER_CLOSED;
    return static_cast<int>(value->api->ValueType(&value->data, type, units));
}

template<auto getter, typename Native, typename Result = Native>
int value_get(SciterValue *opaque, Result *result)
{
    auto *value = static_cast<Value *>(opaque);
    if (!value->owner) return XL_SCITER_CLOSED;
    if constexpr (std::is_same<Native, Result>::value) {
        return static_cast<int>((value->api->*getter)(&value->data, result));
    } else {
        Native data = 0;
        int status = static_cast<int>((value->api->*getter)(&value->data, &data));
        if (status == HV_OK) *result = static_cast<Result>(data);
        return status;
    }
}

int value_text(SciterValue *opaque, void **result, size_t *length)
{
    auto *value = static_cast<Value *>(opaque);
    if (!value->owner) return XL_SCITER_CLOSED;
    LPCWSTR text = nullptr;
    UINT count = 0;
    int status = static_cast<int>(value->api->ValueStringData(&value->data, &text, &count));
    if (status != HV_OK || !count) return status;
#ifdef _WIN32
    if (count > (std::numeric_limits<int>::max)()) return XL_SCITER_BAD_INPUT;
    const int input_size = static_cast<int>(count);
    int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, input_size,
                                   nullptr, 0, nullptr, nullptr);
    if (!size) return XL_SCITER_BAD_INPUT;
    size_t capacity = static_cast<size_t>(size);
#else
    static_assert(sizeof(WCHAR) == 2, "The Linux Sciter SDK expects UTF-16");
    if (count > ((std::numeric_limits<size_t>::max)() - 1) / 3) return XL_SCITER_BAD_INPUT;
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

int value_bytes(SciterValue *opaque, void **result, size_t *length)
{
    auto *value = static_cast<Value *>(opaque);
    if (!value->owner) return XL_SCITER_CLOSED;
    LPCBYTE bytes = nullptr;
    UINT count = 0;
    int status = static_cast<int>(value->api->ValueBinaryData(&value->data, &bytes, &count));
    if (status != HV_OK || !count) return status;
    void *copy = std::malloc(count);
    if (!copy) return XL_SCITER_NO_MEMORY;
    std::memcpy(copy, bytes, count);
    *result = copy;
    *length = count;
    return HV_OK;
}

int value_set_bytes(SciterValue *opaque, const char *data, size_t length, unsigned units)
{
    auto *value = static_cast<Value *>(opaque);
    if (!value->owner) return XL_SCITER_CLOSED;
    if ((!data && length) || length > (std::numeric_limits<UINT>::max)())
        return XL_SCITER_BAD_INPUT;
    return static_cast<int>(value->api->ValueBinaryDataSet(&value->data,
                           reinterpret_cast<LPCBYTE>(data), static_cast<UINT>(length), T_BYTES, units));
}

template<auto getter>
int value_element(SciterValue *opaque, int index, SciterValue **result)
{
    auto *parent = static_cast<Value *>(opaque);
    Window *window = parent->owner;
    if (!window) return XL_SCITER_CLOSED;
    std::unique_ptr<Value> child;
    int status = init_value(window, child);
    if (status != HV_OK) return status;
    status = static_cast<int>((parent->api->*getter)(&parent->data, index, &child->data));
    if (status != HV_OK) return status;
    if (!window->handle) return XL_SCITER_CLOSED;
    child->attach(window);
    *result = child.release();
    return HV_OK;
}

int value_isolate(SciterValue *opaque)
{
    auto *value = static_cast<Value *>(opaque);
    if (!value->owner) return XL_SCITER_CLOSED;
    return static_cast<int>(value->api->ValueIsolate(&value->data));
}
