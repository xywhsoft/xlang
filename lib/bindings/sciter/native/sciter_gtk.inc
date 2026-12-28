#if !defined(_WIN32) && !defined(SCITER_STANDARD)
// The host can keep a reference to a destroyed widget. Keep the callback
// tag on the GObject until finalization, independent of the xlang handle.
struct GtkOwner {
    Window *window;
};

UINT SC_CALLBACK widget_notification(LPSCITER_CALLBACK_NOTIFICATION notification, LPVOID tag)
{
    auto *owner = static_cast<GtkOwner *>(tag);
    return on_engine_notification(notification, owner->window);
}

void on_widget_destroy(void *widget, void *opaque)
{
    auto *owner = static_cast<GtkOwner *>(opaque);
    Window *window = owner->window;
    if (!window) return;
    WindowCall call(window);
    owner->window = nullptr;
    window->owned_widget = nullptr;
    if (window->handle) invalidate_window(window);
    gtk.unref(widget);
}
#endif

void *open_gtk_widget(const char *path, int width, int height)
{
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
    try {
        if (!legacy_gtk() || !gtk.ref_sink || !gtk.unref || !gtk.set_data) return nullptr;
        const ISciterAPI *api = load_engine(path);
        if (!api || !api->SciterCreateWidget) return nullptr;
        auto window = std::make_unique<Window>();
        auto owner = std::make_unique<GtkOwner>();
        owner->window = window.get();
        window->api = api;
        window->embedded = true;
        RECT bounds = {0, 0, width, height};
        auto child = api->SciterCreateWidget(&bounds);
        if (!child) return nullptr;
        // Hold one reference even before the host adds the widget to its
        // container and while it moves the widget between containers.
        gtk.ref_sink(child);
        if (!gtk.connect(child, "destroy", on_widget_destroy, owner.get(), nullptr, G_CONNECT_AFTER)) {
            gtk.destroy(child);
            gtk.unref(child);
            return nullptr;
        }
        window->handle = child;
        window->owned_widget = child;
        auto *tag = owner.release();
        gtk.set_data(child, "xlang-sciter-owner", tag, [](void *p) { delete static_cast<GtkOwner *>(p); });
        api->SciterSetCallback(child, widget_notification, tag);
        return window.release();
    } catch (...) {
        return nullptr;
    }
#else
    (void)path;
    (void)width;
    (void)height;
    return nullptr;
#endif
}

void *gtk_handle(void *opaque)
{
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
    auto *window = static_cast<Window *>(opaque);
    if (window->resource_thread == std::this_thread::get_id() && window_accepts_values(window))
        return window->owned_widget;
#else
    (void)opaque;
#endif
    return nullptr;
}
