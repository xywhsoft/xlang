#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
int cleared, released, written;
bool reject_copy, close_during_get;
Window *owner;
DomHandle *field;
SciterValue *source;

UINT SCAPI init(VALUE *out)
{
    *out = {};
    return HV_OK;
}

UINT SCAPI clear(VALUE *value)
{
    ++cleared;
    *value = {};
    return HV_OK;
}

UINT SCAPI copy(VALUE *to, const VALUE *from)
{
    if (reject_copy) return HV_INCOMPATIBLE_TYPE;
    *to = *from;
    return HV_OK;
}

SCDOM_RESULT SCAPI unuse(HELEMENT)
{
    ++released;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI type_error(HELEMENT, UINT *type)
{
    *type = CTL_EDIT;
    return SCDOM_OPERATION_FAILED;
}

SCDOM_RESULT SCAPI read_field(HELEMENT, VALUE *out)
{
    out->t = T_INT;
    out->d = 7;
    if (!close_during_get) return SCDOM_OPERATION_FAILED;
    owner->handle = nullptr;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI write_field(HELEMENT, const VALUE *input)
{
    ++written;
    auto *value = static_cast<Value *>(source);
    assert(input != &value->data && input->d == 7);
    dom_close(field);
    close_value(source);
    assert(value->delete_pending && !released);
    assert(dom_control_set(field, source) == XL_SCITER_CLOSED);
    assert(input->d == 7);
    return SCDOM_INVALID_PARAMETER;
}
}

int main()
{
    ISciterAPI api{};
    api.ValueInit = init;
    api.ValueClear = clear;
    api.ValueCopy = copy;
    api.Sciter_UnuseElement = unuse;
    Window window{};
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(&window);
    owner = &window;
    field = new DomHandle(owner, owner, true);
    SciterValue *output = nullptr;
    unsigned type = 0;
    assert(dom_control_type(field, &type) == XL_SCITER_UNSUPPORTED);
    assert(dom_control_get(field, &output) == XL_SCITER_UNSUPPORTED);
    api.SciterControlGetType = type_error;
    api.SciterGetValue = read_field;
    assert(dom_control_type(field, &type) == SCDOM_OPERATION_FAILED && !type);
    assert(dom_control_get(field, &output) == SCDOM_OPERATION_FAILED);
    assert(!output && !window.values && cleared == 1);
    close_during_get = true;
    assert(dom_control_get(field, &output) == XL_SCITER_CLOSED);
    assert(!output && !window.values && cleared == 2);
    window.handle = reinterpret_cast<HWINDOW>(&window);
    assert(!create_value(owner, &source, [](VALUE *out) {
        out->t = T_INT;
        out->d = 7;
        return HV_OK;
    }));
    assert(dom_control_set(field, source) == XL_SCITER_UNSUPPORTED);
    api.SciterSetValue = write_field;
    reject_copy = true;
    assert(dom_control_set(field, source) == HV_INCOMPATIBLE_TYPE);
    assert(!written && !released && cleared == 3);
    reject_copy = false;
    assert(dom_control_set(field, source) == SCDOM_INVALID_PARAMETER);
    assert(written == 1 && released == 1 && cleared == 5);
    assert(!window.dom_handles && !window.values && !window.active_calls && !window.dom_calls);
    std::puts("Sciter control ownership ok");
}
