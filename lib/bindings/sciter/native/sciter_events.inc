extern const SciterEventOperations event_operations;

struct EventSubscription : SciterEventSubscription {
    xl_sciter_event_handler invoke = nullptr;
    void *user = nullptr;
    xl_sciter_functor_owner callback_owner{};
    unsigned mask = 0;
    std::thread::id thread = std::this_thread::get_id();
    std::atomic<unsigned> references{1};
    Window *window = nullptr;
    DomHandle *element = nullptr;
    EventSubscription *previous = nullptr;
    EventSubscription *next = nullptr;
    bool detaching = false;
    bool muted = false;
    bool started = false;

    EventSubscription() : SciterEventSubscription{&event_operations} {}

    void hold() { references.fetch_add(1, std::memory_order_relaxed); }

    void drop()
    {
        if (references.fetch_sub(1, std::memory_order_acq_rel) == 1) delete this;
    }

    void link(Window *destination)
    {
        window = destination;
        previous = nullptr;
        next = destination->subscriptions;
        if (next) next->previous = this;
        destination->subscriptions = this;
    }

    void unlink()
    {
        if (previous) previous->next = next;
        else window->subscriptions = next;
        if (next) next->previous = previous;
        window = nullptr;
    }

    void disconnected()
    {
        if (!window) return;
        unlink();
        if (auto *held = std::exchange(element, nullptr)) {
            held->event_subscription = nullptr;
            dom_close(static_cast<SciterDomHandle *>(held));
        }
        callback_owner.Drop(user);
        // Release the reference owned by the engine's registration.
        drop();
    }
};

class EventSubscriptionPin {
    EventSubscription *record;
public:
    explicit EventSubscriptionPin(EventSubscription *subscription) : record(subscription) { record->hold(); }
    ~EventSubscriptionPin() { record->drop(); }
};

class EventCallbackPin {
    xl_sciter_functor_owner owner;
    void *context;
public:
    const bool retained;
    explicit EventCallbackPin(const EventSubscription &record)
        : owner(record.callback_owner), context(record.user), retained(owner.Hold(context)) {}
    ~EventCallbackPin() { if (retained) owner.Drop(context); }
};

EventSubscription *event_subscription(void *opaque)
{
    return static_cast<EventSubscription *>(static_cast<SciterEventSubscription *>(opaque));
}

void move_event_subscription(EventSubscription *record, Window *destination)
{
    if (!record->window) return;
    record->unlink();
    record->link(destination);
}

SBOOL SC_CALLBACK receive_dom_event(void *tag, HELEMENT element, UINT group, LPVOID params)
{
    auto *record = static_cast<EventSubscription *>(tag);
    if (record->thread != std::this_thread::get_id() || !record->window) return false;
    if (group == SUBSCRIPTIONS_REQUEST) {
        if (!params) return false;
        *static_cast<UINT *>(params) = record->mask;
        return true;
    }

    bool initialization = group == HANDLE_INITIALIZATION;
    bool detached = initialization && params &&
        static_cast<const INITIALIZATION_PARAMS *>(params)->cmd == BEHAVIOR_DETACH;
    if (detached) record->detaching = true;

    EventSubscriptionPin pin(record);
    Window *window = record->window;
    FunctorExecution execution(window);
    DomCall call(window);
    int handled = 0;
    if ((!record->detaching || detached) && !record->muted && window_accepts_values(window)) {
        EventCallbackPin callback(*record);
        if (callback.retained) {
            xl_sciter_event_view view{&event_operations, window, element, group, params};
            handled = record->invoke(&view, record->user);
        }
    }
    if (detached) record->disconnected();
    return initialization || handled != 0;
}

int close_event_subscription(EventSubscription *record)
{
    Window *window = record->window;
    if (!window || record->detaching) return SCDOM_OK;
    if (!window->handle) {
        record->disconnected();
        return SCDOM_OK;
    }

    record->detaching = true;
    DomCall call(window);
    EventSubscriptionPin pin(record);
    int status = record->element
        ? window->api->SciterDetachEventHandler(static_cast<HELEMENT>(record->element->native), receive_dom_event, record)
        : window->api->SciterWindowDetachEventHandler(window->handle, receive_dom_event, record);
    if (status == SCDOM_OK) record->disconnected();
    else if (record->window) record->detaching = false;
    return status;
}

