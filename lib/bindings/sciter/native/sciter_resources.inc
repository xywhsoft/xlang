static_assert(SC_LOAD_DATA == 1 && SC_DATA_LOADED == 2);
static_assert(LOAD_OK == 0 && LOAD_DISCARD == 1 && LOAD_DELAYED == 2 && LOAD_MYSELF == 3);
static_assert(REQUEST_OK == 0 && REQUEST_FAILURE == 2 && REQUEST_NOTSUPPORTED == 3);

bool valid_resource_text(const char *text, size_t length)
{
    return !length || (text && !std::memchr(text, 0, length));
}

// An HSARCHIVE borrows its backing storage. It does not borrow a window.
// The API table is pinned with the validated module for the process lifetime.
struct ArchiveData final : SciterArchive {
    const ISciterAPI *api;
    std::vector<BYTE> storage;
    HSARCHIVE handle = nullptr;
};

int open_archive(void *opaque, const char *bytes, size_t length, SciterArchive **result)
{
    *result = nullptr;
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    auto *api = window->api;
    if (!api->SciterOpenArchive || !api->SciterGetArchiveItem || !api->SciterCloseArchive)
        return XL_SCITER_UNSUPPORTED;
    if (!bytes || !length || length > (std::numeric_limits<UINT>::max)()) return XL_SCITER_BAD_INPUT;
    try {
        auto archive = std::make_unique<ArchiveData>();
        archive->ops = &SCITER_OPERATIONS;
        archive->api = api;
        archive->storage.assign(bytes, bytes + length);
        archive->handle = api->SciterOpenArchive(archive->storage.data(), static_cast<UINT>(length));
        if (!archive->handle) return XL_SCITER_REJECTED;
        *result = archive.release();
        return 0;
    } catch (const std::bad_alloc &) {
        return XL_SCITER_NO_MEMORY;
    } catch (...) {
        return XL_SCITER_BAD_INPUT;
    }
}

int archive_item(SciterArchive *opaque, const char *path, size_t size, void **result, size_t *length)
{
    *result = nullptr;
    *length = 0;
    auto *archive = static_cast<ArchiveData *>(opaque);
    if (!size || size > (std::numeric_limits<int>::max)() || !valid_resource_text(path, size))
        return XL_SCITER_BAD_INPUT;
    try {
        auto key = wide(path, size);
        LPCBYTE data = nullptr;
        UINT count = 0;
        if (!archive->api->SciterGetArchiveItem(archive->handle, key.c_str(), &data, &count))
            return XL_SCITER_REJECTED;
        if (count && !data) return XL_SCITER_REJECTED;
        // A subsequent lookup or close can invalidate the engine's address.
        if (count) {
            auto *copy = std::malloc(count);
            if (!copy) return XL_SCITER_NO_MEMORY;
            std::memcpy(copy, data, count);
            *result = copy;
        }
        *length = count;
        return 0;
    } catch (const std::bad_alloc &) {
        return XL_SCITER_NO_MEMORY;
    } catch (...) {
        return XL_SCITER_BAD_INPUT;
    }
}

int close_archive(SciterArchive *opaque)
{
    std::unique_ptr<ArchiveData> archive(static_cast<ArchiveData *>(opaque));
    return archive->api->SciterCloseArchive(archive->handle) ? 0 : XL_SCITER_REJECTED;
}

struct ResourceRequest final : SciterRequestHandle {
    Window *window;
    ResourceRequest *previous = nullptr;
    ResourceRequest *next = nullptr;
    LPSciterRequestAPI api;
    HREQUEST id;
    std::basic_string<WCHAR> location;
    unsigned mode;
    bool busy = false;
    bool retiring = false;

    ResourceRequest(Window *owner, LPSciterRequestAPI table, const SCN_LOAD_DATA &source, unsigned action)
        : window(owner), api(table), id(source.requestId), location(source.uri), mode(action) {}

    void link()
    {
        next = window->requests;
        if (next) next->previous = this;
        window->requests = this;
    }

