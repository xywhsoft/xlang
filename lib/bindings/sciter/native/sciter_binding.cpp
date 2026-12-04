#include "sciter_adapter.h"
#include "../include/sciter_binding_abi.h"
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
    auto *window = static_cast<SciterWindow *>(opaque);
    window->ops->run(window->object);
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

XL_EXPORT void xl_sciter_free(void *data)
{
    std::free(data);
}