int event_close(void *opaque)
{
    auto *record = event_subscription(opaque);
    if (record->thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    return close_event_subscription(record);
}

int event_active(void *opaque)
{
    const auto *record = event_subscription(opaque);
    return record->thread == std::this_thread::get_id() && !record->detaching &&
           !record->muted && window_accepts_values(record->window);
}

void event_release(void *opaque)
{
    auto *record = event_subscription(opaque);
    if (record->thread == std::this_thread::get_id()) {
        record->muted = true;
        close_event_subscription(record);
    }
    record->drop();
}

void clear_event_subscriptions(Window *window, bool detach_native)
{
    while (auto *record = window->subscriptions) {
        if (detach_native && window->handle) {
            if (close_event_subscription(record) != SCDOM_OK || window->subscriptions == record) break;
        } else {
            record->disconnected();
        }
    }
}

int prepare_event(void **result)
{
    auto *record = new (std::nothrow) EventSubscription();
    if (!record) return XL_SCITER_NO_MEMORY;
    *result = static_cast<SciterEventSubscription *>(record);
    return SCDOM_OK;
}

int prepare_window_event(void *opaque, void **result)
{
    auto *window = static_cast<Window *>(opaque);
    return window_accepts_values(window) ? prepare_event(result) : XL_SCITER_CLOSED;
}

int prepare_element_event(void *opaque, void **result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *, HELEMENT) { return prepare_event(result); });
}

int subscribe_dom_event(Window *window, HELEMENT element, unsigned mask,
                        xl_sciter_event_handler invoke, void *user,
                        const xl_sciter_functor_owner *owner, EventSubscription *record)
{
    if (!invoke || !user || !owner || !owner->Hold || !owner->Drop) return SCDOM_INVALID_PARAMETER;
    if (record->thread != std::this_thread::get_id() || record->started || record->muted)
        return XL_SCITER_BUSY;
    if (!owner->Hold(user)) return XL_SCITER_NO_MEMORY;
    EventSubscriptionPin registration(record);
    if (element) {
        void *held = nullptr;
        int status = hold_dom(window, element, &held);
        if (status != SCDOM_OK) {
            owner->Drop(user);
            return status;
        }
        record->element = dom_handle(held);
        record->element->event_subscription = record;
    }
    record->started = true;
    record->callback_owner = *owner;
    record->invoke = invoke;
    record->user = user;
    record->mask = mask;
    record->hold();
    record->link(window);

    int status = element ? window->api->SciterAttachEventHandler(element, receive_dom_event, record)
                         : window->api->SciterWindowAttachEventHandler(window->handle, receive_dom_event, record, mask);
    if (status != SCDOM_OK) record->disconnected();
    return window_accepts_values(window) ? status : XL_SCITER_CLOSED;
}

int event_window_subscribe(void *opaque, unsigned mask, xl_sciter_event_handler invoke, void *user,
                           const xl_sciter_functor_owner *owner, void *subscription)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->loading_document) return XL_SCITER_BUSY;
    DomCall call(window);
    return subscribe_dom_event(window, nullptr, mask, invoke, user, owner, event_subscription(subscription));
}

int mark_element_asset(void *opaque, const char *name, size_t length, void *subscription);

int event_element_subscribe(void *opaque, unsigned mask, xl_sciter_event_handler invoke, void *user,
                            const xl_sciter_functor_owner *owner, void *subscription)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return subscribe_dom_event(window, element, mask, invoke, user, owner, event_subscription(subscription));
    });
}

unsigned event_group(const xl_sciter_event_view *view)
{
    return view->group;
}

int event_initialization(const xl_sciter_event_view *view, unsigned *command)
{
    if (view->group != HANDLE_INITIALIZATION || !view->payload) return SCDOM_INVALID_PARAMETER;
    *command = static_cast<const INITIALIZATION_PARAMS *>(view->payload)->cmd;
    return SCDOM_OK;
}

const BEHAVIOR_EVENT_PARAMS *behavior_payload(const xl_sciter_event_view *view)
{
    return view->group == HANDLE_BEHAVIOR_EVENT ? static_cast<const BEHAVIOR_EVENT_PARAMS *>(view->payload) : nullptr;
}

