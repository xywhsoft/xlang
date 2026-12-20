XL_EXPORT int xl_sciter_archive_open(void *opaque, const char *bytes, size_t length, void **result)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    SciterArchive *archive = nullptr;
    int status = window ? window->ops->archive_open(window->object, bytes, length, &archive) : XL_SCITER_CLOSED;
    *result = archive;
    return status;
}

XL_EXPORT int xl_sciter_archive_item(void *opaque, const char *path, size_t size, void **result, size_t *length)
{
    auto *archive = static_cast<SciterArchive *>(opaque);
    if (archive) return archive->ops->archive_item(archive, path, size, result, length);
    *result = nullptr;
    *length = 0;
    return XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_archive_close(void *opaque)
{
    auto *archive = static_cast<SciterArchive *>(opaque);
    return archive ? archive->ops->archive_close(archive) : 0;
}

XL_EXPORT int xl_sciter_set_resource_handler(void *opaque, xl_sciter_resource_handler handler,
                                              void *user, const xl_sciter_functor_owner *owner)
{
    auto *window = static_cast<SciterWindow *>(opaque);
    if (!window) return XL_SCITER_CLOSED;
    return window->ops->set_resource_handler(window->object, handler, user, owner);
}

XL_EXPORT int xl_sciter_clear_resource_handler(void *opaque)
{
    return xl_sciter_set_resource_handler(opaque, nullptr, nullptr, nullptr);
}

XL_EXPORT unsigned xl_sciter_resource_code(const xl_sciter_resource_view *view)
{
    return view ? view->code : 0;
}

XL_EXPORT unsigned xl_sciter_resource_type(const xl_sciter_resource_view *view)
{
    return view ? view->type : 0;
}

XL_EXPORT int xl_sciter_resource_status(const xl_sciter_resource_view *view, unsigned *status)
{
    *status = 0;
    if (!view) return XL_SCITER_CLOSED;
    if (view->code != 2) return XL_SCITER_BAD_INPUT;
    *status = view->status;
    return 0;
}

XL_EXPORT int xl_sciter_resource_uri(const xl_sciter_resource_view *view, void **data, size_t *size)
{
    *data = nullptr;
    *size = 0;
    return view ? view->uri(data, size) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_resource_bytes(const xl_sciter_resource_view *view, void **data, size_t *size, int *present)
{
    *data = nullptr;
    *size = 0;
    *present = 0;
    return view ? view->bytes(data, size, present) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_resource_element(const xl_sciter_resource_view *view, int initiator, void **element)
{
    *element = nullptr;
    return view ? view->element(initiator != 0, element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_resource_supply(const xl_sciter_resource_view *view, const char *data, size_t length)
{
    return view ? view->supply(data, length) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_resource_discard(const xl_sciter_resource_view *view)
{
    return view ? view->discard() : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_resource_request(const xl_sciter_resource_view *view, unsigned mode, void **result)
{
    *result = nullptr;
    return view ? view->request(mode, result) : XL_SCITER_CLOSED;
}

XL_EXPORT void xl_sciter_request_close(void *opaque)
{
    if (opaque) static_cast<SciterRequestHandle *>(opaque)->close();
}

XL_EXPORT int xl_sciter_request_read(void *opaque, int field, unsigned index, void **data, size_t *size)
{
    *data = nullptr;
    *size = 0;
    return opaque ? static_cast<SciterRequestHandle *>(opaque)->read(field, index, data, size) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_request_info(void *opaque, int field, unsigned *value, unsigned *other)
{
    *value = *other = 0;
    return opaque ? static_cast<SciterRequestHandle *>(opaque)->info(field, value, other) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_request_element(void *opaque, void **element)
{
    *element = nullptr;
    return opaque ? static_cast<SciterRequestHandle *>(opaque)->element(element) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_request_header(void *opaque, int response, const char *name, size_t name_size,
                                        const char *value, size_t value_size)
{
    return opaque ? static_cast<SciterRequestHandle *>(opaque)->header(response != 0, name, name_size, value, value_size)
                  : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_request_set_type(void *opaque, int encoding, const char *text, size_t size)
{
    return opaque ? static_cast<SciterRequestHandle *>(opaque)->set_type(encoding != 0, text, size) : XL_SCITER_CLOSED;
}

XL_EXPORT int xl_sciter_request_write(void *opaque, int action, unsigned status, const char *bytes, size_t size)
{
    return opaque ? static_cast<SciterRequestHandle *>(opaque)->write(action, status, bytes, size) : XL_SCITER_CLOSED;
}
