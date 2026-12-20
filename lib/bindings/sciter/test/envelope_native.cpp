#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
int cleared, holds, releases;
bool reject_wrap, reject_read, reject_hold, foreign;
Window *owner;
int target;

UINT SCAPI init(VALUE *out)
{
    *out = {};
    return HV_OK;
}

UINT SCAPI clear(VALUE *data)
{
    ++cleared;
    *data = {};
    return HV_OK;
}

UINT SCAPI wrap_element(VALUE *out, HELEMENT element)
{
    assert(element == reinterpret_cast<HELEMENT>(&target));
    out->t = T_INT;
    out->d = 42;
    return reject_wrap ? SCDOM_OPERATION_FAILED : SCDOM_OK;
}

UINT SCAPI unwrap_element(const VALUE *in, HELEMENT *element)
{
    assert(in->d == 42);
    *element = reinterpret_cast<HELEMENT>(&target);
    return reject_read ? SCDOM_OPERATION_FAILED : SCDOM_OK;
}

SCDOM_RESULT SCAPI hold(HELEMENT)
{
    if (reject_hold) return SCDOM_INVALID_HANDLE;
    ++holds;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI release(HELEMENT)
{
    ++releases;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI get_window(HELEMENT, HWINDOW *out, SBOOL root)
{
    assert(root);
    *out = foreign ? reinterpret_cast<HWINDOW>(&target) : owner->handle;
    return SCDOM_OK;
}

SBOOL SCAPI no_view(HWINDOW, VALUE *out)
{
    out->t = T_INT;
    return false;
}
}

int main()
{
    ISciterAPI api{};
    Window window{};
    owner = &window;
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(owner);
    api.ValueInit = init;
    api.ValueClear = clear;
    api.Sciter_UseElement = hold;
    api.Sciter_UnuseElement = release;
    api.SciterGetElementHwnd = get_window;
    auto *field = new DomHandle(owner, &target, true);
    SciterValue *value = nullptr;
    void *copy = nullptr;
    const auto &ops = dom_operations;
    assert(ops.element_wrap(field, &value) == XL_SCITER_UNSUPPORTED);
    assert(ops.element_expando(field, 1, &value) == XL_SCITER_UNSUPPORTED);
    assert(ops.view_expando(owner, &value) == XL_SCITER_UNSUPPORTED);
    api.SciterGetViewExpando = no_view;
    assert(ops.view_expando(owner, &value) == XL_SCITER_REJECTED && !value && cleared == 1);
    api.SciterElementWrap = wrap_element;
    reject_wrap = true;
    assert(ops.element_wrap(field, &value) == SCDOM_OPERATION_FAILED && !value && cleared == 2);
    reject_wrap = false;
    assert(ops.element_wrap(field, &value) == SCDOM_OK && value);
    assert(ops.element_unwrap(value, &copy) == XL_SCITER_UNSUPPORTED);
    assert(ops.node_unwrap(value, &copy) == XL_SCITER_UNSUPPORTED);
    api.SciterElementUnwrap = unwrap_element;
    reject_read = true;
    assert(ops.element_unwrap(value, &copy) == SCDOM_OPERATION_FAILED && !copy && !holds);
    reject_read = false;
    reject_hold = true;
    assert(ops.element_unwrap(value, &copy) == SCDOM_INVALID_HANDLE && !copy && !holds && !releases);
    reject_hold = false;
    foreign = true;
    assert(ops.element_unwrap(value, &copy) == SCDOM_INVALID_PARAMETER && !copy);
    assert(holds == 1 && releases == 1);
    foreign = false;
    assert(!ops.element_unwrap(value, &copy) && copy && holds == 2);
    close_value(value);
    dom_close(field);
    assert(cleared == 3 && releases == 2);
    assert(dom_handle(copy)->native == &target);
    dom_close(copy);
    assert(releases == 3 && !window.values && !window.dom_handles);
    std::puts("Sciter DOM value lifetime ok");
}