int event_behavior(const xl_sciter_event_view *view, unsigned *command, uintptr_t *reason)
{
    const auto *event = behavior_payload(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *command = event->cmd;
    *reason = event->reason;
    return SCDOM_OK;
}

int event_timer_id(const xl_sciter_event_view *view, uintptr_t *id)
{
    if (view->group != HANDLE_TIMER || !view->payload) return SCDOM_INVALID_PARAMETER;
    *id = static_cast<const TIMER_PARAMS *>(view->payload)->timerId;
    return SCDOM_OK;
}

int event_listener(const xl_sciter_event_view *view, void **result)
{
    return hold_dom(static_cast<Window *>(view->window), static_cast<HELEMENT>(view->listener), result);
}

template<unsigned group, typename Payload>
Payload *event_payload(const xl_sciter_event_view *view)
{
    return view->group == group ? static_cast<Payload *>(view->payload) : nullptr;
}

int event_method_id(const xl_sciter_event_view *view, unsigned *method)
{
    // The SDK passes several unrelated structures with the same first UINT.
    if (view->group != HANDLE_METHOD_CALL || !view->payload) return SCDOM_INVALID_PARAMETER;
    std::memcpy(method, view->payload, sizeof(*method));
    return SCDOM_OK;
}

int event_method_empty(const xl_sciter_event_view *view, int empty)
{
    unsigned id;
    if (event_method_id(view, &id) != SCDOM_OK || id != IS_EMPTY) return SCDOM_INVALID_PARAMETER;
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    static_cast<IS_EMPTY_PARAMS *>(view->payload)->is_empty = empty != 0;
    return SCDOM_OK;
}

// Called only after the method ID has established a VALUE_PARAMS payload.
static VALUE *event_method_register(const xl_sciter_event_view *view)
{
    auto *bytes = static_cast<unsigned char *>(view->payload);
    return reinterpret_cast<VALUE *>(bytes + offsetof(BehaviorValue, val));
}

int event_method_value(const xl_sciter_event_view *view, SciterValue *source)
{
    unsigned id;
    if (event_method_id(view, &id) != SCDOM_OK || id != GET_VALUE) return SCDOM_INVALID_PARAMETER;
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    auto *value = static_cast<Value *>(source);
    int status = value_status(value);
    if (status != HV_OK) return status;
    if (value->owner != window) return HV_BAD_PARAMETER;
    ValuePin pin(value);
    auto *out = event_method_register(view);
    return static_cast<int>(window->api->ValueCopy(out, &value->data));
}

int event_target(const xl_sciter_event_view *view, void **result)
{
    HELEMENT target = nullptr;
    if (!view->payload) return SCDOM_INVALID_PARAMETER;
    switch (view->group) {
    case HANDLE_BEHAVIOR_EVENT: target = behavior_payload(view)->heTarget; break;
    case HANDLE_MOUSE: target = static_cast<const MOUSE_PARAMS *>(view->payload)->target; break;
    case HANDLE_KEY: target = static_cast<const KEY_PARAMS *>(view->payload)->target; break;
    case HANDLE_FOCUS: target = static_cast<const FOCUS_PARAMS *>(view->payload)->target; break;
    case HANDLE_SCROLL: target = static_cast<const SCROLL_PARAMS *>(view->payload)->target; break;
    case HANDLE_GESTURE: target = static_cast<const GESTURE_PARAMS *>(view->payload)->target; break;
    case HANDLE_EXCHANGE: target = static_cast<const EXCHANGE_PARAMS *>(view->payload)->target; break;
    default: return SCDOM_INVALID_PARAMETER;
    }
    return hold_dom(static_cast<Window *>(view->window), target, result);
}

int event_source(const xl_sciter_event_view *view, void **result)
{
    HELEMENT source;
    if (const auto *event = behavior_payload(view)) source = event->he;
    else if (const auto *arrival = event_payload<HANDLE_DATA_ARRIVED, DATA_ARRIVED_PARAMS>(view)) source = arrival->initiator;
    else if (const auto *exchange = event_payload<HANDLE_EXCHANGE, EXCHANGE_PARAMS>(view)) source = exchange->source;
    else return SCDOM_INVALID_PARAMETER;
    return hold_dom(static_cast<Window *>(view->window), source, result);
}

int event_copy_data(const xl_sciter_event_view *view, SciterValue **result)
{
    const VALUE *data;
    if (const auto *event = behavior_payload(view)) data = &event->data;
    else if (const auto *exchange = event_payload<HANDLE_EXCHANGE, EXCHANGE_PARAMS>(view)) data = &exchange->data;
    else {
        unsigned id;
        if (event_method_id(view, &id) != SCDOM_OK || id != SET_VALUE) return SCDOM_INVALID_PARAMETER;
        data = event_method_register(view);
    }
    auto *window = static_cast<Window *>(view->window);
    return create_value(window, result, [&](VALUE *owned) {
        return static_cast<int>(window->api->ValueCopy(owned, data));
    });
}

int event_behavior_name(const xl_sciter_event_view *view, void **data, size_t *length)
{
    const auto *event = behavior_payload(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    if ((event->cmd & ~(SINKING | HANDLED)) != CUSTOM || !event->name) return SCDOM_OK_NOT_HANDLED;
    size_t count = std::char_traits<WCHAR>::length(event->name);
    if (count > (std::numeric_limits<UINT>::max)()) return XL_SCITER_BAD_INPUT;
    return copy_utf16(event->name, static_cast<UINT>(count), data, length);
}

int event_set_timer(void *opaque, unsigned milliseconds, uintptr_t timer_id)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return window->api->SciterSetTimer(element, milliseconds, timer_id);
    });
}

