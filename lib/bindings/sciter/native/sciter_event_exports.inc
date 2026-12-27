XL_EXPORT int xl_sciter_event_prepare_window(void *window, void **result)
{
    auto *wrapped = static_cast<SciterWindow *>(window);
    *result = nullptr;
    return wrapped ? wrapped->ops->dom->events->prepare_window(wrapped->object, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_prepare_element(void *element, void **result)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *result = nullptr;
    return wrapped ? wrapped->ops->events->prepare_element(element, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_window_subscribe(void *window, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription)
{
    auto *wrapped = static_cast<SciterWindow *>(window);
    auto *prepared = static_cast<SciterEventSubscription *>(subscription);
    if (!wrapped || !prepared) return XL_SCITER_CLOSED;
    if (wrapped->ops->dom->events != prepared->ops) return XL_SCITER_WRONG_ENGINE;
    return prepared->ops->window_subscribe(wrapped->object, mask, invoke, user, owner, subscription);
}

XL_EXPORT int xl_sciter_event_mark_asset(void *element, const char *name, size_t length, void *subscription)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *prepared = static_cast<SciterEventSubscription *>(subscription);
    if (!wrapped || !prepared) return XL_SCITER_CLOSED;
    if (wrapped->ops->events != prepared->ops) return XL_SCITER_WRONG_ENGINE;
    return prepared->ops->mark_element_asset(element, name, length, subscription);
}

XL_EXPORT int xl_sciter_event_element_subscribe(void *element, unsigned mask, xl_sciter_event_handler invoke, void *user, const xl_sciter_functor_owner *owner, void *subscription)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *prepared = static_cast<SciterEventSubscription *>(subscription);
    if (!wrapped || !prepared) return XL_SCITER_CLOSED;
    if (wrapped->ops->events != prepared->ops) return XL_SCITER_WRONG_ENGINE;
    return prepared->ops->element_subscribe(element, mask, invoke, user, owner, subscription);
}

XL_EXPORT int xl_sciter_event_close(void *subscription)
{
    auto *wrapped = static_cast<SciterEventSubscription *>(subscription);
    return wrapped ? wrapped->ops->close(subscription) : 0;
}

XL_EXPORT int xl_sciter_event_active(void *subscription)
{
    auto *wrapped = static_cast<SciterEventSubscription *>(subscription);
    return wrapped ? wrapped->ops->active(subscription) : 0;
}

XL_EXPORT void xl_sciter_event_release(void *subscription)
{
    auto *wrapped = static_cast<SciterEventSubscription *>(subscription);
    if (wrapped) wrapped->ops->release(subscription);
}

XL_EXPORT unsigned xl_sciter_event_group(const xl_sciter_event_view *view)
{
    return view ? view->ops->group(view) : 0;
}

XL_EXPORT int xl_sciter_event_initialization(const xl_sciter_event_view *view, unsigned *command)
{
    *command = 0;
    return view ? view->ops->initialization(view, command) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_method_id(const xl_sciter_event_view *view, unsigned *method)
{
    if (!method) return XL_SCITER_BAD_INPUT;
    *method = 0;
    return view ? view->ops->method_id(view, method) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_method_empty(const xl_sciter_event_view *view, int empty)
{
    return view ? view->ops->method_empty(view, empty) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_method_value(const xl_sciter_event_view *view, void *input)
{
    auto *value = static_cast<SciterValue *>(input);
    if (!view || !value) return XL_SCITER_CLOSED;
    if (view->ops->engine != value->ops) return XL_SCITER_WRONG_ENGINE;
    return view->ops->method_value(view, value);
}

XL_EXPORT int xl_sciter_event_behavior(const xl_sciter_event_view *view, unsigned *command, uintptr_t *reason)
{
    *command = 0;
    *reason = 0;
    return view ? view->ops->behavior(view, command, reason) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_timer_id(const xl_sciter_event_view *view, uintptr_t *timer_id)
{
    *timer_id = 0;
    return view ? view->ops->timer_id(view, timer_id) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_listener(const xl_sciter_event_view *view, void **result)
{
    *result = nullptr;
    return view ? view->ops->listener(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_target(const xl_sciter_event_view *view, void **result)
{
    *result = nullptr;
    return view ? view->ops->target(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_source(const xl_sciter_event_view *view, void **result)
{
    *result = nullptr;
    return view ? view->ops->source(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_copy_data(const xl_sciter_event_view *view, void **result)
{
    *result = nullptr;
    SciterValue *copied = nullptr;
    int status = view ? view->ops->copy_data(view, &copied) : XL_SCITER_CLOSED;
    *result = copied;
    return status;
}

XL_EXPORT int xl_sciter_event_behavior_name(const xl_sciter_event_view *view, void **data, size_t *length)
{
    *data = nullptr;
    *length = 0;
    return view ? view->ops->behavior_name(view, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_arrival(const xl_sciter_event_view *view, unsigned *type, unsigned *status, unsigned *size)
{
    *type = *status = *size = 0;
    return view ? view->ops->arrival(view, type, status, size) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_arrival_uri(const xl_sciter_event_view *view, void **data, size_t *length)
{
    *data = nullptr;
    *length = 0;
    return view ? view->ops->arrival_uri(view, data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_arrival_bytes(const xl_sciter_event_view *view, void **data, size_t *length, int *present)
{
    *data = nullptr;
    *length = 0;
    *present = 0;
    return view ? view->ops->arrival_bytes(view, data, length, present) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_request_data(void *element, const char *url, size_t length, unsigned type, void *source)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *origin = static_cast<SciterDomHandle *>(source);
    if (wrapped && origin && wrapped->ops != origin->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped ? wrapped->ops->events->request_data(element, url, length, type, source) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_http_request(void *element, unsigned type, unsigned method, const char *const *names, const char *const *values, int count, const char *url, size_t length)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->events->http_request(element, type, method, names, values, count, url, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_set_timer(void *element, unsigned milliseconds, uintptr_t timer_id)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->events->set_timer(element, milliseconds, timer_id) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_egl_proc(void *element, const char *name, size_t length, void **address)
{
    if (!address) return XL_SCITER_BAD_INPUT;
    *address = nullptr;
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->events->egl_proc(element, name, length, address) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_egl_send(void *element, unsigned command, uintptr_t reason)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->events->egl_send(element, command, reason) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_request_frame(void *element, unsigned command, uintptr_t reason)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->events->request_frame(element, command, reason) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_request_paint(void *element)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->events->request_paint(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_send(void *element, unsigned command, void *source, uintptr_t reason, int *handled)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    *handled = 0;
    auto *origin = static_cast<SciterDomHandle *>(source);
    if (wrapped && origin && wrapped->ops != origin->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped ? wrapped->ops->events->send(element, command, source, reason, handled) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_post(void *element, unsigned command, void *source, uintptr_t reason)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    auto *origin = static_cast<SciterDomHandle *>(source);
    if (wrapped && origin && wrapped->ops != origin->ops) return XL_SCITER_WRONG_ENGINE;
    return wrapped ? wrapped->ops->events->post(element, command, source, reason) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_mouse(const xl_sciter_event_view *view, xl_sciter_mouse_event *result)
{
    *result = {};
    return view ? view->ops->mouse(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_key(const xl_sciter_event_view *view, xl_sciter_key_event *result)
{
    *result = {};
    return view ? view->ops->key(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_focus(const xl_sciter_event_view *view, xl_sciter_focus_event *result)
{
    *result = {};
    return view ? view->ops->focus(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_scroll(const xl_sciter_event_view *view, xl_sciter_scroll_event *result)
{
    *result = {};
    return view ? view->ops->scroll(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_gesture(const xl_sciter_event_view *view, xl_sciter_gesture_event *result)
{
    *result = {};
    return view ? view->ops->gesture(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_legacy_gesture(const xl_sciter_event_view *view, xl_sciter_legacy_gesture_event *result)
{
    *result = {};
    return view ? view->ops->legacy_gesture(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_exchange(const xl_sciter_event_view *view, xl_sciter_exchange_event *result)
{
    *result = {};
    return view ? view->ops->exchange(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_mouse_cursor(const xl_sciter_event_view *view, unsigned cursor)
{
    return view ? view->ops->mouse_cursor(view, cursor) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_focus_cancel(const xl_sciter_event_view *view, int cancel)
{
    return view ? view->ops->focus_cancel(view, cancel != 0) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_exchange_mode(const xl_sciter_event_view *view, unsigned mode)
{
    return view ? view->ops->exchange_mode(view, mode) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_dragging(const xl_sciter_event_view *view, void **result)
{
    *result = nullptr;
    return view ? view->ops->dragging(view, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_traverse_mouse(void *element, xl_sciter_mouse_event event, void *dragging, int *handled)
{
    auto *target = static_cast<SciterDomHandle *>(element);
    auto *dragged = static_cast<SciterDomHandle *>(dragging);
    *handled = 0;
    if (!target) return XL_SCITER_CLOSED;
    if (dragged && target->ops != dragged->ops) return XL_SCITER_WRONG_ENGINE;
    return target->ops->events->traverse_mouse(element, event, dragging, handled);
}

XL_EXPORT int xl_sciter_event_traverse_key(void *element, xl_sciter_key_event event, int *handled)
{
    auto *target = static_cast<SciterDomHandle *>(element);
    *handled = 0;
    return target ? target->ops->events->traverse_key(element, event, handled) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_event_fire(void *element, unsigned command, void *source, uintptr_t reason, const char *name,
                                   size_t name_length, int has_name, void *data, int post, int *handled)
{
    auto *target = static_cast<SciterDomHandle *>(element);
    auto *origin = static_cast<SciterDomHandle *>(source);
    auto *value = static_cast<SciterValue *>(data);
    *handled = 0;
    if (!target) return XL_SCITER_CLOSED;
    const auto *events = target->ops->events;
    if ((origin && target->ops != origin->ops) || (value && value->ops != events->engine))
        return XL_SCITER_WRONG_ENGINE;
    return events->fire(element, command, source, reason, name, name_length, has_name, value, post, handled);
}
