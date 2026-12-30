int wide_window_text(const char *source, size_t length, std::basic_string<WCHAR> &text)
{
    if (length > (std::numeric_limits<UINT>::max)() ||
        (length && (!source || std::memchr(source, '\0', length)))) return XL_SCITER_BAD_INPUT;
    return wide_value_input(source, length, text);
}

bool document_size_valid(const char *data, size_t length)
{
    return (data || !length) && length <= (std::numeric_limits<UINT>::max)();
}

int window_boolean_result(const Window *window, SBOOL accepted)
{
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!accepted) return XL_SCITER_REJECTED;
    return HV_OK;
}

template<auto operation>
int window_set_text(void *opaque, const char *source, size_t length)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    std::basic_string<WCHAR> text;
    int status = wide_window_text(source, length, text);
    if (status != HV_OK) return status;
    WindowCall call(window);
    return window_boolean_result(window, (window->api->*operation)(window->handle, text.c_str()));
}

int window_document_result(Window *window, SBOOL accepted)
{
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
    // A hidden GTK child may be destroyed before the first idle dispatch.
    // Finish pending layout while the GtkWindow is still its toplevel.
    // Stay inside DocumentLoad so callbacks cannot start another load.
    if (accepted && window->owned_widget && window_accepts_values(window) &&
        has_document_host(window)) {
        window->api->SciterUpdateWindow(window->handle);
    }
#endif
    return window_boolean_result(window, accepted);
}

int window_load_file(void *opaque, const char *data, size_t length)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->dom_calls || window->loading_document || !has_document_host(window)) return XL_SCITER_BUSY;
    std::basic_string<WCHAR> path;
    int status = wide_window_text(data, length, path);
    if (status != HV_OK) return status;
    DocumentLoad call(window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!has_document_host(window)) return XL_SCITER_BUSY;
    return window_document_result(window, window->api->SciterLoadFile(window->handle, path.c_str()));
}

int window_load_html(void *opaque, const char *data, size_t length,
                      const char *base_url, size_t base_length, bool has_base)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->dom_calls || window->loading_document || !has_document_host(window)) return XL_SCITER_BUSY;
    if (!document_size_valid(data, length)) return XL_SCITER_BAD_INPUT;
    std::basic_string<WCHAR> base;
    if (has_base) {
        int status = wide_window_text(base_url, base_length, base);
        if (status != HV_OK) return status;
    }
    DocumentLoad call(window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!has_document_host(window)) return XL_SCITER_BUSY;
    return window_document_result(window, window->api->SciterLoadHtml(window->handle,
                                 reinterpret_cast<LPCBYTE>(data ? data : ""),
                                 static_cast<UINT>(length), has_base ? base.c_str() : nullptr));
}

int window_set_css(void *opaque, const char *data, size_t length,
                    const char *base_url, size_t base_length, const char *media, size_t media_length,
                    unsigned selectors)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!document_size_valid(data, length)) return XL_SCITER_BAD_INPUT;
    std::basic_string<WCHAR> base;
    std::basic_string<WCHAR> media_type;
    LPCWSTR native_base = nullptr;
    LPCWSTR native_media = nullptr;
    if (selectors & XL_SCITER_CSS_BASE_URL) {
        int status = wide_window_text(base_url, base_length, base);
        if (status != HV_OK) return status;
        native_base = base.c_str();
    }
    if (selectors & XL_SCITER_CSS_MEDIA) {
        int status = wide_window_text(media, media_length, media_type);
        if (status != HV_OK) return status;
        native_media = media_type.c_str();
    }
    WindowCall call(window);
    return window_boolean_result(window, window->api->SciterSetCSS(window->handle,
                                 reinterpret_cast<LPCBYTE>(data ? data : ""),
                                 static_cast<UINT>(length), native_base, native_media));
}

int window_set_media_vars(void *opaque, SciterValue *vars)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    auto *source = static_cast<Value *>(vars);
    int status = value_status(source);
    if (status != HV_OK) return status;
    if (source->owner != window) return HV_BAD_PARAMETER;
    WindowCall call(window);
    Value media(window->api);
    status = copy_to_stack(media, &source->data);
    if (status != HV_OK) return status;
    return window_boolean_result(window, window->api->SciterSetMediaVars(window->handle,
                                 reinterpret_cast<const SCITER_VALUE *>(&media.data)));
}

int window_set_option(void *opaque, unsigned option, uintptr_t value, bool engine_wide)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    WindowCall call(window);
    return window_boolean_result(window, window->api->SciterSetOption(
                                 engine_wide ? nullptr : window->handle, option, value));
}

