#include "sciter_adapter.h"
#include "../include/sciter_binding_abi.h"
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