template<typename Action>
int send_to_element(void *opaque, void *source, Action send)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        if (!source) return send(window, element, nullptr);
        return with_dom<HELEMENT>(source, [&](Window *source_window, HELEMENT origin) -> int {
            if (source_window != window) return SCDOM_INVALID_PARAMETER;
            return send(window, element, origin);
        });
    });
}

int event_arrival(const xl_sciter_event_view *view, unsigned *type, unsigned *status, unsigned *size)
{
    const auto *event = event_payload<HANDLE_DATA_ARRIVED, DATA_ARRIVED_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    *type = event->dataType;
    *status = event->status;
    *size = event->dataSize;
    return SCDOM_OK;
}

int event_arrival_uri(const xl_sciter_event_view *view, void **data, size_t *length)
{
    const auto *event = event_payload<HANDLE_DATA_ARRIVED, DATA_ARRIVED_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    if (!event->uri) return SCDOM_OK_NOT_HANDLED;
    size_t count = std::char_traits<WCHAR>::length(event->uri);
    if (count > (std::numeric_limits<UINT>::max)()) return XL_SCITER_BAD_INPUT;
    return copy_utf16(event->uri, static_cast<UINT>(count), data, length);
}

int event_arrival_bytes(const xl_sciter_event_view *view, void **data, size_t *length, int *present)
{
    const auto *event = event_payload<HANDLE_DATA_ARRIVED, DATA_ARRIVED_PARAMS>(view);
    if (!event) return SCDOM_INVALID_PARAMETER;
    if (!event->data) return event->dataSize ? int(XL_SCITER_BAD_INPUT) : int(SCDOM_OK);
    DomText copy;
    DomText::byte_text(event->data, event->dataSize, &copy);
    return copy.take(data, length, present);
}

int event_request_data(void *opaque, const char *url, size_t length, unsigned type, void *source)
{
    if (!url || !length || length > (std::numeric_limits<UINT>::max)() || std::memchr(url, 0, length))
        return XL_SCITER_BAD_INPUT;
    std::basic_string<WCHAR> text;
    int status = wide_value_input(url, length, text);
    if (status != HV_OK) return status;
    return send_to_element(opaque, source, [&](Window *window, HELEMENT element, HELEMENT origin) -> int {
        if (!window->api->SciterRequestElementData) return XL_SCITER_UNSUPPORTED;
        return window->api->SciterRequestElementData(element, text.c_str(), type, origin);
    });
}

static_assert(GET_ASYNC == 0 && POST_ASYNC == 1 && GET_SYNC == 2 && POST_SYNC == 3,
              "Unexpected Sciter REQUEST_TYPE values");

int event_http_request(void *opaque, unsigned type, unsigned method, const char *const *names,
                       const char *const *values, int count, const char *url, size_t length)
{
    if (method > POST_SYNC || count < 0 || (count && (!names || !values)) ||
        !url || !length || length > (std::numeric_limits<UINT>::max)() || std::memchr(url, 0, length))
        return XL_SCITER_BAD_INPUT;
    std::basic_string<WCHAR> text;
    int status = wide_value_input(url, length, text);
    if (status != HV_OK) return status;

    // Allocate the final arrays before taking any c_str() pointers. Short
    // names and values can live inside their string objects.
    std::vector<std::basic_string<WCHAR>> keys, fields;
    std::vector<REQUEST_PARAM> params;
    try {
        keys.resize(count);
        fields.resize(count);
        params.resize(count);
    } catch (const std::bad_alloc &) {
        return XL_SCITER_NO_MEMORY;
    } catch (...) {
        return XL_SCITER_BAD_INPUT;
    }
    for (int i = 0; i < count; ++i) {
        if (!names[i] || !values[i]) return XL_SCITER_BAD_INPUT;
        status = wide_value_input(names[i], std::strlen(names[i]), keys[i]);
        if (status != HV_OK) return status;
        status = wide_value_input(values[i], std::strlen(values[i]), fields[i]);
        if (status != HV_OK) return status;
        params[i] = {keys[i].c_str(), fields[i].c_str()};
    }
    return send_to_element(opaque, nullptr, [&](Window *window, HELEMENT element, HELEMENT) -> int {
        if (!window->api->SciterHttpRequest) return XL_SCITER_UNSUPPORTED;
        return window->api->SciterHttpRequest(element, text.c_str(), type, method,
                                               count ? params.data() : nullptr, static_cast<UINT>(count));
    });
}

