#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>
#include <cstring>

thread_local size_t sciter_active_callbacks = 0;

namespace {
DomHandle *popup, *target;
int releases;
int panel_id, anchor_id;

SCDOM_RESULT SCAPI release(HELEMENT)
{
    ++releases;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI show(HELEMENT panel, HELEMENT anchor, UINT placement)
{
    assert(panel == popup->native && anchor == target->native);
    assert(placement == 2 || placement == 4 || placement == 6 || placement == 8);
    if (placement == 8) {
        dom_close(target);
        dom_close(popup);
        assert(popup->retiring && target->retiring && releases == 0);
    }
    return SCDOM_OPERATION_FAILED;
}

SCDOM_RESULT SCAPI at(HELEMENT panel, POINT point, UINT placement)
{
    assert(panel == popup->native && point.x == -13 && point.y == 70240);
    assert(placement >= 1 && placement <= 9);
    return SCDOM_PASSIVE_HANDLE;
}

SCDOM_RESULT SCAPI hide(HELEMENT element)
{
    assert(element == target->native);
    return SCDOM_INVALID_HANDLE;
}

void boundaries()
{
    ISciterAPI api{};
    Window window{};
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(&window);
    api.Sciter_UnuseElement = release;
    popup = new DomHandle(&window, &panel_id, true);
    target = new DomHandle(&window, &anchor_id, true);
    assert(dom_show_popup(popup, target, 2) == XL_SCITER_UNSUPPORTED);
    assert(dom_show_popup_at(popup, 0, 0, 7) == XL_SCITER_UNSUPPORTED);
    assert(dom_hide_popup(target) == XL_SCITER_UNSUPPORTED);
    api.SciterShowPopup = show;
    api.SciterShowPopupAt = at;
    api.SciterHidePopup = hide;
    assert(dom_show_popup(popup, popup, 2) == SCDOM_INVALID_PARAMETER);
    assert(dom_show_popup(popup, target, 5) == SCDOM_INVALID_PARAMETER);
    assert(dom_show_popup_at(popup, 0, 0, 10) == SCDOM_INVALID_PARAMETER);
    assert(dom_show_popup_at(popup, 0, 0, 0) == SCDOM_INVALID_PARAMETER);
    for (unsigned i = 1; i <= 9; ++i)
        assert(dom_show_popup_at(popup, -13, 70240, i) == SCDOM_PASSIVE_HANDLE);
    assert(dom_hide_popup(target) == SCDOM_INVALID_HANDLE);
    for (unsigned i : {2u, 4u, 6u, 8u})
        assert(dom_show_popup(popup, target, i) == SCDOM_OPERATION_FAILED);
    assert(releases == 2 && !window.dom_calls && !window.dom_handles);
}

void SC_CALLBACK check_body(LPCSTR tag, UINT length, LPVOID result)
{
    *static_cast<bool *>(result) = length == 4 && std::memcmp(tag, "body", 4) == 0;
}

// Identify the document body by tag, as the xlang fixture does. The engine
// may insert other nodes. Keep borrowed elements active across DOM calls.
HELEMENT find_body(const ISciterAPI *api, HELEMENT root)
{
    assert(api->Sciter_UseElement(root) == SCDOM_OK);
    UINT count = 0;
    assert(api->SciterGetChildrenCount(root, &count) == SCDOM_OK);
    HELEMENT body = nullptr;
    for (UINT index = 0; index < count; ++index) {
        HELEMENT child = nullptr;
        assert(api->SciterGetNthChild(root, index, &child) == SCDOM_OK && child);
        assert(api->Sciter_UseElement(child) == SCDOM_OK);
        bool found = false;
        assert(api->SciterGetElementTypeCB(child, check_body, &found) == SCDOM_OK);
        if (found) {
            body = child;
            break;
        }
        assert(api->Sciter_UnuseElement(child) == SCDOM_OK);
    }
    assert(api->Sciter_UnuseElement(root) == SCDOM_OK);
    assert(body);
    return body;
}

// Compare the engine's own state changes to the wrapped sequence. A successful
// hide does not synchronously clear STATE_POPUP in every engine.
unsigned exercise(const char *path, bool wrapped)
{
    auto *window = static_cast<Window *>(open_window(path, 360, 160));
    assert(window && set_html(window, "<html><head></head><body><div>A</div>"
        "<div style='display:none;background:white;width:128px;height:32px'>"
        "<span>Barcode</span></div></body></html>"));
    const auto *api = window->api;
    HELEMENT root, body, anchor, panel, item;
    assert(!api->SciterGetRootElement(window->handle, &root));
    body = find_body(api, root);
    void *a = nullptr, *p = nullptr, *child = nullptr;
    assert(!api->SciterGetNthChild(body, 0, &anchor));
    assert(!hold_dom(window, anchor, &a));
    assert(!api->SciterGetNthChild(body, 1, &panel));
    assert(!hold_dom(window, panel, &p));
    assert(api->Sciter_UnuseElement(body) == SCDOM_OK);
    assert(!api->SciterGetNthChild(panel, 0, &item));
    assert(!hold_dom(window, item, &child));
    unsigned states = 0;
    auto observe = [&](int status) {
        assert(status == SCDOM_OK);
        UINT x = 0, y = 0;
        assert(!api->SciterGetElementState(anchor, &x) && !api->SciterGetElementState(panel, &y));
        states = (states << 2) | ((x & STATE_OWNS_POPUP) ? 2u : 0u) | ((y & STATE_POPUP) ? 1u : 0u);
    };
    observe(wrapped ? dom_show_popup(p, a, 2) : api->SciterShowPopup(panel, anchor, 2));
    observe(wrapped ? dom_hide_popup(child) : api->SciterHidePopup(item));
    observe(wrapped ? dom_show_popup_at(p, 33, 22, 7) : api->SciterShowPopupAt(panel, POINT{33, 22}, 7));
    observe(wrapped ? dom_hide_popup(p) : api->SciterHidePopup(panel));
    dom_close(child);
    dom_close(p);
    dom_close(a);
    close_window(window);
    return states;
}
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    boundaries();
    unsigned direct = exercise(argv[1], false);
    unsigned wrapped = exercise(argv[1], true);
    assert(direct == wrapped);
    auto *file = std::fopen(argv[2], "w");
    assert(file);
    std::fprintf(file, "Sciter popup checks ok direct=%u wrapped=%u releases=%d\n", direct, wrapped, releases);
    assert(!std::fclose(file));
}
