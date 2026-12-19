XL_EXPORT int xl_sciter_image_paint(void *handle, xl_sciter_painter callback, void *user)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->paint(callback, user) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_image_open(void *handle, int mode, unsigned width, unsigned height, unsigned format,
                                    const char *bytes, size_t size, void **result)
{
    *result = nullptr;
    auto *window = static_cast<SciterWindow *>(handle);
    if (!window) return XL_SCITER_CLOSED;
    return window->ops->image_open(window->object, mode, width, height, format, bytes, size, result);
}

XL_EXPORT void xl_sciter_graphic_close(void *handle)
{
    delete static_cast<SciterGraphic *>(handle);
}

XL_EXPORT int xl_sciter_graphic_copy(void *handle, int draw, void **result)
{
    *result = nullptr;
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->copy(draw != 0, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_image_info(void *handle, unsigned *width, unsigned *height, int *alpha)
{
    *width = *height = 0;
    *alpha = 0;
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->info(width, height, alpha) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_image_save(void *handle, unsigned encoding, unsigned quality, void **data, size_t *size)
{
    *data = nullptr;
    *size = 0;
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->save(encoding, quality, data, size) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_image_color(void *handle, unsigned r, unsigned g, unsigned b, unsigned a, unsigned *value)
{
    *value = 0;
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->color(r, g, b, a, value) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_image_clear(void *handle, unsigned color)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->clear(color) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_graphic_draw(void *handle, int op, unsigned arg, float x, float y,
                                     float z, float w, float a, float b)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->draw(op, arg, x, y, z, w, a, b) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_graphic_map(void *handle, int inverse, float x, float y, float *px, float *py)
{
    *px = x;
    *py = y;
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->map(inverse != 0, px, py) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_graphic_image(void *handle, void *source, float x, float y, float width, float height,
                                      unsigned left, unsigned top, unsigned sw, unsigned sh, float opacity)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    auto *src = static_cast<SciterGraphic *>(source);
    if (!object || !src) return XL_SCITER_CLOSED;
    if (object->engine != src->engine) return XL_SCITER_WRONG_ENGINE;
    return object->image(src, x, y, width, height, left, top, sw, sh, opacity);
}

XL_EXPORT int xl_sciter_path_open(void *handle, void **result)
{
    *result = nullptr;
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->path(result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_path_copy(void *handle, void **result)
{
    *result = nullptr;
    auto *path = static_cast<SciterPath *>(handle);
    return path ? path->copy(result) : XL_SCITER_CLOSED;
}

XL_EXPORT void xl_sciter_path_close(void *handle)
{
    delete static_cast<SciterPath *>(handle);
}

XL_EXPORT int xl_sciter_path_edit(void *handle, int op, unsigned flags, float x, float y,
                                  float z, float w, float a, float b)
{
    auto *path = static_cast<SciterPath *>(handle);
    return path ? path->edit(op, flags, x, y, z, w, a, b) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_graphic_path(void *handle, void *source, unsigned mode, float opacity)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    auto *path = static_cast<SciterPath *>(source);
    if (!object || !path) return XL_SCITER_CLOSED;
    if (object->engine != path->engine) return XL_SCITER_WRONG_ENGINE;
    return object->apply(path, mode, opacity);
}

XL_EXPORT int xl_sciter_graphic_points(void *handle, int op, float x, float y, float z, float w,
                                       const float *coords, size_t length)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->points(op, x, y, z, w, coords, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_graphic_gradient(void *handle, int op, float x, float y, float z, float w,
                                         const xl_sciter_stop *stops, size_t length)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    return object ? object->gradient(op, x, y, z, w, stops, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_element_image(void *handle, void **result)
{
    *result = nullptr;
    auto *element = static_cast<SciterDomHandle *>(handle);
    return element ? element->ops->element_image(handle, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_text_open(void *handle, const char *text, size_t length, const char *style,
                                  size_t style_length, int explicit_style, void **result)
{
    *result = nullptr;
    auto *element = static_cast<SciterDomHandle *>(handle);
    if (!element) return XL_SCITER_CLOSED;
    return element->ops->text_open(handle, text, length, style, style_length, explicit_style, result);
}

XL_EXPORT int xl_sciter_text_copy(void *handle, void **result)
{
    *result = nullptr;
    auto *text = static_cast<SciterText *>(handle);
    return text ? text->copy(result) : XL_SCITER_CLOSED;
}

XL_EXPORT void xl_sciter_text_close(void *handle)
{
    delete static_cast<SciterText *>(handle);
}

XL_EXPORT int xl_sciter_text_metrics(void *handle, float *minimum, float *maximum, float *height,
                                     float *ascent, float *descent, unsigned *lines)
{
    *minimum = *maximum = *height = *ascent = *descent = 0;
    *lines = 0;
    auto *text = static_cast<SciterText *>(handle);
    return text ? text->metrics(minimum, maximum, height, ascent, descent, lines) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_text_box(void *handle, float width, float height)
{
    auto *text = static_cast<SciterText *>(handle);
    return text ? text->box(width, height) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_graphic_text(void *handle, void *source, float x, float y, unsigned position)
{
    auto *object = static_cast<SciterGraphic *>(handle);
    auto *text = static_cast<SciterText *>(source);
    if (!object || !text) return XL_SCITER_CLOSED;
    if (object->engine != text->engine) return XL_SCITER_WRONG_ENGINE;
    return object->text(text, x, y, position);
}

static int wrap_graphic_value(void *owner, SciterGraphic *image, SciterPath *path, void **result)
{
    *result = nullptr;
    auto *window = static_cast<SciterWindow *>(owner);
    if (!window) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    int status = window->ops->graphic_wrap(window->object, image, path, &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_image_value(void *window, void *image, void **result)
{
    return wrap_graphic_value(window, static_cast<SciterGraphic *>(image), nullptr, result);
}

XL_EXPORT int xl_sciter_path_value(void *window, void *path, void **result)
{
    return wrap_graphic_value(window, nullptr, static_cast<SciterPath *>(path), result);
}

XL_EXPORT int xl_sciter_value_image(void *handle, void **result)
{
    *result = nullptr;
    auto *value = static_cast<SciterValue *>(handle);
    return value ? value->ops->graphic_unwrap(value, false, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_value_path(void *handle, void **result)
{
    *result = nullptr;
    auto *value = static_cast<SciterValue *>(handle);
    return value ? value->ops->graphic_unwrap(value, true, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_text_value(void *owner, void *source, void **result)
{
    *result = nullptr;
    auto *window = static_cast<SciterWindow *>(owner);
    if (!window) return XL_SCITER_CLOSED;
    SciterValue *value = nullptr;
    int status = window->ops->text_wrap(window->object, static_cast<SciterText *>(source), &value);
    *result = value;
    return status;
}

XL_EXPORT int xl_sciter_value_text_layout(void *handle, void **result)
{
    *result = nullptr;
    auto *value = static_cast<SciterValue *>(handle);
    return value ? value->ops->text_unwrap(value, result) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_canvas_visit(void *graphic, xl_sciter_canvas_visitor visitor, void *user)
{
    auto *g = static_cast<SciterGraphic *>(graphic);
    return g ? g->visit(visitor, user) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_canvas_matches(void *graphic, const xl_sciter_canvas_view *view, int *matches)
{
    *matches = 0;
    auto *g = static_cast<SciterGraphic *>(graphic);
    return g ? g->matches(view, matches) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_canvas_dc(void *graphic, unsigned kind, xl_sciter_dc_visitor visitor, void *user)
{
    auto *g = static_cast<SciterGraphic *>(graphic);
    return g ? g->native_dc(kind, visitor, user) : XL_SCITER_CLOSED;
}
