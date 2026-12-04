#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

static UINT SCAPI clear_value(VALUE *value)
{
    *value = {};
    return HV_OK;
}

int main()
{
    ISciterAPI api{};
    api.ValueInit = clear_value;
    api.ValueClear = clear_value;
    _SAPI(&api);

    xl_sciter_event_view view{&event_operations, nullptr, nullptr, HANDLE_MOUSE, nullptr};
    MOUSE_PARAMS mouse{MOUSE_MOVE | SINKING, nullptr, {-12, -20}, {41, -45},
                       MAIN_MOUSE_BUTTON, 0x4, CURSOR_IBEAM, true, nullptr, DRAGGING_MOVE};
    view.payload = &mouse;
    xl_sciter_mouse_event mouse_info{};
    assert(view.ops->mouse(&view, &mouse_info) == SCDOM_OK);
    assert(mouse_info.command == (MOUSE_MOVE | SINKING) && mouse_info.x == -12 && mouse_info.y == -20);
    assert(mouse_info.view_x == 41 && mouse_info.view_y == -45 && mouse_info.buttons == MAIN_MOUSE_BUTTON);
    assert(mouse_info.modifiers == 0x4 && mouse_info.cursor == CURSOR_IBEAM);
    assert(mouse_info.on_icon == 1 && mouse_info.dragging_mode == DRAGGING_MOVE);
    assert(view.ops->mouse_cursor(&view, CURSOR_HELP) == SCDOM_OK && mouse.cursor_type == CURSOR_HELP);

    KEY_PARAMS key{KEY_CHAR | HANDLED, nullptr, 0x4e2d, 0x8000};
    view.group = HANDLE_KEY;
    view.payload = &key;
    xl_sciter_key_event key_info{};
    assert(view.ops->key(&view, &key_info) == SCDOM_OK);
    assert(key_info.command == (KEY_CHAR | HANDLED) && key_info.key_code == 0x4e2d && key_info.modifiers == 0x8000);
    assert(view.ops->mouse_cursor(&view, CURSOR_ARROW) == SCDOM_INVALID_PARAMETER);

    FOCUS_PARAMS focus{FOCUS_ADVANCE_REQUEST, nullptr, FOCUS_RQ_END_REACHED | FOCUS_RQ_LAST, false};
    view.group = HANDLE_FOCUS;
    view.payload = &focus;
    xl_sciter_focus_event focus_info{};
    assert(view.ops->focus(&view, &focus_info) == SCDOM_OK && focus_info.cancel == 0);
    assert(focus_info.command == FOCUS_ADVANCE_REQUEST && focus_info.cause == (FOCUS_RQ_END_REACHED | FOCUS_RQ_LAST));
    assert(view.ops->focus_cancel(&view, 1) == SCDOM_OK && focus.cancel);
    assert(view.ops->focus_cancel(&view, 0) == SCDOM_OK && !focus.cancel);

    SCROLL_PARAMS scroll{SCROLL_POS, nullptr, -40, true, SCROLL_SOURCE_SCROLLBAR, SCROLLBAR_SLIDER};
    view.group = HANDLE_SCROLL;
    view.payload = &scroll;
    xl_sciter_scroll_event scroll_info{};
    assert(view.ops->scroll(&view, &scroll_info) == SCDOM_OK);
    assert(scroll_info.command == SCROLL_POS && scroll_info.position == -40 && scroll_info.vertical == 1);
    assert(scroll_info.source == SCROLL_SOURCE_SCROLLBAR && scroll_info.reason == SCROLLBAR_SLIDER);

    GESTURE_PARAMS gesture{};
    gesture.cmd = 3;
    gesture.pos = {-42, 7};
    gesture.pos_view = {10, -16};
    view.group = HANDLE_GESTURE;
    view.payload = &gesture;
    xl_sciter_gesture_event gesture_info{};
    assert(view.ops->gesture(&view, &gesture_info) == SCDOM_OK);
    assert(gesture_info.command == 3 && gesture_info.x == -42 && gesture_info.y == 7);
    assert(gesture_info.view_x == 10 && gesture_info.view_y == -16);
    xl_sciter_legacy_gesture_event legacy_info{};
#ifdef SCITER_STANDARD
    assert(view.ops->legacy_gesture(&view, &legacy_info) == XL_SCITER_UNSUPPORTED);
#else
    gesture.flags = GESTURE_STATE_INERTIA;
    gesture.delta_time = 15;
    gesture.delta_xy = {-73, 90};
    gesture.delta_v = 1.5;
    assert(view.ops->legacy_gesture(&view, &legacy_info) == SCDOM_OK);
    assert(legacy_info.flags == GESTURE_STATE_INERTIA && legacy_info.delta_time == 15);
    assert(legacy_info.delta_x == -73 && legacy_info.delta_y == 90 && legacy_info.delta_value == 1.5);
#endif

    EXCHANGE_PARAMS exchange{X_DRAG, nullptr, nullptr, {-17, 3}, {71, -112}, DD_MODE_COPY_OR_MOVE, {}};
    view.group = HANDLE_EXCHANGE;
    view.payload = &exchange;
    xl_sciter_exchange_event exchange_info{};
    assert(view.ops->exchange(&view, &exchange_info) == SCDOM_OK);
    assert(exchange_info.command == X_DRAG && exchange_info.x == -17 && exchange_info.y == 3);
    assert(exchange_info.view_x == 71 && exchange_info.view_y == -112 && exchange_info.mode == DD_MODE_COPY_OR_MOVE);
    assert(view.ops->exchange_mode(&view, DD_MODE_MOVE) == SCDOM_OK && exchange.mode == DD_MODE_MOVE);
    view.payload = nullptr;
    assert(view.ops->exchange(&view, &exchange_info) == SCDOM_INVALID_PARAMETER);
    assert(view.ops->exchange_mode(&view, DD_MODE_COPY) == SCDOM_INVALID_PARAMETER);

    std::puts("Sciter SDK event fields and mutation ok");
    return 0;
}