// The standard SDK exposes EGL entry points without creating a context.
// Resolve against the live element's engine, leaving ownership with Sciter.
int event_egl_proc(void *opaque, const char *data, size_t length, void **result)
{
    *result = nullptr;
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT) -> int {
        if (!length || !dom_cstring_valid(data, length)) return XL_SCITER_BAD_INPUT;
#ifdef SCITER_STANDARD
        if (!window->api->SciterEGLGetProcAddress) return XL_SCITER_UNSUPPORTED;
        std::string name;
        int status = dom_cstring(data, length, name);
        if (status != SCDOM_OK) return status;
        proc_ptr_t address = window->api->SciterEGLGetProcAddress(name.c_str());
        if (address) *result = reinterpret_cast<void *>(address);
        return SCDOM_OK;
#else
        (void)window;
        return XL_SCITER_UNSUPPORTED;
#endif
    });
}

int event_egl_send(void *opaque, unsigned command, uintptr_t reason)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
#ifdef SCITER_STANDARD
        if (window->api->SciterEGLSendEvent)
            return window->api->SciterEGLSendEvent(element, command, reason);
#else
        (void)window;
        (void)element;
        (void)command;
        (void)reason;
#endif
        return XL_SCITER_UNSUPPORTED;
    });
}

// Both slots were added to the standard table. Keep handle lifetime
// checks identical for stale, detached and closed elements on either ABI.
int event_request_frame(void *opaque, unsigned command, uintptr_t reason)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
#ifdef SCITER_STANDARD
        if (window->api->SciterRequestAnimationFrameEvent)
            return window->api->SciterRequestAnimationFrameEvent(element, command, reason);
#else
        (void)window;
        (void)element;
        (void)command;
        (void)reason;
#endif
        return XL_SCITER_UNSUPPORTED;
    });
}

int event_request_paint(void *opaque)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
#ifdef SCITER_STANDARD
        if (window->api->SciterRequestPaint) return window->api->SciterRequestPaint(element);
#else
        (void)window;
        (void)element;
#endif
        return XL_SCITER_UNSUPPORTED;
    });
}

int event_send(void *opaque, unsigned command, void *source, uintptr_t reason, int *handled)
{
    return send_to_element(opaque, source, [&](Window *window, HELEMENT element, HELEMENT origin) {
        SBOOL consumed = false;
        int status = window->api->SciterSendEvent(element, command, origin, reason, &consumed);
        if (status == SCDOM_OK) *handled = consumed != 0;
        return status;
    });
}

int event_post(void *opaque, unsigned command, void *source, uintptr_t reason)
{
    return send_to_element(opaque, source, [&](Window *window, HELEMENT element, HELEMENT origin) {
        return window->api->SciterPostEvent(element, command, origin, reason);
    });
}

#include "sciter_event_payloads.inc"

const SciterEventOperations event_operations = {
    prepare_window_event,
    prepare_element_event,
    event_window_subscribe,
    mark_element_asset,
    event_element_subscribe,
    event_close,
    event_active,
    event_release,
    event_group,
    event_initialization,
    event_method_id,
    event_method_empty,
    event_method_value,
    event_behavior,
    event_timer_id,
    event_listener,
    event_target,
    event_source,
    event_copy_data,
    event_behavior_name,
    event_arrival,
    event_arrival_uri,
    event_arrival_bytes,
    event_request_data,
    event_http_request,
    event_set_timer,
    event_egl_proc,
    event_egl_send,
    event_request_frame,
    event_request_paint,
    event_send,
    event_post,
    event_mouse,
    event_key,
    event_focus,
    event_scroll,
    event_gesture,
    event_legacy_gesture,
    event_exchange,
    set_event_field<HANDLE_MOUSE, MOUSE_PARAMS, &MOUSE_PARAMS::cursor_type, unsigned>,
    set_event_field<HANDLE_FOCUS, FOCUS_PARAMS, &FOCUS_PARAMS::cancel, int>,
    set_event_field<HANDLE_EXCHANGE, EXCHANGE_PARAMS, &EXCHANGE_PARAMS::mode, unsigned>,
    event_dragging,
    traverse_mouse_event,
    traverse_key_event,
    fire_behavior_event,
    &SCITER_OPERATIONS
};
