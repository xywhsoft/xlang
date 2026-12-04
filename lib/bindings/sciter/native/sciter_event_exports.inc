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

XL_EXPORT int xl_sciter_event_set_timer(void *element, unsigned milliseconds, uintptr_t timer_id)
{
    auto *wrapped = static_cast<SciterDomHandle *>(element);
    return wrapped ? wrapped->ops->events->set_timer(element, milliseconds, timer_id) : XL_SCITER_CLOSED;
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