int window_get_ppi(void *opaque, unsigned *x, unsigned *y)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    WindowCall call(window);
    window->api->SciterGetPPI(window->handle, x, y);
    return HV_OK;
}

int window_min_width(void *opaque, unsigned *width)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    WindowCall call(window);
    *width = window->api->SciterGetMinWidth(window->handle);
    return HV_OK;
}

int window_min_height(void *opaque, unsigned width, unsigned *height)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    WindowCall call(window);
    *height = window->api->SciterGetMinHeight(window->handle, width);
    return HV_OK;
}

int window_engine_version(void *opaque, xl_sciter_engine_version *version)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    const ISciterAPI *api = window->api;
#ifdef SCITER_STANDARD
    *version = {api->version, api->SciterVersion(0), api->SciterVersion(1),
                api->SciterVersion(2), api->SciterVersion(3)};
#else
    unsigned major_minor = api->SciterVersion(true);
    unsigned revision_build = api->SciterVersion(false);
    *version = {api->version, major_minor >> 16, major_minor & 0xffff,
                revision_build >> 16, revision_build & 0xffff};
#endif
    return HV_OK;
}

int narrow_window_name(const char *name, size_t length, std::string &text)
{
    if (!document_size_valid(name, length) || (length && std::memchr(name, '\0', length)))
        return XL_SCITER_BAD_INPUT;
    try {
        text.assign(name ? name : "", length);
        return HV_OK;
    } catch (...) {
        return XL_SCITER_NO_MEMORY;
    }
}

int window_atom(void *opaque, const char *name, size_t length, uint64_t *atom)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterAtomValue) return XL_SCITER_UNSUPPORTED;
    std::string text;
    int status = narrow_window_name(name, length, text);
    if (status != HV_OK) return status;
    WindowCall call(window);
    *atom = window->api->SciterAtomValue(text.c_str());
    return HV_OK;
}

int window_atom_name(void *opaque, uint64_t atom, void **data, size_t *length)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterAtomNameCB) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    DomText name;
    if (!window->api->SciterAtomNameCB(atom, &DomText::narrow_text, &name)) return XL_SCITER_REJECTED;
    return name.take(data, length, nullptr);
}

// The legacy table takes a UTF-16 path. The standard table takes a narrow name.
template<typename Action>
int with_variable_name(const char *name, size_t length, Action action)
{
#ifdef SCITER_STANDARD
    std::string key;
    int status = narrow_window_name(name, length, key);
#else
    std::basic_string<WCHAR> key;
    int status = wide_window_text(name, length, key);
#endif
    if (status != HV_OK) return status;
    return action(key.c_str());
}

int window_set_variable(void *opaque, const char *name, size_t length, SciterValue *input)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterSetVariable) return XL_SCITER_UNSUPPORTED;
    auto *value = static_cast<Value *>(input);
    int status = value_status(value);
    if (status != HV_OK) return status;
    if (value->owner != window) return HV_BAD_PARAMETER;
    WindowCall call(window);
    return with_variable_name(name, length, [&](auto key) -> int {
        // Overwriting a native functor can run its release hook, closing either wrapper.
        Value copy(window->api);
        int rc = copy_to_stack(copy, &value->data);
        if (rc != HV_OK) return rc;
        rc = static_cast<int>(window->api->SciterSetVariable(window->handle, key, &copy.data));
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        return rc;
    });
}

int window_get_variable(void *opaque, const char *name, size_t length, SciterValue **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterGetVariable) return XL_SCITER_UNSUPPORTED;
    return with_variable_name(name, length, [&](auto key) {
        return create_value(window, result, [&](VALUE *output) {
            return static_cast<int>(window->api->SciterGetVariable(window->handle, key, output));
        });
    });
}