    // Remove the link before invoking the engine. Completing a request can synchronously
    // issue notifications, close another request or tear down the entire document.
    void detach()
    {
        auto *host = window;
        if (previous) previous->next = next;
        else host->requests = next;
        if (next) next->previous = previous;
        window = nullptr;
        if (busy) return; // Engine teardown during a request call. Drop its reference on return.
        busy = true;
        if (host->handle && mode == LOAD_DELAYED)
            host->api->SciterDataReadyAsync(host->handle, location.c_str(), nullptr, 0, id);
        if (host->handle && mode == LOAD_MYSELF)
            api->RequestSetFailed(id, 499, nullptr, 0);
        api->RequestUnUse(id);
        id = nullptr;
        busy = false;
    }

    void close() override
    {
        if (retiring) return;
        retiring = true;
        if (busy) return;
        if (window) {
            WindowCall call(window);
            detach();
        }
        delete this;
    }

    template<class Action> int call(Action action)
    {
        if (retiring || !window_accepts_values(window)) return XL_SCITER_CLOSED;
        if (busy || window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
        WindowCall pin(window);
        busy = true;
        int status;
        try {
            status = action();
        } catch (const std::bad_alloc &) {
            status = XL_SCITER_NO_MEMORY;
        } catch (...) {
            status = XL_SCITER_BAD_INPUT;
        }
        if (!window && id) api->RequestUnUse(std::exchange(id, nullptr));
        busy = false;
        if (retiring) {
            if (window) detach();
            delete this;
        }
        return status;
    }

    int read(int field, unsigned index, void **data, size_t *size) override
    {
        return call([&]() -> int {
            DomText text;
            int status;
            switch (field) {
            case 0: status = api->RequestUrl(id, DomText::narrow_text, &text); break;
            case 1: status = api->RequestContentUrl(id, DomText::narrow_text, &text); break;
            case 2: {
                LPCSTR method = nullptr;
#ifdef SCITER_STANDARD
                status = api->RequestGetRequestType(id, &method);
#else
                REQUEST_RQ_TYPE type{};
                status = api->RequestGetRequestType(id, &type);
                switch (type) {
                case RRT_GET: method = "GET"; break;
                case RRT_POST: method = "POST"; break;
                case RRT_PUT: method = "PUT"; break;
                case RRT_DELETE: method = "DELETE"; break;
                default: break;
                }
#endif
                if (status != REQUEST_OK) return status;
                if (!method) return REQUEST_NOTSUPPORTED;
                DomText::narrow_text(method, static_cast<UINT>(std::strlen(method)), &text);
                break;
            }
            case 3: status = api->RequestGetReceivedDataType(id, DomText::narrow_text, &text); break;
            case 4: status = api->RequestGetProxyHost(id, DomText::narrow_text, &text); break;
            case 5: status = api->RequestGetData(id, DomText::byte_text, &text); break;
            case 6: status = api->RequestGetNthParameterName(id, index, DomText::wide_text, &text); break;
            case 7: status = api->RequestGetNthParameterValue(id, index, DomText::wide_text, &text); break;
            case 8: status = api->RequestGetNthRqHeaderName(id, index, DomText::wide_text, &text); break;
            case 9: status = api->RequestGetNthRqHeaderValue(id, index, DomText::wide_text, &text); break;
            case 10: status = api->RequestGetNthRspHeaderName(id, index, DomText::wide_text, &text); break;
            case 11: status = api->RequestGetNthRspHeaderValue(id, index, DomText::wide_text, &text); break;
            default: return XL_SCITER_BAD_INPUT;
            }
            if (status != REQUEST_OK) return status;
            return text.take(data, size, nullptr);
        });
    }

    int info(int field, unsigned *value, unsigned *other) override
    {
        return call([&]() -> int {
            switch (field) {
            case 0: {
                SciterResourceType type{};
                int status = api->RequestGetRequestedDataType(id, &type);
                *value = type;
                return status;
            }
            case 1: return api->RequestGetNumberOfParameters(id, value);
            case 2: return api->RequestGetNumberOfRqHeaders(id, value);
            case 3: return api->RequestGetNumberOfRspHeaders(id, value);
            case 4: return api->RequestGetTimes(id, value, other);
            case 5: {
                REQUEST_STATE state{};
                int status = api->RequestGetCompletionStatus(id, &state, other);
                *value = state;
                return status;
            }
            case 6: return api->RequestGetProxyPort(id, value);
            case 7: {
#ifdef SCITER_STANDARD
                return REQUEST_NOTSUPPORTED;
#else
                REQUEST_RQ_TYPE type{};
                int status = api->RequestGetRequestType(id, &type);
                *value = type;
                return status;
#endif
            }
            default: return XL_SCITER_BAD_INPUT;
            }
        });
    }

    int element(void **result) override
    {
#ifdef SCITER_STANDARD
        return call([&]() -> int {
            if (!api->RequestGetRequestor) return REQUEST_NOTSUPPORTED;
            HELEMENT element = nullptr;
            int status = api->RequestGetRequestor(id, &element);
            return status == REQUEST_OK ? hold_dom(window, element, result) : status;
        });
#else
        (void)result;
        return window ? int(REQUEST_NOTSUPPORTED) : XL_SCITER_CLOSED;
#endif
    }

    int header(bool response, const char *name, size_t n, const char *value, size_t v) override
    {
        return call([&]() -> int {
            if (mode != LOAD_MYSELF) return XL_SCITER_REJECTED;
            if (!n || !valid_resource_text(name, n) || !valid_resource_text(value, v)) return XL_SCITER_BAD_INPUT;
            auto key = wide(name, n);
            auto content = wide(value, v);
            return (response ? api->RequestSetRspHeader : api->RequestSetRqHeader)(id, key.c_str(), content.c_str());
        });
    }

    int set_type(bool encoding, const char *data, size_t length) override
    {
        return call([&]() -> int {
            if (mode != LOAD_MYSELF) return XL_SCITER_REJECTED;
            if (!length || !valid_resource_text(data, length)) return XL_SCITER_BAD_INPUT;
            std::string content(data, length);
            return (encoding ? api->RequestSetReceivedDataEncoding : api->RequestSetReceivedDataType)(id, content.c_str());
        });
    }

    int write(int action, unsigned status, const char *bytes, size_t count) override
    {
        return call([&]() -> int {
            if ((!bytes && count) || count > (std::numeric_limits<UINT>::max)()) return XL_SCITER_BAD_INPUT;
            auto data = count ? reinterpret_cast<LPCBYTE>(bytes) : nullptr;
            auto length = static_cast<UINT>(count);
            if (action == 3) {
                if (mode != LOAD_DELAYED) return XL_SCITER_REJECTED;
                if (!window->api->SciterDataReadyAsync(window->handle, location.c_str(), data, length, id))
                    return XL_SCITER_REJECTED;
            } else {
                if (mode != LOAD_MYSELF) return XL_SCITER_REJECTED;
                if (action == 0) return api->RequestAppendDataChunk(id, data, length);
                if (action != 1 && action != 2) return XL_SCITER_BAD_INPUT;
                int rc = (action == 1 ? api->RequestSetSucceeded : api->RequestSetFailed)(id, status, data, length);
                if (rc != REQUEST_OK) return rc;
            }
            mode = LOAD_OK;
            return REQUEST_OK;
        });
    }
};

struct ResourceNotice final : xl_sciter_resource_view {
    Window *window;
    const SCN_LOAD_DATA *load = nullptr;
    LPCWSTR location;
    LPCBYTE content;
    UINT length;
    mutable unsigned decision = LOAD_OK;
    mutable bool decided = false;

