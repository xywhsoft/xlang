#include "sciter_adapter.h"
#include "../include/sciter_binding_abi.h"
#ifdef _WIN32
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <climits>
#include <cstring>
#include <memory>
#endif
#include <cstdlib>
#include <new>

#ifdef XL_SERVICE_BUILD_DLL
#define XL_EXPORT extern "C" __declspec(dllexport)
#else
#define XL_EXPORT extern "C" __attribute__((visibility("default")))
#endif

struct SciterWindow {
    const SciterOperations *ops;
    void *object;
};

thread_local size_t sciter_active_callbacks = 0;

#include "sciter_resource_exports.inc"
#include "sciter_graphics_exports.inc"

XL_EXPORT void *xl_sciter_open(const char *engine, int legacy, int width, int height)
{
    const SciterOperations *ops = legacy ? &legacy_sciter : &standard_sciter;
    auto *window = new (std::nothrow) SciterWindow{ops, nullptr};
    if (!window) return nullptr;
    window->object = ops->open(engine, width, height);
    if (window->object) return window;
    delete window;
    return nullptr;
}

XL_EXPORT void *xl_sciter_open_gtk_widget(const char *engine, int width, int height)
{
    if (!engine || !*engine || width < 1 || height < 1 || sciter_active_callbacks) return nullptr;
    auto *window = new (std::nothrow) SciterWindow{&legacy_sciter, nullptr};
    if (!window) return nullptr;
    window->object = window->ops->open_gtk_widget(engine, width, height);
    if (window->object) return window;
    delete window;
    return nullptr;
}

XL_EXPORT void *xl_sciter_gtk_handle(void *opaque)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->gtk_handle(window->object) : nullptr;
}

XL_EXPORT int xl_sciter_attach_gtk_preview(void *opaque)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    if (!window || sciter_active_callbacks) return 0;
    return window->ops->attach_gtk_preview(window->object);
}

XL_EXPORT void *xl_sciter_open_directx(const char *engine, int width, int height, int driver)
{
    if (!engine || !*engine || width < 1 || height < 1 || width > 16384 || height > 16384 ||
        width > 16777216 / height || (driver != 1 && driver != 2) || sciter_active_callbacks) return nullptr;
    auto *window = new (std::nothrow) SciterWindow{&legacy_sciter, nullptr};
    if (!window) return nullptr;
    window->object = window->ops->open_directx(engine, width, height, driver);
    if (window->object) return window;
    delete window;
    return nullptr;
}

XL_EXPORT int xl_sciter_paint_directx(void *opaque, void *element, int mode, void **data, size_t *length)
{
    *data = nullptr;
    *length = 0;
    auto *window = static_cast<SciterWindow *>(opaque);
    auto *target = static_cast<SciterDomHandle *>(element);
    if (!window) return XL_SCITER_CLOSED;
    if (target && target->ops != window->ops->dom) return XL_SCITER_WRONG_ENGINE;
    if (mode < 0 || mode > 2) return XL_SCITER_BAD_INPUT;
    return window->ops->paint_directx(window->object, target, mode, data, length);
}

XL_EXPORT void *xl_sciter_open_child(const char *engine, int legacy, void *parent, int width, int height, int default_proc)
{
    if (!engine || !*engine || !parent || width < 1 || height < 1 || sciter_active_callbacks) return nullptr;
    if (default_proc && !legacy) return nullptr;
    const SciterOperations *ops = legacy ? &legacy_sciter : &standard_sciter;
    auto *window = new (std::nothrow) SciterWindow{ops, nullptr};
    if (!window) return nullptr;
    window->object = ops->open_child(engine, parent, width, height, default_proc != 0);
    if (window->object) return window;
    delete window;
    return nullptr;
}

XL_EXPORT void xl_sciter_close(void *opaque)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    if (!window) return;
    window->ops->close(window->object);
    delete window;
}

XL_EXPORT int xl_sciter_html(void *opaque, const char *html)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window->ops->html(window->object, html);
}

XL_EXPORT int xl_sciter_eval_integer(void *opaque, const char *source, int *result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window->ops->eval(window->object, source, result);
}

XL_EXPORT void xl_sciter_show(void *opaque)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    window->ops->show(window->object);
}

XL_EXPORT void xl_sciter_run(void *opaque)
{
    xl_sciter_run_checked(opaque);
}

XL_EXPORT int xl_sciter_pump_messages(void *opaque, unsigned limit, unsigned *dispatched, int *quit)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    if (!dispatched || !quit) return XL_SCITER_BAD_INPUT;
    *dispatched = 0;
    *quit = 0;
    if (!window) return XL_SCITER_CLOSED;
    if (!limit) return XL_SCITER_BAD_INPUT;
    return window->ops->pump(window->object, limit, dispatched, quit);
}

XL_EXPORT int xl_sciter_window_factory(void *opaque, int writing, xl_sciter_factory_visitor visit, void *user)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    if (!window) return XL_SCITER_CLOSED;
    if (!visit || (writing != 0 && writing != 1)) return XL_SCITER_BAD_INPUT;
    return window->ops->factory(window->object, writing != 0, visit, user);
}

XL_EXPORT void *xl_sciter_factory_handle(const xl_sciter_factory_view *view)
{
    return view ? view->object : nullptr;
}

