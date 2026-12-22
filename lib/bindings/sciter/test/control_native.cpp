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

som_asset_t *retained;
enum class Publish { accept, refuse, fail, destroy };
Publish action;
bool deny_removal;

UINT64 SCAPI atom_id(const char *name)
{
    return name[0] == 'A' ? 71 : 0;
}

UINT SCAPI read_number(const VALUE *from, INT *out)
{
    *out = static_cast<int>(from->d);
    return HV_OK;
}

UINT SCAPI store_number(VALUE *to, INT data, UINT type, UINT)
{
    to->t = type;
    to->d = data;
    return HV_OK;
}

SBOOL SCAPI publish(som_asset_t *asset)
{
    if (action == Publish::fail) throw std::bad_alloc();
    assert(!retained && asset->isa->asset_add_ref(asset) == 2);
    retained = asset;
    if (action == Publish::destroy) owner->handle = nullptr;
    return action != Publish::refuse;
}

VALUE lookup(som_asset_t *asset, int index)
{
    auto *description = asset->isa->asset_get_passport(asset);
    assert(description && description->name == 71 && !description->item_setter);
    VALUE key{}, result{};
    key.t = T_INT;
    key.d = index;
    auto *in = reinterpret_cast<const SOM_VALUE *>(&key);
    auto *out = reinterpret_cast<SOM_VALUE *>(&result);
    assert(description->item_getter(asset, in, out));
    key.t = T_STRING;
    assert(!description->item_getter(asset, in, out));
    return result;
}

void drop_retained()
{
    auto *asset = retained;
    retained = nullptr;
    asset->isa->asset_release(asset);
}

SBOOL SCAPI unpublish(som_asset_t *asset)
{
    assert(asset == retained && lookup(asset, 0).t == T_NULL);
    if (deny_removal) return false;
    drop_retained();
    return true;
}

int asset_case;
SCDOM_RESULT SCAPI lookup_element(HELEMENT, UINT64 name, som_asset_t **out)
{
    assert(name == 71 && owner->querying_asset && !*out);
    SciterValue *nested = nullptr;
    assert(element_asset(field, "A", 1, &nested) == XL_SCITER_BUSY && !nested);
    if (asset_case == 1) return SCDOM_INVALID_HANDLE;
    if (asset_case == 2) return SCDOM_OK;
    *out = AssetMarker::get(owner->api, name);
    if (asset_case == 3) owner->handle = nullptr;
    return SCDOM_OK;
}

UINT SCAPI wrap_proxy(VALUE *out, INT64 data, UINT type, UINT units)
{
    assert(asset_case >= 4 && type == T_ASSET && !units);
    assert(data == reinterpret_cast<INT64>(AssetMarker::get(owner->api, 71)));
    if (asset_case == 4) return HV_INCOMPATIBLE_TYPE;
    out->t = type;
    out->d = data;
    return HV_OK;
}

void verify_element_assets(Window &window, ISciterAPI &api)
{
    field = new DomHandle(&window, &window, true);
    SciterValue *out = nullptr;
    auto read = [&] { return element_asset(field, "A", 1, &out); };
    assert(read() == XL_SCITER_UNSUPPORTED);
    api.SciterGetElementAsset = lookup_element;
    assert(read() == XL_SCITER_UNSUPPORTED);
    api.ValueInt64DataSet = wrap_proxy;
    assert(element_asset(field, nullptr, 1, &out) == XL_SCITER_BAD_INPUT);
    assert(element_asset(field, "B", 1, &out) == XL_SCITER_BAD_INPUT);
    const int errors[] = {0, SCDOM_INVALID_HANDLE, SCDOM_OPERATION_FAILED,
                          XL_SCITER_CLOSED, HV_INCOMPATIBLE_TYPE};
    for (asset_case = 1; asset_case <= 4; ++asset_case) {
        assert(read() == errors[asset_case]);
        assert(!out && !window.values && !window.querying_asset && !window.dom_calls);
        window.handle = reinterpret_cast<HWINDOW>(&window);
    }
    assert(read() == SCDOM_OK && out && !window.querying_asset);
    close_value(out);
    dom_close(field);
    assert(!window.values && !window.dom_handles && !window.active_calls);

    auto *marker = AssetMarker::get(&api, 71);
    assert(marker != AssetMarker::get(&api, 72));
    SOM_PARAMS request{};
    xl_sciter_event_view view{&event_operations, &window, nullptr, HANDLE_SOM, &request};
    request.cmd = SOM_GET_PASSPORT;
    assert(offer_marker(&view, marker) && request.data.passport->name == 71);
    request.cmd = SOM_GET_ASSET;
    assert(offer_marker(&view, marker) && request.data.asset == marker);
    auto *cls = marker->isa;
    assert(cls->asset_get_passport(marker) == &marker->passport);
    assert(cls->asset_add_ref(marker) == 2 && cls->asset_release(marker) == 1);
    request.cmd = 99;
    assert(!offer_marker(&view, marker));
}

void verify_assets(Window &window, ISciterAPI &api)
{
    int items[] = {5, 8};
    auto send = [&] { return global_integers(owner, items, 2, "A", 1, false); };
    assert(send() == XL_SCITER_UNSUPPORTED);
    api.SciterSetGlobalAsset = publish;
    api.SciterReleaseGlobalAsset = unpublish;
    api.SciterAtomValue = atom_id;
    api.ValueIntData = read_number;
    api.ValueIntDataSet = store_number;
    assert(global_integers(owner, nullptr, 2, "A", 1, false) == XL_SCITER_BAD_INPUT);
    assert(global_integers(owner, items, -1, "A", 1, false) == XL_SCITER_BAD_INPUT);
    assert(global_integers(owner, items, 2, "B", 1, false) == XL_SCITER_BAD_INPUT);
    window.loading_document = true;
    assert(send() == XL_SCITER_BUSY);
    window.loading_document = false;
    action = Publish::fail;
    assert(send() == XL_SCITER_NO_MEMORY && !retained && !window.assets);
    action = Publish::refuse;
    assert(send() == XL_SCITER_REJECTED && !window.assets);
    assert(lookup(retained, 0).t == T_NULL && send() == XL_SCITER_BUSY);
    drop_retained();
    action = Publish::destroy;
    assert(send() == XL_SCITER_CLOSED && !window.assets && lookup(retained, 1).t == T_NULL);
    drop_retained();
    window.handle = reinterpret_cast<HWINDOW>(&window);
    action = Publish::accept;
    assert(send() == HV_OK);
    items[0] = 37;
    assert(lookup(retained, 0).d == 5);
    assert(send() == HV_OK && lookup(retained, 0).d == 37);
    assert(lookup(retained, 2).t == T_NULL);
    deny_removal = true;
    clear_global_assets(owner, true);
    assert(!window.assets && lookup(retained, 1).t == T_NULL && send() == XL_SCITER_BUSY);
    drop_retained();
    deny_removal = false;
    assert(send() == HV_OK);
    clear_global_assets(owner, false);
    assert(!window.assets && lookup(retained, 0).t == T_NULL);
    drop_retained();
    assert(send() == HV_OK);
    clear_global_assets(owner, true);
    assert(!retained && !window.assets && !window.active_calls);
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
    verify_assets(window, api);
    verify_element_assets(window, api);
    verify_frame_requests(window, api);
    if (argc == 3) {
        FILE *log = std::fopen(argv[2], "wb");
        assert(log);
        std::fputs("Sciter control, frame, CSS, behavior, global and element asset checks ok\n", log);
        assert(std::fclose(log) == 0);
    }
    std::puts("Sciter control, frame, CSS, behavior, global and element asset checks ok");
}