    ResourceNotice(Window *host, const SCN_LOAD_DATA &item)
        : xl_sciter_resource_view(item.code, item.dataType, 0), window(host), load(&item),
          location(item.uri), content(item.outData), length(item.outDataSize) {}

    ResourceNotice(Window *host, const SCN_DATA_LOADED &item)
        : xl_sciter_resource_view(item.code, item.dataType, item.status), window(host),
          location(item.uri), content(item.data), length(item.dataSize) {}

    int uri(void **data, size_t *size) const override
    {
        if (!location) return XL_SCITER_BAD_INPUT;
        auto count = std::char_traits<WCHAR>::length(location);
        if (count > (std::numeric_limits<UINT>::max)()) return XL_SCITER_BAD_INPUT;
        return copy_utf16(location, static_cast<UINT>(count), data, size);
    }

    int bytes(void **data, size_t *size, int *present) const override
    {
        DomText copy;
        DomText::byte_text(content, length, &copy);
        return copy.take(data, size, present);
    }

    int element(bool initiator, void **result) const override
    {
        if (!load) return XL_SCITER_BAD_INPUT;
        return hold_dom(window, initiator ? load->initiator : load->principal, result);
    }

    int available() const
    {
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        if (!load) return XL_SCITER_BAD_INPUT;
        return decided ? XL_SCITER_REJECTED : int(REQUEST_OK);
    }