XL_EXPORT int xl_sciter_factory_dpi(const xl_sciter_factory_view *view, double *x, double *y)
{
    if (!x || !y) return XL_SCITER_BAD_INPUT;
    *x = *y = 0;
    if (!view || !view->object || view->writing) return XL_SCITER_BAD_INPUT;
#ifdef _WIN32
    float dx = 0, dy = 0;
    static_cast<ID2D1Factory *>(view->object)->GetDesktopDpi(&dx, &dy);
    *x = dx;
    *y = dy;
    return 0;
#else
    return XL_SCITER_UNSUPPORTED;
#endif
}

#ifdef _WIN32
static int system_fonts(const xl_sciter_factory_view *view, unsigned *count,
                        const wchar_t *name, int *found)
{
    auto *factory = static_cast<IDWriteFactory *>(view->object);
    IDWriteFontCollection *fonts = nullptr;
    HRESULT status = factory->GetSystemFontCollection(&fonts);
    if (!fonts) return XL_SCITER_REJECTED;
    if (SUCCEEDED(status)) {
        if (count) *count = fonts->GetFontFamilyCount();
        else {
            UINT32 index = 0;
            BOOL exists = FALSE;
            status = fonts->FindFamilyName(name, &index, &exists);
            if (SUCCEEDED(status)) *found = exists != FALSE;
        }
    }
    fonts->Release();
    return SUCCEEDED(status) ? 0 : XL_SCITER_REJECTED;
}
#endif

XL_EXPORT int xl_sciter_factory_fonts(const xl_sciter_factory_view *view, unsigned *count)
{
    if (!count) return XL_SCITER_BAD_INPUT;
    *count = 0;
    if (!view || !view->object || !view->writing) return XL_SCITER_BAD_INPUT;
#ifdef _WIN32
    return system_fonts(view, count, nullptr, nullptr);
#else
    return XL_SCITER_UNSUPPORTED;
#endif
}

XL_EXPORT int xl_sciter_factory_has_font(const xl_sciter_factory_view *view, const char *name,
                                        size_t size, int *found)
{
    if (!found) return XL_SCITER_BAD_INPUT;
    *found = 0;
    if (!view || !view->object || !view->writing || !name || !size) return XL_SCITER_BAD_INPUT;
#ifdef _WIN32
    if (size > INT_MAX || std::memchr(name, 0, size)) return XL_SCITER_BAD_INPUT;
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, static_cast<int>(size), nullptr, 0);
    if (!n) return XL_SCITER_BAD_INPUT;
    std::unique_ptr<wchar_t[]> wide(new (std::nothrow) wchar_t[static_cast<size_t>(n) + 1]);
    if (!wide) return XL_SCITER_NO_MEMORY;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, static_cast<int>(size), wide.get(), n))
        return XL_SCITER_BAD_INPUT;
    wide[n] = 0;
    return system_fonts(view, nullptr, wide.get(), found);
#else
    return XL_SCITER_UNSUPPORTED;
#endif
}

