int event_mouse(const xl_sciter_event_view *view, xl_sciter_mouse_event *result)
{
    const auto *event = event_payload<HANDLE_MOUSE, MOUSE_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *result = {event->cmd, static_cast<int>(event->pos.x), static_cast<int>(event->pos.y),
               static_cast<int>(event->pos_view.x), static_cast<int>(event->pos_view.y),
               event->button_state, event->alt_state, event->cursor_type, event->is_on_icon != 0, event->dragging_mode};
    return SCDOM_OK;
}

int event_key(const xl_sciter_event_view *view, xl_sciter_key_event *result)
{
    const auto *event = event_payload<HANDLE_KEY, KEY_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *result = {event->cmd, event->key_code, event->alt_state};
    return SCDOM_OK;
}

int event_focus(const xl_sciter_event_view *view, xl_sciter_focus_event *result)
{
    const auto *event = event_payload<HANDLE_FOCUS, FOCUS_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *result = {event->cmd, event->cause, event->cancel != 0};
    return SCDOM_OK;
}

int event_scroll(const xl_sciter_event_view *view, xl_sciter_scroll_event *result)
{
    const auto *event = event_payload<HANDLE_SCROLL, SCROLL_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *result = {event->cmd, event->pos, event->vertical != 0, event->source, event->reason};
    return SCDOM_OK;
}

int event_gesture(const xl_sciter_event_view *view, xl_sciter_gesture_event *result)
{
    const auto *event = event_payload<HANDLE_GESTURE, GESTURE_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *result = {event->cmd, static_cast<int>(event->pos.x), static_cast<int>(event->pos.y),
               static_cast<int>(event->pos_view.x), static_cast<int>(event->pos_view.y)};
    return SCDOM_OK;
}

int event_legacy_gesture(const xl_sciter_event_view *view, xl_sciter_legacy_gesture_event *result)
{
    const auto *event = event_payload<HANDLE_GESTURE, GESTURE_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
#ifdef SCITER_STANDARD
    (void)result;
    return XL_SCITER_UNSUPPORTED;
#else
    *result = {event->flags, event->delta_time, static_cast<int>(event->delta_xy.cx),
               static_cast<int>(event->delta_xy.cy), event->delta_v};
    return SCDOM_OK;
#endif
}

int event_exchange(const xl_sciter_event_view *view, xl_sciter_exchange_event *result)
{
    const auto *event = event_payload<HANDLE_EXCHANGE, EXCHANGE_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *result = {event->cmd, static_cast<int>(event->pos.x), static_cast<int>(event->pos.y),
               static_cast<int>(event->pos_view.x), static_cast<int>(event->pos_view.y), event->mode};
    return SCDOM_OK;
}

template<unsigned group, typename Payload, auto member, typename Input>
int set_event_field(const xl_sciter_event_view *view, Input value)
{
    auto *event = event_payload<group, Payload>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    event->*member = value;
    return SCDOM_OK;
}

int event_dragging(const xl_sciter_event_view *view, void **result)
{
    const auto *event = event_payload<HANDLE_MOUSE, MOUSE_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    return hold_dom(static_cast<Window *>(view->window), event->dragging, result);
}

template<unsigned group, typename Payload>
int traverse_ui_event(Window *window, Payload &event, int *handled)
{
    SBOOL consumed = false;
    int status = window->api->SciterTraverseUIEvent(group, &event, &consumed);
    if (status == SCDOM_OK) *handled = consumed != 0;
    return status;
}

int traverse_mouse_event(void *opaque, xl_sciter_mouse_event input, void *dragging, int *handled)
{
    return send_to_element(opaque, dragging, [&](Window *window, HELEMENT element, HELEMENT dragged) {
        MOUSE_PARAMS event{input.command, element, {input.x, input.y}, {input.view_x, input.view_y},
                           input.buttons, input.modifiers, input.cursor, input.on_icon != 0, dragged, input.dragging_mode};
        return traverse_ui_event<HANDLE_MOUSE>(window, event, handled);
    });
}

int traverse_key_event(void *opaque, xl_sciter_key_event input, int *handled)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        KEY_PARAMS event{input.command, element, input.key_code, input.modifiers};
        return traverse_ui_event<HANDLE_KEY>(window, event, handled);
    });
}

// The SDK's C++ SCITER_VALUE constructors use its implicit loader. This C
// representation hands the native event record to the window's loaded API.
struct BehaviorEventRecord {
    UINT cmd;
    HELEMENT heTarget;
    HELEMENT he;
    UINT_PTR reason;
    VALUE data;
    LPCWSTR name;
};
static_assert(sizeof(BehaviorEventRecord) == sizeof(BEHAVIOR_EVENT_PARAMS));
static_assert(alignof(BehaviorEventRecord) == alignof(BEHAVIOR_EVENT_PARAMS));
static_assert(offsetof(BehaviorEventRecord, cmd) == offsetof(BEHAVIOR_EVENT_PARAMS, cmd));
static_assert(offsetof(BehaviorEventRecord, heTarget) == offsetof(BEHAVIOR_EVENT_PARAMS, heTarget));
static_assert(offsetof(BehaviorEventRecord, he) == offsetof(BEHAVIOR_EVENT_PARAMS, he));
static_assert(offsetof(BehaviorEventRecord, reason) == offsetof(BEHAVIOR_EVENT_PARAMS, reason));
static_assert(offsetof(BehaviorEventRecord, data) == offsetof(BEHAVIOR_EVENT_PARAMS, data));
static_assert(offsetof(BehaviorEventRecord, name) == offsetof(BEHAVIOR_EVENT_PARAMS, name));

int fire_behavior_event(void *opaque, unsigned command, void *source, uintptr_t reason, const char *name,
                        size_t name_length, int has_name, SciterValue *data, int post, int *handled)
{
    return send_to_element(opaque, source, [&](Window *window, HELEMENT element, HELEMENT origin) -> int {
        std::basic_string<WCHAR> wide_name;
        if (has_name) {
            if (name_length > (std::numeric_limits<UINT>::max)() ||
                (name_length && (!name || std::memchr(name, '\0', name_length))))
                return XL_SCITER_BAD_INPUT;
            int status = wide_value_input(name, name_length, wide_name);
            if (status != HV_OK) return status;
        }
        const auto fire = [&](const VALUE &payload) {
            const LPCWSTR event_name = has_name ? wide_name.c_str() : nullptr;
#ifdef SCITER_STANDARD
            const BehaviorEventRecord event{command, element, origin, reason, payload, event_name};
#else
            // The classic engine anchors the chain at he and swaps the
            // two element fields before delivering the event.
            const BehaviorEventRecord event{command, origin, element, reason, payload,
                                            event_name};
#endif
            SBOOL consumed = false;
            int status = window->api->SciterFireEvent(reinterpret_cast<const BEHAVIOR_EVENT_PARAMS *>(&event),
                                                       post != 0, &consumed);
            if (status == SCDOM_OK) *handled = consumed != 0;
            return status;
        };
        if (!data) return fire(VALUE{});
        auto *value = static_cast<Value *>(data);
        int status = value_status(value);
        if (status != HV_OK) return status;
        if (value->owner != window) return SCDOM_INVALID_PARAMETER;
        ValuePin pin(value);
        return fire(value->data);
    });
}