// A script can run a native functor that closes the caller or its argument
// array. Keep native values and the window pinned for the whole call.
int call_script(Window *window, HELEMENT element, int mode, const char *text, size_t length,
                SciterValue *arguments, SciterValue **result)
{
    const auto *api = window->api;
    std::string name;
    std::basic_string<WCHAR> script;
    if (mode != 3 && !length) return XL_SCITER_BAD_INPUT;
    int status = mode == 3 ? wide_value_input(text, length, script) : narrow_window_name(text, length, name);
    if (status != HV_OK) return status;

    Value snapshot(api);
    InvocationArguments copied(api);
    if (arguments) {
        auto *args = static_cast<Value *>(arguments);
        status = value_status(args);
        if (status != HV_OK) return status;
        if (args->owner != window) return HV_BAD_PARAMETER;
        status = copy_to_stack(snapshot, &args->data);
        if (status != HV_OK) return status;
        status = copied.read(window, &snapshot.data);
        if (status != HV_OK) return status;
    }
    std::unique_ptr<Value> returned;
    status = init_value(window, returned);
    if (status != HV_OK) return status;
    switch (mode) {
    case 0:
        if (!api->SciterCall) return XL_SCITER_UNSUPPORTED;
        status = api->SciterCall(window->handle, name.c_str(), copied.count(),
            reinterpret_cast<const SCITER_VALUE *>(copied.data()),
            reinterpret_cast<SCITER_VALUE *>(&returned->data)) ? static_cast<int>(HV_OK) : XL_SCITER_EVAL_FAILED;
        break;
    case 1:
        if (!api->SciterCallScriptingFunction) return XL_SCITER_UNSUPPORTED;
        status = api->SciterCallScriptingFunction(element, name.c_str(), copied.data(), copied.count(), &returned->data);
        break;
    case 2:
        if (!api->SciterCallScriptingMethod) return XL_SCITER_UNSUPPORTED;
        status = api->SciterCallScriptingMethod(element, name.c_str(), copied.data(), copied.count(), &returned->data);
        break;
    case 3:
        if (!api->SciterEvalElementScript) return XL_SCITER_UNSUPPORTED;
        status = api->SciterEvalElementScript(element, script.c_str(), static_cast<UINT>(script.size()), &returned->data);
        break;
    default:
        return XL_SCITER_BAD_INPUT;
    }
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    returned->attach(window);
    *result = returned.release();
    return status;
}

int script_operation(void *opaque, void *target, int mode, const char *text, size_t length,
                     SciterValue *arguments, SciterValue **result)
{
    if (target) {
        return with_dom<HELEMENT>(target, [&](Window *window, HELEMENT element) {
            return call_script(window, element, mode, text, length, arguments, result);
        });
    }
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    WindowCall call(window);
    return call_script(window, nullptr, mode, text, length, arguments, result);
}

int window_get_state(void *opaque, intptr_t *state)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#ifdef SCITER_STANDARD
    WindowCall call(window);
    *state = window->api->SciterWindowExec(window->handle, SCITER_WINDOW_GET_STATE, 0, 0);
    return HV_OK;
#else
    (void)state;
    return XL_SCITER_UNSUPPORTED;
#endif
}

int window_set_state(void *opaque, unsigned state, intptr_t *result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#ifdef SCITER_STANDARD
    if (state > SCITER_WINDOW_STATE_FULL_SCREEN) return XL_SCITER_BAD_INPUT;
    if (state == SCITER_WINDOW_STATE_CLOSED && sciter_active_callbacks) return XL_SCITER_BUSY;
    WindowCall call(window);
    *result = window->api->SciterWindowExec(window->handle, SCITER_WINDOW_SET_STATE, state, 0);
    return HV_OK;
#else
    (void)state;
    (void)result;
    return XL_SCITER_UNSUPPORTED;
#endif
}

int window_activate(void *opaque, bool bring_to_front, intptr_t *result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#ifdef SCITER_STANDARD
    WindowCall call(window);
    *result = window->api->SciterWindowExec(window->handle, SCITER_WINDOW_ACTIVATE, bring_to_front, 0);
    return HV_OK;
#else
    (void)bring_to_front;
    (void)result;
    return XL_SCITER_UNSUPPORTED;
#endif
}

int window_get_placement(void *opaque, xl_sciter_placement *placement)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#ifdef SCITER_STANDARD
    WindowCall call(window);
    POINT position{};
    SIZE size{};
    intptr_t result = window->api->SciterWindowExec(window->handle, SCITER_WINDOW_GET_PLACEMENT,
                             reinterpret_cast<UINT_PTR>(&position), reinterpret_cast<UINT_PTR>(&size));
    *placement = {static_cast<int>(position.x), static_cast<int>(position.y),
                  static_cast<int>(size.cx), static_cast<int>(size.cy), result};
    return HV_OK;
#else
    (void)placement;
    return XL_SCITER_UNSUPPORTED;
#endif
}

int window_set_placement(void *opaque, int x, int y, int width, int height,
                          unsigned fields, intptr_t *result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#ifdef SCITER_STANDARD
    WindowCall call(window);
    POINT position{x, y};
    SIZE size{width, height};
    *result = window->api->SciterWindowExec(window->handle, SCITER_WINDOW_SET_PLACEMENT,
                  (fields & XL_SCITER_PLACEMENT_POSITION) ? reinterpret_cast<UINT_PTR>(&position) : 0,
                  (fields & XL_SCITER_PLACEMENT_SIZE) ? reinterpret_cast<UINT_PTR>(&size) : 0);
    return HV_OK;
#else
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)fields;
    (void)result;
    return XL_SCITER_UNSUPPORTED;
#endif
}