XL_EXPORT int xl_sciter_render_d2d(void *opaque, void *target)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->render_d2d(window->object, target) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_run_checked(void *opaque)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->run(window->object) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_load_file(void *opaque, const char *path, size_t length)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->load_file(window->object, path, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_load_html(void *opaque, const char *data, size_t length,
                                          const char *base_url, size_t base_length, int has_base)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->load_html(window->object, data, length, base_url, base_length, has_base != 0)
                  : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_set_home_url(void *opaque, const char *url, size_t length)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->set_home_url(window->object, url, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_master_css(const char *engine, int legacy, const char *css, size_t length, int append)
{
    const SciterOperations &ops = legacy ? legacy_sciter : standard_sciter;
    return ops.master_css(engine, css, length, append != 0);
}

XL_EXPORT int xl_sciter_window_set_css(void *opaque, const char *data, size_t length,
                                       const char *base_url, size_t base_length,
                                       const char *media, size_t media_length, unsigned selectors)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->set_css(window->object, data, length, base_url, base_length,
                                          media, media_length, selectors) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_set_media_type(void *opaque, const char *media, size_t length)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->set_media_type(window->object, media, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_set_media_vars(void *opaque, void *vars)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    auto *value = static_cast<SciterValue *>(vars);
    if (!window || !value) return XL_SCITER_CLOSED;
    if (window->ops != value->ops) return XL_SCITER_WRONG_ENGINE;
    return window->ops->set_media_vars(window->object, value);
}

XL_EXPORT int xl_sciter_window_set_option(void *opaque, unsigned option, uintptr_t value, int engine_wide)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->set_option(window->object, option, value, engine_wide != 0)
                  : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_get_ppi(void *opaque, unsigned *x, unsigned *y)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *x = 0;
    *y = 0;
    return window ? window->ops->get_ppi(window->object, x, y) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_min_width(void *opaque, unsigned *width)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *width = 0;
    return window ? window->ops->min_width(window->object, width) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_min_height(void *opaque, unsigned width, unsigned *height)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *height = 0;
    return window ? window->ops->min_height(window->object, width, height) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_engine_version(void *opaque, xl_sciter_engine_version *version)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *version = {};
    return window ? window->ops->engine_version(window->object, version) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_debug(void *opaque, unsigned capacity)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->debug(window->object, capacity) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_debug_status(void *opaque, unsigned *queued, uint64_t *dropped, int *active)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *queued = 0;
    *dropped = 0;
    *active = 0;
    return window ? window->ops->debug_status(window->object, queued, dropped, active) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_next_debug(void *opaque, unsigned *source, unsigned *severity, void **data, size_t *length)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *source = 0;
    *severity = 0;
    *data = nullptr;
    *length = 0;
    return window ? window->ops->next_debug(window->object, source, severity, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_host_attached(void *opaque, int *attached)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *attached = 0;
    return window ? window->ops->host_attached(window->object, attached) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_atom(void *opaque, const char *name, size_t length, uint64_t *atom)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *atom = 0;
    return window ? window->ops->atom(window->object, name, length, atom) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_set_global_integers(void *opaque, const int *items, int count,
                                             const char *name, size_t length)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->global_integers(window->object, items, count, name, length, false)
                  : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_release_global_asset(void *opaque, const char *name, size_t length)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    return window ? window->ops->global_integers(window->object, nullptr, 0, name, length, true)
                  : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_atom_name(void *opaque, uint64_t atom, void **data, size_t *length)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *data = nullptr;
    *length = 0;
    return window ? window->ops->atom_name(window->object, atom, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_set_variable(void *opaque, const char *name, size_t length, void *handle)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    auto *value = static_cast<SciterValue *>(handle);
    if (!window || !value) return XL_SCITER_CLOSED;
    if (value->ops != window->ops) return XL_SCITER_WRONG_ENGINE;
    return window->ops->set_variable(window->object, name, length, value);
}

XL_EXPORT int xl_sciter_script(void *opaque, void *element, int mode, const char *text, size_t length,
                               void *arguments, void **result)
{
    *result = nullptr;
    auto *window = static_cast<SciterWindow *>(opaque);
    auto *target = static_cast<SciterDomHandle *>(element);
    auto *args = static_cast<SciterValue *>(arguments);
    if (mode < 0 || mode > 3 || (mode == 3 && args)) return XL_SCITER_BAD_INPUT;
    if (mode == 0 ? !window : !target) return XL_SCITER_CLOSED;
    if (target && window) return XL_SCITER_BAD_INPUT;
    const auto *engine = window ? window->ops : target->ops->events->engine;
    if (args && args->ops != engine) return XL_SCITER_WRONG_ENGINE;
    SciterValue *returned = nullptr;
    int status = engine->script(window ? window->object : nullptr, target, mode, text, length, args, &returned);
    *result = returned;
    return status;
}

XL_EXPORT int xl_sciter_window_get_variable(void *opaque, const char *name, size_t length, void **result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    SciterValue *value = nullptr;
    int status = window ? window->ops->get_variable(window->object, name, length, &value) : XL_SCITER_CLOSED;
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_window_get_state(void *opaque, intptr_t *state)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *state = 0;
    return window ? window->ops->get_state(window->object, state) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_set_state(void *opaque, unsigned state, intptr_t *result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *result = 0;
    return window ? window->ops->set_state(window->object, state, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_activate(void *opaque, int bring_to_front, intptr_t *result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *result = 0;
    return window ? window->ops->activate(window->object, bring_to_front != 0, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_get_placement(void *opaque, xl_sciter_placement *placement)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *placement = {};
    return window ? window->ops->get_placement(window->object, placement) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_window_set_placement(void *opaque, int x, int y, int width, int height,
                                             unsigned fields, intptr_t *result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    *result = 0;
    return window ? window->ops->set_placement(window->object, x, y, width, height, fields, result)
                  : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_eval_value(void *opaque, const char *source, size_t length, void **result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    SciterValue *value = nullptr;
    int status = window ? window->ops->eval_value(window->object, source, length, &value)
                        : XL_SCITER_CLOSED;
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_new_value(void *opaque, void **result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    SciterValue *value = nullptr;
    int status = window ? window->ops->new_value(window->object, &value) : XL_SCITER_CLOSED;
    *result = value;
    return status;
}

XL_EXPORT void xl_sciter_value_close(void *opaque)
{
    auto *value = static_cast<SciterValue *>(opaque);
    if (value) value->ops->value_close(value);
}

XL_EXPORT int xl_sciter_value_type(void *opaque, unsigned *type, unsigned *units)
{
    auto *value = static_cast<SciterValue *>(opaque);
    *type = 0;
    *units = 0;
    return value ? value->ops->value_type(value, type, units) : XL_SCITER_CLOSED;
}

template<auto operation, typename Result>
int get_value(void *opaque, Result *result)
{
    auto *value = static_cast<SciterValue *>(opaque);
    *result = {};
    return value ? (value->ops->*operation)(value, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_int(void *opaque, int *result)
{
    return get_value<&SciterOperations::value_int>(opaque, result);
}

XL_EXPORT int xl_sciter_value_int64(void *opaque, int64_t *result)
{
    return get_value<&SciterOperations::value_int64>(opaque, result);
}

XL_EXPORT int xl_sciter_value_float(void *opaque, double *result)
{
    return get_value<&SciterOperations::value_float>(opaque, result);
}

XL_EXPORT int xl_sciter_value_text(void *opaque, void **data, size_t *length)
{
    auto *value = static_cast<SciterValue *>(opaque);
    *data = nullptr;
    *length = 0;
    return value ? value->ops->value_text(value, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_bytes(void *opaque, void **data, size_t *length)
{
    auto *value = static_cast<SciterValue *>(opaque);
    *data = nullptr;
    *length = 0;
    return value ? value->ops->value_bytes(value, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_set_bytes(void *opaque, const char *data, size_t length, unsigned units)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? value->ops->value_set_bytes(value, data, length, units) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_count(void *opaque, int *result)
{
    return get_value<&SciterOperations::value_count>(opaque, result);
}

template<auto operation>
int get_element(void *opaque, int index, void **result)
{
    auto *value = static_cast<SciterValue *>(opaque);
    SciterValue *element = nullptr;
    int status = value ? (value->ops->*operation)(value, index, &element) : XL_SCITER_CLOSED;
    *result = element;
    return status;
}

XL_EXPORT int xl_sciter_value_item(void *opaque, int index, void **result)
{
    return get_element<&SciterOperations::value_item>(opaque, index, result);
}

XL_EXPORT int xl_sciter_value_key(void *opaque, int index, void **result)
{
    return get_element<&SciterOperations::value_key>(opaque, index, result);
}

XL_EXPORT int xl_sciter_value_isolate(void *opaque)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? value->ops->value_isolate(value) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_reset(void *opaque)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? value->ops->value_reset(value) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_clone(void *opaque, void **result)
{
    auto *value = static_cast<SciterValue *>(opaque);
    SciterValue *clone = nullptr;
    int status = value ? value->ops->value_clone(value, &clone) : XL_SCITER_CLOSED;
    *result = clone;
    return status;
}

static bool matching_engines(const SciterValue *value, const SciterValue *other)
{
    return value->ops == other->ops;
}

XL_EXPORT int xl_sciter_value_compare(void *opaque, void *other)
{
    auto *value = static_cast<SciterValue *>(opaque);
    auto *peer = static_cast<SciterValue *>(other);
    if (!value || !peer) return XL_SCITER_CLOSED;
    if (!matching_engines(value, peer)) return XL_SCITER_WRONG_ENGINE;
    return value->ops->value_compare(value, peer);
}

template<auto operation, typename Number>
int set_number(void *opaque, Number number, unsigned type, unsigned units)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? (value->ops->*operation)(value, number, type, units) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_set_int(void *opaque, int number, unsigned type, unsigned units)
{
    return set_number<&SciterOperations::value_set_int>(opaque, number, type, units);
}

XL_EXPORT int xl_sciter_value_set_int64(void *opaque, int64_t number, unsigned type, unsigned units)
{
    return set_number<&SciterOperations::value_set_int64>(opaque, number, type, units);
}

XL_EXPORT int xl_sciter_value_set_float(void *opaque, double number, unsigned type, unsigned units)
{
    return set_number<&SciterOperations::value_set_float>(opaque, number, type, units);
}

XL_EXPORT int xl_sciter_value_set_text(void *opaque, const char *data, size_t length, unsigned units)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? value->ops->value_set_text(value, data, length, units) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_set_item(void *opaque, int index, void *item)
{
    auto *value = static_cast<SciterValue *>(opaque);
    auto *child = static_cast<SciterValue *>(item);
    if (!value || !child) return XL_SCITER_CLOSED;
    if (!matching_engines(value, child)) return XL_SCITER_WRONG_ENGINE;
    return value->ops->value_set_item(value, index, child);
}

XL_EXPORT int xl_sciter_value_lookup(void *opaque, void *key, void **result)
{
    auto *value = static_cast<SciterValue *>(opaque);
    auto *key_value = static_cast<SciterValue *>(key);
    *result = nullptr;
    if (!value || !key_value) return XL_SCITER_CLOSED;
    if (!matching_engines(value, key_value)) return XL_SCITER_WRONG_ENGINE;
    SciterValue *child = nullptr;
    int status = value->ops->value_lookup(value, key_value, &child);
    *result = child;
    return status;
}

XL_EXPORT int xl_sciter_value_set_key(void *opaque, void *key, void *item)
{
    auto *value = static_cast<SciterValue *>(opaque);
    auto *key_value = static_cast<SciterValue *>(key);
    auto *child = static_cast<SciterValue *>(item);
    if (!value || !key_value || !child) return XL_SCITER_CLOSED;
    if (!matching_engines(value, key_value) || !matching_engines(value, child))
        return XL_SCITER_WRONG_ENGINE;
    return value->ops->value_set_key(value, key_value, child);
}

XL_EXPORT int xl_sciter_value_to_string(void *opaque, unsigned mode)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? value->ops->value_to_string(value, mode) : XL_SCITER_CLOSED;
}

XL_EXPORT int64_t xl_sciter_value_from_string(void *opaque, const char *data, size_t length, unsigned mode)
{
    auto *value = static_cast<SciterValue *>(opaque);
    if (!value) return XL_SCITER_CLOSED;
    return value->ops->value_from_string(value, data, length, mode);
}

XL_EXPORT int xl_sciter_value_is_native_functor(void *opaque, int *result)
{
    return get_value<&SciterOperations::value_is_native_functor>(opaque, result);
}

XL_EXPORT int xl_sciter_value_invoke(void *opaque, void *arguments, void *receiver,
                                     const char *url, size_t url_length, int has_url, void **result)
{
    auto *value = static_cast<SciterValue *>(opaque);
    auto *args = static_cast<SciterValue *>(arguments);
    auto *self = static_cast<SciterValue *>(receiver);
    *result = nullptr;
    if (!value) return XL_SCITER_CLOSED;
    if ((args && !matching_engines(value, args)) || (self && !matching_engines(value, self)))
        return XL_SCITER_WRONG_ENGINE;
    SciterValue *returned = nullptr;
    int status = value->ops->value_invoke(value, args, self, url, url_length, has_url != 0, &returned);
    *result = returned;
    return status;
}

XL_EXPORT int xl_sciter_value_enumerate(void *opaque, xl_sciter_value_visitor visit, void *user)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? value->ops->value_enumerate(value, visit, user) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_view_type(const xl_sciter_value_view *view, unsigned *type, unsigned *units)
{
    *type = 0;
    *units = 0;
    return view ? view->ops->view_type(view, type, units) : XL_SCITER_BAD_INPUT;
}

template<auto operation, typename Result>
int get_view_number(const xl_sciter_value_view *view, Result *result)
{
    *result = {};
    return view ? (view->ops->*operation)(view, result) : XL_SCITER_BAD_INPUT;
}

XL_EXPORT int xl_sciter_view_int(const xl_sciter_value_view *view, int *result)
{
    return get_view_number<&SciterOperations::view_int>(view, result);
}

XL_EXPORT int xl_sciter_view_int64(const xl_sciter_value_view *view, int64_t *result)
{
    return get_view_number<&SciterOperations::view_int64>(view, result);
}

XL_EXPORT int xl_sciter_view_float(const xl_sciter_value_view *view, double *result)
{
    return get_view_number<&SciterOperations::view_float>(view, result);
}

template<auto operation>
int get_view_buffer(const xl_sciter_value_view *view, void **data, size_t *length)
{
    *data = nullptr;
    *length = 0;
    return view ? (view->ops->*operation)(view, data, length) : XL_SCITER_BAD_INPUT;
}

XL_EXPORT int xl_sciter_view_text(const xl_sciter_value_view *view, void **data, size_t *length)
{
    return get_view_buffer<&SciterOperations::view_text>(view, data, length);
}

XL_EXPORT int xl_sciter_view_bytes(const xl_sciter_value_view *view, void **data, size_t *length)
{
    return get_view_buffer<&SciterOperations::view_bytes>(view, data, length);
}

XL_EXPORT int xl_sciter_view_count(const xl_sciter_value_view *view, int *result)
{
    return get_view_number<&SciterOperations::view_count>(view, result);
}

XL_EXPORT int xl_sciter_view_copy(const xl_sciter_value_view *view, void **result)
{
    SciterValue *copy = nullptr;
    int status = view ? view->ops->view_copy(view, &copy) : XL_SCITER_BAD_INPUT;
    *result = copy;
    return status;
}

XL_EXPORT int xl_sciter_value_set_functor(void *opaque, xl_sciter_functor_invoke invoke,
                                          void *user, const xl_sciter_functor_owner *owner)
{
    auto *value = static_cast<SciterValue *>(opaque);
    return value ? value->ops->value_set_functor(value, invoke, user, owner, nullptr) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_set_functor_with_release(void *opaque, xl_sciter_functor_invoke invoke,
                                                       void *user, const xl_sciter_functor_owner *owner,
                                                       xl_sciter_functor_release release, void *release_user,
                                                       const xl_sciter_functor_owner *release_owner)
{
    auto *value = static_cast<SciterValue *>(opaque);
    if (!value) return XL_SCITER_CLOSED;
    if (!release) return value->ops->value_set_functor(value, invoke, user, owner, nullptr);
    if (!release_owner) return XL_SCITER_BAD_INPUT;
    SciterFunctorRelease hook{release, release_user, *release_owner};
    return value->ops->value_set_functor(value, invoke, user, owner, &hook);
}

XL_EXPORT unsigned xl_sciter_functor_count(const xl_sciter_functor_call *call)
{
    return call ? call->count : 0;
}

XL_EXPORT const xl_sciter_value_view *xl_sciter_functor_argument(const xl_sciter_functor_call *call,
                                                                  unsigned index)
{
    return call && index < call->count ? &call->args[index] : nullptr;
}

template<auto operation, typename Number>
int set_functor_number(xl_sciter_functor_call *call, Number number, unsigned type, unsigned units)
{
    return call ? (call->ops->*operation)(call, number, type, units) : XL_SCITER_BAD_INPUT;
}

XL_EXPORT int xl_sciter_functor_set_int(xl_sciter_functor_call *call, int number, unsigned type, unsigned units)
{
    return set_functor_number<&SciterOperations::functor_set_int>(call, number, type, units);
}

XL_EXPORT int xl_sciter_functor_set_int64(xl_sciter_functor_call *call, int64_t number,
                                         unsigned type, unsigned units)
{
    return set_functor_number<&SciterOperations::functor_set_int64>(call, number, type, units);
}

XL_EXPORT int xl_sciter_functor_set_float(xl_sciter_functor_call *call, double number, unsigned type, unsigned units)
{
    return set_functor_number<&SciterOperations::functor_set_float>(call, number, type, units);
}

XL_EXPORT int xl_sciter_functor_set_text(xl_sciter_functor_call *call, const char *data, size_t length,
                                        unsigned units)
{
    return call ? call->ops->functor_set_text(call, data, length, units) : XL_SCITER_BAD_INPUT;
}

XL_EXPORT int xl_sciter_functor_set_bytes(xl_sciter_functor_call *call, const char *data, size_t length,
                                         unsigned units)
{
    return call ? call->ops->functor_set_bytes(call, data, length, units) : XL_SCITER_BAD_INPUT;
}

XL_EXPORT int xl_sciter_functor_set_value(xl_sciter_functor_call *call, void *opaque)
{
    auto *value = static_cast<SciterValue *>(opaque);
    if (!call) return XL_SCITER_BAD_INPUT;
    if (!value) return XL_SCITER_CLOSED;
    if (call->ops != value->ops) return XL_SCITER_WRONG_ENGINE;
    return call->ops->functor_set_value(call, value);
}

XL_EXPORT void xl_sciter_free(void *data)
{
    std::free(data);
}

XL_EXPORT int xl_sciter_dom_root(void *window, void **result)
{
    auto *owner = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return owner ? owner->ops->dom->root(owner->object, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_focus(void *window, void **result)
{
    auto *owner = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return owner ? owner->ops->dom->focus(owner->object, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_find(void *window, int x, int y, void **result)
{
    auto *owner = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return owner ? owner->ops->dom->find(owner->object, x, y, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_by_uid(void *window, unsigned uid, void **result)
{
    auto *owner = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return owner ? owner->ops->dom->element_by_uid(owner->object, uid, result) : XL_SCITER_CLOSED;
}

XL_EXPORT void xl_sciter_dom_close(void *handle)
{
    auto *dom = static_cast<SciterDomHandle *>(handle);
    if (dom) dom->ops->close(handle);
}

XL_EXPORT int xl_sciter_dom_element_count(void *element, unsigned *result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return dom ? dom->ops->element_count(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_child(void *element, unsigned index, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return dom ? dom->ops->element_child(element, index, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_parent(void *element, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return dom ? dom->ops->element_parent(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_index(void *element, unsigned *result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return dom ? dom->ops->element_index(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_uid(void *element, unsigned *result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return dom ? dom->ops->element_uid(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_tag(void *element, void **data, size_t *length)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *data = nullptr;
    *length = 0;
    return dom ? dom->ops->element_tag(element, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_text(void *element, void **data, size_t *length)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *data = nullptr;
    *length = 0;
    return dom ? dom->ops->element_text(element, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_set_text(void *element, const char *data, size_t length)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->element_set_text(element, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_as_node(void *element, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return dom ? dom->ops->element_as_node(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_as_element(void *node, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = nullptr;
    return dom ? dom->ops->node_as_element(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_type(void *node, unsigned *result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = 0;
    return dom ? dom->ops->node_type(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_count(void *node, unsigned *result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = 0;
    return dom ? dom->ops->node_count(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_child(void *node, unsigned index, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = nullptr;
    return dom ? dom->ops->node_child(node, index, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_first(void *node, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = nullptr;
    return dom ? dom->ops->node_first(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_last(void *node, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = nullptr;
    return dom ? dom->ops->node_last(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_next(void *node, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = nullptr;
    return dom ? dom->ops->node_next(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_previous(void *node, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = nullptr;
    return dom ? dom->ops->node_previous(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_parent(void *node, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *result = nullptr;
    return dom ? dom->ops->node_parent(node, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_text(void *node, void **data, size_t *length)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    *data = nullptr;
    *length = 0;
    return dom ? dom->ops->node_text(node, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_node_set_text(void *node, const char *data, size_t length)
{
    auto *dom = static_cast<SciterDomHandle *>(node);
    return dom ? dom->ops->node_set_text(node, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_get_html(void *element, int outer, void **data, size_t *length)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *data = nullptr;
    *length = 0;
    return dom ? dom->ops->get_html(element, outer, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_set_html(void *element, const char *data, size_t length, unsigned where)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->set_html(element, data, length, where) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_attribute_count(void *element, unsigned *result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return dom ? dom->ops->attribute_count(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_attribute_name(void *element, unsigned index, void **data, size_t *length, int *present)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *data = nullptr;
    *length = 0;
    *present = 0;
    return dom ? dom->ops->attribute_name(element, index, data, length, present) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_attribute_value(void *element, unsigned index, void **data, size_t *length, int *present)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *data = nullptr;
    *length = 0;
    *present = 0;
    return dom ? dom->ops->attribute_value(element, index, data, length, present) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_attribute(void *element, const char *name, size_t name_length, void **data, size_t *length, int *present)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *data = nullptr;
    *length = 0;
    *present = 0;
    return dom ? dom->ops->attribute(element, name, name_length, data, length, present) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_set_attribute(void *element, const char *name, size_t name_length, const char *value, size_t value_length, int has_value)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->set_attribute(element, name, name_length, value, value_length, has_value) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_clear_attributes(void *element)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->clear_attributes(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_style(void *element, const char *name, size_t name_length, void **data, size_t *length, int *present)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *data = nullptr;
    *length = 0;
    *present = 0;
    return dom ? dom->ops->style(element, name, name_length, data, length, present) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_set_style(void *element, const char *name, size_t name_length, const char *value, size_t value_length, int has_value)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->set_style(element, name, name_length, value, value_length, has_value) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_sort(void *element, unsigned first, unsigned end, xl_sciter_element_comparator compare, void *user)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->sort(element, first, end, compare, user) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_show_popup(void *popup, void *anchor, unsigned placement)
{
    auto *wrapped = static_cast<SciterDomHandle *>(popup);
    auto *other = static_cast<SciterDomHandle *>(anchor);
    if (!wrapped || !other) return XL_SCITER_CLOSED;
    if (wrapped->ops != other->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped->ops->show_popup(popup, anchor, placement);
}

XL_EXPORT int xl_sciter_dom_show_popup_at(void *popup, int x, int y, unsigned placement)
{
    auto *wrapped = static_cast<SciterDomHandle *>(popup);
    return wrapped ? wrapped->ops->show_popup_at(popup, x, y, placement) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_hide_popup(void *element)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->hide_popup(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_swap(void *element, void *peer)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *other = static_cast<SciterDomHandle *>(peer);
    if (!wrapped || !other) return XL_SCITER_CLOSED;
    if (wrapped->ops != other->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped->ops->swap(element, peer);
}

XL_EXPORT int xl_sciter_dom_select_w(void *element, const char *selector, size_t length, xl_sciter_element_visitor visit, void *user)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->select_w(element, selector, length, visit, user) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_select_n(void *element, const char *selector, size_t length, xl_sciter_element_visitor visit, void *user)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->select_n(element, selector, length, visit, user) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_select_parent_w(void *element, const char *selector, size_t length, unsigned depth, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return dom ? dom->ops->select_parent_w(element, selector, length, depth, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_select_parent_n(void *element, const char *selector, size_t length, unsigned depth, void **result)
{
    auto *dom = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return dom ? dom->ops->select_parent_n(element, selector, length, depth, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_view_uid(const xl_sciter_element_view *view, unsigned *result)
{
    *result = 0;
    return view ? view->ops->view_uid(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_view_count(const xl_sciter_element_view *view, unsigned *result)
{
    *result = 0;
    return view ? view->ops->view_count(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_view_tag(const xl_sciter_element_view *view, void **data, size_t *length)
{
    *data = nullptr;
    *length = 0;
    return view ? view->ops->view_tag(view, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_view_text(const xl_sciter_element_view *view, void **data, size_t *length)
{
    *data = nullptr;
    *length = 0;
    return view ? view->ops->view_text(view, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_view_attribute(const xl_sciter_element_view *view, const char *name, size_t name_length, void **data, size_t *length, int *present)
{
    *data = nullptr;
    *length = 0;
    *present = 0;
    return view ? view->ops->view_attribute(view, name, name_length, data, length, present) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_view_retain(const xl_sciter_element_view *view, void **result)
{
    *result = nullptr;
    return view ? view->ops->view_retain(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_create_element(void *window, const char *tag, size_t tag_length, const char *text, size_t text_length, int has_text, void **result)
{
    auto *wrapped = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return wrapped ? wrapped->ops->dom->create_element(wrapped->object, tag, tag_length, text, text_length, has_text, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_clone_element(void *element, void **result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return wrapped ? wrapped->ops->clone_element(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_insert_element(void *element, void *parent, unsigned index)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *other = static_cast<SciterDomHandle *>(parent);
    if (!wrapped || !other) return XL_SCITER_CLOSED;
    if (wrapped->ops != other->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped->ops->insert_element(element, parent, index);
}

XL_EXPORT int xl_sciter_dom_detach_element(void *element)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->detach_element(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_delete_element(void *element)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->delete_element(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_create_text_node(void *window, const char *text, size_t length, void **result)
{
    auto *wrapped = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return wrapped ? wrapped->ops->dom->create_text_node(wrapped->object, text, length, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_create_comment_node(void *window, const char *text, size_t length, void **result)
{
    auto *wrapped = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return wrapped ? wrapped->ops->dom->create_comment_node(wrapped->object, text, length, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_insert_node(void *node, unsigned where, void *child)
{
    auto *wrapped = static_cast<SciterDomHandle *>(node);
    auto *other = static_cast<SciterDomHandle *>(child);
    if (!wrapped || !other) return XL_SCITER_CLOSED;
    if (wrapped->ops != other->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped->ops->insert_node(node, where, child);
}

XL_EXPORT int xl_sciter_dom_remove_node(void *node, int finalize)
{
    auto *wrapped = static_cast<SciterDomHandle *>(node);
    return wrapped ? wrapped->ops->remove_node(node, finalize) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_engine_class_name(void *window, void **result, size_t *length)
{
    if (!result || !length) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    *length = 0;
    auto *owner = static_cast<SciterWindow *>(window);
    return owner ? owner->ops->dom->class_name(owner->object, result, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_graphics_caps(void *window, unsigned *result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = 0;
    auto *owner = static_cast<SciterWindow *>(window);
    return owner ? owner->ops->dom->graphics_caps(owner->object, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_update_window(void *window)
{
    auto *owner = static_cast<SciterWindow *>(window);
    return owner ? owner->ops->dom->update_window(owner->object) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_type_name(void *element, void **result, size_t *length)
{
    if (!result || !length) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    *length = 0;
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->type_name(element, result, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_combine_url(void *element, const char *input, size_t size, unsigned capacity, void **result, size_t *length)
{
    if (!result || !length) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    *length = 0;
    auto *dom = static_cast<SciterDomHandle *>(element);
    return dom ? dom->ops->combine_url(element, input, size, capacity, result, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_wrap(void *source, int node, void **result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    auto *wrapped = static_cast<SciterDomHandle *>(source);
    if (!wrapped) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    auto wrap = node ? wrapped->ops->node_wrap : wrapped->ops->element_wrap;
    int status = wrap(source, &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_dom_unwrap(void *source, int node, void **result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    auto *value = static_cast<SciterValue *>(source);
    if (!value) return XL_SCITER_CLOSED;
    const auto *ops = value->ops->dom;
    return node ? ops->node_unwrap(value, result) : ops->element_unwrap(value, result);
}

XL_EXPORT int xl_sciter_dom_asset(void *element, const char *name, size_t length, void **result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    if (!wrapped) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    int status = wrapped->ops->element_asset(element, name, length, &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_dom_expando(void *element, int force, void **result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    if (!wrapped) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    int status = wrapped->ops->element_expando(element, force, &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_view_expando(void *opaque, void **result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    auto *window = static_cast<SciterWindow *>(opaque);
    if (!window) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    int status = window->ops->dom->view_expando(window->object, &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_dom_behavior_click(void *element)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->behavior_click(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_behavior_empty(void *element, int *result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = 0;
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->behavior_empty(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_behavior_get(void *element, void **result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    if (!wrapped) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    int status = wrapped->ops->behavior_get(element, &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_dom_behavior_set(void *element, void *source)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *value = static_cast<SciterValue *>(source);
    if (!wrapped || !value) return XL_SCITER_CLOSED;
    if (wrapped->ops->events->engine != value->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped->ops->behavior_set(element, value);
}

XL_EXPORT int xl_sciter_dom_control_type(void *element, unsigned *result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = 0;
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->control_type(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_control_get(void *element, void **result)
{
    if (!result) return XL_SCITER_BAD_INPUT;
    *result = nullptr;
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    if (!wrapped) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    int status = wrapped->ops->control_get(element, &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_dom_control_set(void *element, void *source)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *value = static_cast<SciterValue *>(source);
    if (!wrapped || !value) return XL_SCITER_CLOSED;
    if (wrapped->ops->events->engine != value->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped->ops->control_set(element, value);
}

XL_EXPORT int xl_sciter_dom_element_state(void *element, unsigned *result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return wrapped ? wrapped->ops->element_state(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_set_state(void *element, unsigned set, unsigned clear, int update)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_set_state(element, set, clear, update) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_visible(void *element, int *result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return wrapped ? wrapped->ops->element_visible(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_enabled(void *element, int *result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return wrapped ? wrapped->ops->element_enabled(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_location(void *element, unsigned area, xl_sciter_element_rect *result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = {};
    return wrapped ? wrapped->ops->element_location(element, area, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_intrinsic_widths(void *element, int *minimum, int *maximum)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *minimum = 0;
    *maximum = 0;
    return wrapped ? wrapped->ops->element_intrinsic_widths(element, minimum, maximum) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_intrinsic_height(void *element, int for_width, int *result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = 0;
    return wrapped ? wrapped->ops->element_intrinsic_height(element, for_width, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_update(void *element, int render_now)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_update(element, render_now) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_refresh(void *element, const xl_sciter_element_rect *area)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_refresh(element, area) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_scroll_info(void *element, xl_sciter_scroll_info *result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = {};
    return wrapped ? wrapped->ops->element_scroll_info(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_set_scroll_position(void *element, int x, int y, int smooth)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_set_scroll_position(element, x, y, smooth) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_scroll_to_view(void *element, unsigned flags)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_scroll_to_view(element, flags) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_set_capture(void *element)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_set_capture(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_release_capture(void *element)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_release_capture(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_native_window(void *element, int root_window, void **result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return wrapped ? wrapped->ops->element_native_window(element, root_window, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_element_attach_window(void *element, void *child)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->element_attach_window(element, child) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_get_highlighted(void *window, void **result)
{
    auto *wrapped = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return wrapped ? wrapped->ops->dom->get_highlighted(wrapped->object, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_dom_set_highlighted(void *window, void *element)
{
    auto *wrapped = static_cast<SciterWindow *>(window);
    if (!wrapped) return XL_SCITER_CLOSED;
    auto *target = static_cast<SciterDomHandle *>(element);
    if (target && target->ops != wrapped->ops->dom) return XL_SCITER_WRONG_ENGINE;
    return wrapped->ops->dom->set_highlighted(wrapped->object, element);
}

#include "sciter_event_exports.inc"
