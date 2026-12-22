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

SCDOM_RESULT SCAPI method(HELEMENT, METHOD_PARAMS *input)
{
    switch (input->methodID) {
    case DO_CLICK:
        return SCDOM_OK_NOT_HANDLED;
    case IS_EMPTY:
        reinterpret_cast<IS_EMPTY_PARAMS *>(input)->is_empty = 1;
        return SCDOM_OPERATION_FAILED;
    case GET_VALUE: {
        auto *reg = &reinterpret_cast<BehaviorValue *>(input)->val;
        reg->t = T_INT;
        reg->d = 42;
        if (!close_during_get) return SCDOM_OPERATION_FAILED;
        owner->handle = nullptr;
        return SCDOM_OK;
    }
    case SET_VALUE:
        return write_field(nullptr, &reinterpret_cast<BehaviorValue *>(input)->val);
    default:
        return SCDOM_INVALID_PARAMETER;
    }
}

#ifdef XL_SCITER_TEST_STANDARD
SCDOM_RESULT SCAPI forward_frame(HELEMENT element, UINT command, UINT_PTR reason)
{
    assert(element == reinterpret_cast<HELEMENT>(owner));
    assert(command == 0x1234 && reason == UINT64_C(0x100000004));
    return SCDOM_OPERATION_FAILED;
}

SCDOM_RESULT SCAPI close_in_paint(HELEMENT)
{
    dom_close(field);
    assert(!released && owner->dom_calls);
    return SCDOM_OK_NOT_HANDLED;
}
#endif

SBOOL SCAPI replace_sheet(LPCBYTE data, UINT length)
{
    assert(data && length == 3 && !std::memcmp(data, "a\0b", 3));
    return 1;
}

SBOOL SCAPI append_sheet(LPCBYTE data, UINT length)
{
    assert(data && !length);
    return 0;
}

void verify_master_css(ISciterAPI &api)
{
    assert(master_css(nullptr, "", 0, false) == XL_SCITER_BAD_INPUT);
    assert(master_css("", "", 0, false) == XL_SCITER_BAD_INPUT);
    assert(master_css("unused", nullptr, 1, false) == XL_SCITER_BAD_INPUT);
    assert(master_css("unused", "", SIZE_MAX, true) == XL_SCITER_BAD_INPUT);
    ++sciter_active_callbacks;
    assert(master_css("unused", "", 0, true) == XL_SCITER_BUSY);
    --sciter_active_callbacks;
    assert(apply_master_css(&api, "", 0, false) == XL_SCITER_UNSUPPORTED);
    assert(apply_master_css(&api, "", 0, true) == XL_SCITER_UNSUPPORTED);
    api.SciterSetMasterCSS = replace_sheet;
    api.SciterAppendMasterCSS = append_sheet;
    assert(apply_master_css(&api, "a\0b", 3, false) == HV_OK);
    assert(apply_master_css(&api, nullptr, 0, true) == XL_SCITER_REJECTED);
}

void verify_frame_requests(Window& window, ISciterAPI& api)
{
    released = 0;
    field = new DomHandle(owner, owner, true);
    assert(event_request_frame(field, 0, 0) == XL_SCITER_UNSUPPORTED);
    assert(event_request_paint(field) == XL_SCITER_UNSUPPORTED);
    window.sorting = true;
    assert(event_request_frame(field, 0, 0) == XL_SCITER_BUSY);
    assert(event_request_paint(field) == XL_SCITER_BUSY);
    window.sorting = false;
#ifdef XL_SCITER_TEST_STANDARD
    api.SciterRequestAnimationFrameEvent = forward_frame;
    api.SciterRequestPaint = close_in_paint;
    assert(event_request_frame(field, 0x1234, UINT64_C(0x100000004)) == SCDOM_OPERATION_FAILED);
    assert(event_request_paint(field) == SCDOM_OK_NOT_HANDLED);
#else
    (void)api;
    dom_close(field);
#endif
    assert(released == 1 && !window.dom_handles && !window.active_calls && !window.dom_calls);
}

void verify_methods(Window& window, ISciterAPI& api)
{
    cleared = released = written = 0;
    close_during_get = false;
    field = new DomHandle(owner, owner, true);
    int empty = 0;
    SciterValue *output = nullptr;
    assert(dom_behavior_click(field) == XL_SCITER_UNSUPPORTED);
    assert(dom_behavior_empty(field, &empty) == XL_SCITER_UNSUPPORTED);
    assert(dom_behavior_get(field, &output) == XL_SCITER_UNSUPPORTED);
    api.SciterCallBehaviorMethod = method;
    assert(dom_behavior_click(field) == SCDOM_OK_NOT_HANDLED);
    assert(dom_behavior_empty(field, &empty) == SCDOM_OPERATION_FAILED && !empty);
    assert(dom_behavior_get(field, &output) == SCDOM_OPERATION_FAILED);
    assert(!output && !window.values && cleared == 1);
    close_during_get = true;
    assert(dom_behavior_get(field, &output) == XL_SCITER_CLOSED);
    assert(!output && !window.values && cleared == 2);
    window.handle = reinterpret_cast<HWINDOW>(&window);

    assert(!create_value(owner, &source, [](VALUE *out) {
        out->t = T_INT;
        out->d = 7;
        return HV_OK;
    }));
    reject_copy = true;
    assert(dom_behavior_set(field, source) == HV_INCOMPATIBLE_TYPE);
    assert(!written && !released && cleared == 3);
    reject_copy = false;
    assert(dom_behavior_set(field, source) == SCDOM_INVALID_PARAMETER);
    assert(written == 1 && released == 1 && cleared == 5);
    assert(!window.dom_handles && !window.values && !window.active_calls && !window.dom_calls);
}
}

int main(int argc, char **argv)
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
    verify_methods(window, api);
    verify_master_css(api);
    verify_frame_requests(window, api);
    if (argc == 3) {
        FILE *log = std::fopen(argv[2], "wb");
        assert(log);
        std::fputs("Sciter control, frame, behavior and master CSS checks ok\n", log);
        assert(std::fclose(log) == 0);
    }
    std::puts("Sciter control, frame, behavior and master CSS checks ok");
}
