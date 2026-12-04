struct NativeFunctor {
    const ISciterAPI *api;
    std::shared_ptr<FunctorWindow> host;
    xl_sciter_functor_invoke invoke;
    void *user;
    xl_sciter_functor_owner owner;
    // One reference spans registration and the other belongs to the SDK.
    std::atomic<unsigned> references{2};
    std::atomic<bool> released{false};
};

void drop_functor_reference(NativeFunctor *functor)
{
    if (functor->references.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        functor->owner.Drop(functor->user);
        delete functor;
    }
}

void release_native_functor(void *tag)
{
    auto *functor = static_cast<NativeFunctor *>(tag);
    if (!functor->released.exchange(true, std::memory_order_acq_rel))
        drop_functor_reference(functor);
}

class FunctorExecution {
    Window *window;
    CallbackBoundary callback;

public:
    explicit FunctorExecution(Window *owner) : window(owner) { ++window->active_functors; }

    ~FunctorExecution()
    {
        if (--window->active_functors == 0) post_window_close(window);
    }
};

struct FunctorSnapshot {
    xl_sciter_functor_invoke invoke;
    void *user;
    xl_sciter_functor_owner owner;
    bool held;

    explicit FunctorSnapshot(const NativeFunctor &source)
        : invoke(source.invoke), user(source.user), owner(source.owner), held(owner.Hold(user)) {}

    ~FunctorSnapshot()
    {
        if (held) owner.Drop(user);
    }
};

void set_functor_error(const ISciterAPI *api, VALUE *result, const WCHAR *message)
{
    if (result->t == T_STRING && result->u == UT_STRING_ERROR) return;
    api->ValueStringDataSet(result, message, static_cast<UINT>(std::char_traits<WCHAR>::length(message)),
                            UT_STRING_ERROR);
}

void invoke_native_functor(void *tag, UINT argc, const VALUE *argv, VALUE *result)
{
    if (!result || (argc && !argv)) return;
    auto *functor = static_cast<NativeFunctor *>(tag);
    const ISciterAPI *api = functor->api;
    // Only the original GUI thread can read the non-owning window pointer.
    if (functor->host->thread != std::this_thread::get_id()) {
        set_functor_error(api, result, WSTR("xlang callback called on another thread"));
        return;
    }
    Window *window = functor->host->window;
    if (!window_accepts_values(window)) {
        set_functor_error(api, result, WSTR("xlang callback window is closed"));
        return;
    }
    FunctorExecution execution(window);
    FunctorSnapshot snapshot(*functor);
    if (!snapshot.held) {
        set_functor_error(api, result, WSTR("xlang callback could not be retained"));
        return;
    }

    xl_sciter_value_view local_args[8];
    std::unique_ptr<xl_sciter_value_view[]> heap_args;
    auto *args = local_args;
    if (argc > sizeof(local_args) / sizeof(local_args[0])) {
        heap_args.reset(new (std::nothrow) xl_sciter_value_view[argc]);
        if (!heap_args) {
            set_functor_error(api, result, WSTR("xlang callback argument allocation failed"));
            return;
        }
        args = heap_args.get();
    }
    for (UINT i = 0; i < argc; ++i) args[i] = {&SCITER_OPERATIONS, window, argv + i};
    xl_sciter_functor_call request{&SCITER_OPERATIONS, window, argc, args, result};
    if (snapshot.invoke(&request, snapshot.user) != HV_OK)
        set_functor_error(api, result, WSTR("xlang Sciter callback failed"));
}

int value_set_functor(SciterValue *opaque, xl_sciter_functor_invoke invoke, void *user,
                      const xl_sciter_functor_owner *owner)
{
    auto *value = static_cast<Value *>(opaque);
    Window *window = value->owner;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!invoke || !user || !owner || !owner->Hold || !owner->Drop) return HV_BAD_PARAMETER;
    WindowCall call(window);
    Value prepared(window->api);
    int status = prepared.init();
    if (status != HV_OK) return status;
    if (!window->functor_window) {
        try {
            window->functor_window = std::make_shared<FunctorWindow>(FunctorWindow{window, std::this_thread::get_id()});
        } catch (const std::bad_alloc &) {
            return XL_SCITER_NO_MEMORY;
        }
    }
    if (!owner->Hold(user)) return XL_SCITER_NO_MEMORY;
    auto *functor = new (std::nothrow) NativeFunctor{window->api, window->functor_window, invoke, user, *owner};
    if (!functor) {
        owner->Drop(user);
        return XL_SCITER_NO_MEMORY;
    }
    status = static_cast<int>(window->api->ValueNativeFunctorSet(&prepared.data, invoke_native_functor,
                                                               release_native_functor, functor));
    if (status != HV_OK) {
        prepared.clear();
        release_native_functor(functor);
    }
    drop_functor_reference(functor);
    if (status == HV_OK && window_accepts_values(window)) {
        // Publish first. The old functor's final release may run a language
        // destructor that closes the window or the target value.
        std::swap(prepared.data, value->data);
    }
    prepared.clear();
    return window_accepts_values(window) ? status : XL_SCITER_CLOSED;
}

template<auto setter, typename Number>
int functor_set_number(xl_sciter_functor_call *call, Number number, unsigned type, unsigned units)
{
    auto *window = static_cast<Window *>(call->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return static_cast<int>((window->api->*setter)(static_cast<VALUE *>(call->result), number, type, units));
}

int functor_set_text(xl_sciter_functor_call *call, const char *data, size_t length, unsigned units)
{
    auto *window = static_cast<Window *>(call->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return write_text(window->api, static_cast<VALUE *>(call->result), data, length, units);
}

int functor_set_bytes(xl_sciter_functor_call *call, const char *data, size_t length, unsigned units)
{
    auto *window = static_cast<Window *>(call->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return write_bytes(window->api, static_cast<VALUE *>(call->result), data, length, units);
}

int functor_set_value(xl_sciter_functor_call *call, SciterValue *opaque)
{
    auto *window = static_cast<Window *>(call->window);
    auto *value = static_cast<Value *>(opaque);
    if (!window_accepts_values(window) || !window_accepts_values(value->owner)) return XL_SCITER_CLOSED;
    if (window != value->owner) return HV_BAD_PARAMETER;
    return static_cast<int>(window->api->ValueCopy(static_cast<VALUE *>(call->result), &value->data));
}