    int supply(const char *data, size_t count) const override
    {
        int check = available();
        if (check) return check;
        if (!document_size_valid(data, count)) return XL_SCITER_BAD_INPUT;
        decided = true;
        auto input = reinterpret_cast<LPCBYTE>(count ? data : "");
        if (window->api->SciterDataReady(window->handle, location, input, static_cast<UINT>(count)))
            return REQUEST_OK;
        decided = false;
        return XL_SCITER_REJECTED;
    }

    int discard() const override
    {
        int check = available();
        if (check) return check;
        decided = true;
        decision = LOAD_DISCARD;
        return REQUEST_OK;
    }

    int request(unsigned mode, void **result) const override
    {
        int check = available();
        if (check) return check;
        if (mode != LOAD_OK && mode != LOAD_MYSELF && mode != LOAD_DELAYED) return XL_SCITER_BAD_INPUT;
        if (!load->requestId || !location) return REQUEST_NOTSUPPORTED;
        auto *api = window->api->GetSciterRequestAPI();
        if (!api) return REQUEST_NOTSUPPORTED;
        try {
            auto request = std::make_unique<ResourceRequest>(window, api, *load, mode);
            int status = api->RequestUse(request->id);
            if (status != REQUEST_OK) return status;
            request->link();
            *result = static_cast<SciterRequestHandle *>(request.release());
            if (mode != LOAD_OK) {
                decision = mode;
                decided = true;
            }
            return REQUEST_OK;
        } catch (...) {
            return XL_SCITER_NO_MEMORY;
        }
    }
};

void replace_resources(Window *window, ResourceHandler next)
{
    auto old = std::exchange(window->resources, next);
    if (old.invoke) old.owner.Drop(old.user);
}

void clear_resources(Window *window)
{
    replace_resources(window, {});
    while (auto *request = window->requests) {
        request->detach();
        if (!request->busy && request->retiring) delete request;
    }
}

int set_resource_handler(void *opaque, xl_sciter_resource_handler handler, void *user,
                         const xl_sciter_functor_owner *owner)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    WindowCall pin(window);
    if (handler) {
        if (!owner || !owner->Hold || !owner->Drop || !user) return XL_SCITER_BAD_INPUT;
        if (!owner->Hold(user)) return XL_SCITER_NO_MEMORY;
        replace_resources(window, {handler, user, *owner});
    } else {
        replace_resources(window, {});
    }
    return REQUEST_OK;
}

UINT resource_notification(Window *window, LPSCITER_CALLBACK_NOTIFICATION notification)
{
    if (window->resource_thread != std::this_thread::get_id() ||
        !window_accepts_values(window) || !window->resources.invoke) return LOAD_OK;
    // The handler may replace itself, supply nested imports, or close its window.
    FunctorExecution execution(window);
    DomCall call(window);
    auto handler = window->resources;
    bool loading = notification->code == SC_LOAD_DATA;
    if (!handler.owner.Hold(handler.user)) return loading ? LOAD_DISCARD : LOAD_OK;
    ResourceNotice view = loading
        ? ResourceNotice(window, *reinterpret_cast<LPSCN_LOAD_DATA>(notification))
        : ResourceNotice(window, *reinterpret_cast<LPSCN_DATA_LOADED>(notification));
    int status = handler.invoke(&view, handler.user);
    handler.owner.Drop(handler.user);
    if (loading && !view.decided && (status != 0 || !window_accepts_values(window))) return LOAD_DISCARD;
    return view.decision;
}
