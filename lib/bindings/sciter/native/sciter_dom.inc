extern const SciterDomOperations dom_operations;
extern const SciterEventOperations event_operations;
void move_event_subscription(EventSubscription *subscription, Window *destination);

struct DomHandle : SciterDomHandle {
    Window *owner = nullptr;
    DomHandle *previous = nullptr;
    DomHandle *next = nullptr;
    void *native;
    EventSubscription *event_subscription = nullptr;
    bool element;
    size_t pins = 0;
    bool retiring = false;

    DomHandle(Window *window, void *value, bool is_element)
        : SciterDomHandle{&dom_operations}, native(value), element(is_element)
    {
        link(window);
    }

    void link(Window *window)
    {
        owner = window;
        previous = nullptr;
        next = window->dom_handles;
        if (next) next->previous = this;
        window->dom_handles = this;
    }

    void unlink()
    {
        if (previous) previous->next = next;
        else owner->dom_handles = next;
        if (next) next->previous = previous;
        owner = nullptr;
    }

    void clear()
    {
        if (!owner) return;
        Window *window = owner;
        unlink();
        if (element) window->api->Sciter_UnuseElement(static_cast<HELEMENT>(native));
        else window->api->SciterNodeRelease(static_cast<HNODE>(native));
    }

    void unpin()
    {
        if (--pins == 0 && retiring) delete this;
    }

    ~DomHandle() { clear(); }
};

void clear_dom_handles(Window *window)
{
    for (;;) {
        auto *handle = window->dom_handles;
        while (handle && handle->event_subscription) handle = handle->next;
        if (!handle) return;
        handle->clear();
    }
}

class DocumentLoad {
    WindowCall call;
    Window *window;

public:
    explicit DocumentLoad(Window *owner) : call(owner), window(owner)
    {
        window->loading_document = true;
        clear_dom_handles(window);
    }

    ~DocumentLoad() { window->loading_document = false; }
};

class DomCall {
    WindowCall call;
    Window *window;
    DomHandle *handle;

public:
    explicit DomCall(Window *owner, DomHandle *argument = nullptr)
        : call(owner), window(owner), handle(argument)
    {
        ++window->dom_calls;
        if (handle) ++handle->pins;
    }

    ~DomCall()
    {
        if (handle) handle->unpin();
        --window->dom_calls;
    }
};

DomHandle *dom_handle(void *opaque)
{
    return static_cast<DomHandle *>(static_cast<SciterDomHandle *>(opaque));
}

void dom_close(void *opaque)
{
    DomHandle *handle = dom_handle(opaque);
    if (handle->pins) {
        handle->retiring = true;
        return;
    }
    if (handle->owner) {
        DomCall call(handle->owner);
        delete handle;
    } else {
        delete handle;
    }
}

template<typename Native>
void release_dom(Window *window, Native native)
{
    if constexpr (std::is_same_v<Native, HELEMENT>) window->api->Sciter_UnuseElement(native);
    else window->api->SciterNodeRelease(native);
}

template<typename Native>
int adopt_dom(Window *window, Native native, void **result)
{
    if (!window_accepts_values(window)) {
        if (native) release_dom(window, native);
        return XL_SCITER_CLOSED;
    }
    if (!native) return SCDOM_OK;
    auto *held = new (std::nothrow) DomHandle(window, native, std::is_same_v<Native, HELEMENT>);
    if (!held) {
        release_dom(window, native);
        return XL_SCITER_NO_MEMORY;
    }
    *result = static_cast<SciterDomHandle *>(held);
    return SCDOM_OK;
}

template<typename Native>
int hold_dom(Window *window, Native native, void **result)
{
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!native) return SCDOM_OK;
    int status;
    if constexpr (std::is_same_v<Native, HELEMENT>) status = window->api->Sciter_UseElement(native);
    else status = window->api->SciterNodeAddRef(native);
    if (status != SCDOM_OK) return status;
    return adopt_dom(window, native, result);
}

template<typename Native, typename Action>
int with_dom(void *opaque, Action act)
{
    DomHandle *handle = dom_handle(opaque);
    Window *window = handle->owner;
    if (handle->retiring || !window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->sorting) return XL_SCITER_BUSY;
    if (handle->element != std::is_same_v<Native, HELEMENT>) return SCDOM_INVALID_HANDLE;
    DomCall call(window, handle);
    return act(window, static_cast<Native>(handle->native));
}

template<auto operation, typename... Args>
int window_element(void *opaque, void **result, Args... arguments)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->loading_document) return XL_SCITER_BUSY;
    DomCall call(window);
    HELEMENT element = nullptr;
    int status = (window->api->*operation)(window->handle, arguments..., &element);
    if (status != SCDOM_OK) return status;
    return hold_dom(window, element, result);
}

template<auto operation>
int window_dom_root(void *opaque, void **result)
{
    return window_element<operation>(opaque, result);
}

int window_dom_find(void *opaque, int x, int y, void **result)
{
    return window_element<&ISciterAPI::SciterFindElement>(opaque, result, POINT{x, y});
}

int window_dom_uid(void *opaque, unsigned id, void **result)
{
    return window_element<&ISciterAPI::SciterGetElementByUID>(opaque, result, id);
}

template<typename In, typename Out, auto operation, typename... Args>
int related_dom(void *opaque, void **result, Args... arguments)
{
    return with_dom<In>(opaque, [&](Window *window, In input) -> int {
        Out handle = nullptr;
        int status = (window->api->*operation)(input, arguments..., &handle);
        if (status != SCDOM_OK) return status;
        return hold_dom(window, handle, result);
    });
}

template<typename In, typename Out, auto operation>
int dom_relation(void *opaque, void **result)
{
    return related_dom<In, Out, operation>(opaque, result);
}

template<typename Native, auto operation>
int dom_child(void *opaque, unsigned index, void **result)
{
    return related_dom<Native, Native, operation>(opaque, result, index);
}

template<typename Native, auto operation>
int dom_number(void *opaque, unsigned *result)
{
    return with_dom<Native>(opaque, [&](Window *window, Native handle) {
        return (window->api->*operation)(handle, result);
    });
}

struct DomText {
    void *data = nullptr;
    size_t length = 0;
    int status = SCDOM_OK;
    bool present = false;

    ~DomText() { std::free(data); }

    int take(void **output, size_t *count, int *available)
    {
        if (status != SCDOM_OK) return status;
        *output = std::exchange(data, nullptr);
        *count = length;
        if (available) *available = present;
        return SCDOM_OK;
    }

    static void SC_CALLBACK wide_text(LPCWSTR characters, UINT count, LPVOID tag)
    {
        auto &text = *static_cast<DomText *>(tag);
        std::free(std::exchange(text.data, nullptr));
        text.length = 0;
        text.present = characters != nullptr;
        text.status = copy_utf16(characters, count, &text.data, &text.length);
    }

    static void SC_CALLBACK narrow_text(LPCSTR characters, UINT count, LPVOID tag)
    {
        auto &text = *static_cast<DomText *>(tag);
        std::free(std::exchange(text.data, nullptr));
        text.length = 0;
        text.present = characters != nullptr;
        if (!characters && count) {
            text.status = XL_SCITER_BAD_INPUT;
            return;
        }
        if (!count) {
            text.status = SCDOM_OK;
            return;
        }
        size_t length = count;
        if (length == (std::numeric_limits<size_t>::max)()) {
            text.status = XL_SCITER_BAD_INPUT;
            return;
        }
        auto *data = static_cast<char *>(std::malloc(length + 1));
        if (!data) {
            text.status = XL_SCITER_NO_MEMORY;
            return;
        }
        std::memcpy(data, characters, length);
        data[length] = '\0';
        text.data = data;
        text.length = length;
        text.status = SCDOM_OK;
    }

    static void SC_CALLBACK byte_text(LPCBYTE bytes, UINT count, LPVOID tag)
    {
        narrow_text(reinterpret_cast<LPCSTR>(bytes), count, tag);
    }
};

template<auto operation, auto receiver, typename Native, typename... Args>
int read_dom_text(Window *window, Native handle, void **result, size_t *count,
                  int *present, Args... arguments)
{
    DomText text;
    int status = (window->api->*operation)(handle, arguments..., receiver, &text);
    if (status != SCDOM_OK) return status;
    return text.take(result, count, present);
}

template<typename Native, auto operation, auto receiver>
int dom_text(void *opaque, void **result, size_t *count)
{
    return with_dom<Native>(opaque, [&](Window *window, Native handle) {
        return read_dom_text<operation, receiver>(window, handle, result, count, nullptr);
    });
}

template<typename Native, auto operation>
int dom_set_text(void *opaque, const char *data, size_t length)
{
    return with_dom<Native>(opaque, [&](Window *window, Native handle) -> int {
        std::basic_string<WCHAR> text;
        int status = wide_value_input(data, length, text);
        if (status != SCDOM_OK) return status;
        return (window->api->*operation)(handle, text.data(), static_cast<UINT>(text.size()));
    });
}

int dom_get_html(void *opaque, int outer, void **data, size_t *length)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT handle) {
        return read_dom_text<&ISciterAPI::SciterGetElementHtmlCB, DomText::byte_text>(
            window, handle, data, length, nullptr, outer != 0);
    });
}

int dom_set_html(void *opaque, const char *data, size_t length, unsigned where)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT handle) -> int {
        if (where > SOH_INSERT_AFTER) return SCDOM_INVALID_PARAMETER;
        if ((!data && length) || length > (std::numeric_limits<UINT>::max)())
            return XL_SCITER_BAD_INPUT;
        return window->api->SciterSetElementHtml(handle,
            reinterpret_cast<LPCBYTE>(data ? data : ""), static_cast<UINT>(length), where);
    });
}

template<auto operation, auto receiver>
int dom_indexed_attribute(void *opaque, unsigned index, void **data, size_t *length, int *present)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT handle) {
        return read_dom_text<operation, receiver>(window, handle, data, length, present, index);
    });
}

bool dom_cstring_valid(const char *data, size_t length)
{
    return length <= (std::numeric_limits<UINT>::max)() &&
           (length == 0 || (data && !std::memchr(data, '\0', length)));
}

int dom_cstring(const char *data, size_t length, std::string &name)
{
    if (!dom_cstring_valid(data, length)) return XL_SCITER_BAD_INPUT;
    try {
        name.assign(data ? data : "", length);
        return SCDOM_OK;
    } catch (const std::bad_alloc &) {
        return XL_SCITER_NO_MEMORY;
    } catch (const std::length_error &) {
        return XL_SCITER_BAD_INPUT;
    }
}

template<auto operation>
int dom_get_attribute(void *opaque, const char *key, size_t key_length,
                      void **data, size_t *length, int *present)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT handle) {
        std::string name;
        int status = dom_cstring(key, key_length, name);
        if (status != SCDOM_OK) return status;
        return read_dom_text<operation, DomText::wide_text>(
            window, handle, data, length, present, name.c_str());
    });
}

template<auto operation>
int dom_set_attribute(void *opaque, const char *key, size_t key_length,
                      const char *value, size_t value_length, int has_value)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT handle) -> int {
        std::string name;
        int status = dom_cstring(key, key_length, name);
        if (status != SCDOM_OK) return status;
        if (!has_value) return (window->api->*operation)(handle, name.c_str(), nullptr);
        if (!dom_cstring_valid(value, value_length)) return XL_SCITER_BAD_INPUT;
        std::basic_string<WCHAR> text;
        status = wide_value_input(value, value_length, text);
        if (status != SCDOM_OK) return status;
        return (window->api->*operation)(handle, name.c_str(), text.c_str());
    });
}

int dom_clear_attributes(void *opaque)
{
    return with_dom<HELEMENT>(opaque, [](Window *window, HELEMENT handle) {
        return window->api->SciterClearAttributes(handle);
    });
}

struct Selection {
    Window *window;
    xl_sciter_element_visitor visit;
    void *user;
    int status = SCDOM_OK;
};

SBOOL SC_CALLBACK visit_selected_element(HELEMENT element, LPVOID user)
{
    auto &selection = *static_cast<Selection *>(user);
    Window *window = selection.window;
    if (!window_accepts_values(window)) return true;

    selection.status = window->api->Sciter_UseElement(element);
    if (selection.status != SCDOM_OK) return true;
    const xl_sciter_element_view view{&dom_operations, window, element};
    int stop = selection.visit(&view, selection.user);
    window->api->Sciter_UnuseElement(element);
    return stop != 0 || !window_accepts_values(window);
}

template<typename Character>
int dom_selector(const char *selector, size_t length, std::basic_string<Character> &text)
{
    if constexpr (std::is_same_v<Character, char>) {
        return dom_cstring(selector, length, text);
    } else {
        if (!dom_cstring_valid(selector, length)) return XL_SCITER_BAD_INPUT;
        return wide_value_input(selector, length, text);
    }
}

template<typename Character, auto operation>
int dom_select(void *opaque, const char *selector, size_t length,
               xl_sciter_element_visitor visit, void *user)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!visit) return SCDOM_INVALID_PARAMETER;
        std::basic_string<Character> text;
        int status = dom_selector(selector, length, text);
        if (status != SCDOM_OK) return status;

        CallbackBoundary callback_scope;
        Selection selection{window, visit, user};
        status = (window->api->*operation)(element, text.c_str(), visit_selected_element, &selection);
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        if (status != SCDOM_OK) return status;
        return selection.status;
    });
}

template<typename Character, auto operation>
int dom_select_parent(void *opaque, const char *selector, size_t length, unsigned depth, void **result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        std::basic_string<Character> text;
        int status = dom_selector(selector, length, text);
        if (status != SCDOM_OK) return status;
        HELEMENT parent = nullptr;
        status = (window->api->*operation)(element, text.c_str(), depth, &parent);
        if (status != SCDOM_OK) return status;
        return hold_dom(window, parent, result);
    });
}

template<typename Action>
int with_element_view(const xl_sciter_element_view *view, Action act)
{
    auto *window = static_cast<Window *>(view->window);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return act(window, static_cast<HELEMENT>(view->element));
}

template<auto operation>
int dom_view_number(const xl_sciter_element_view *view, unsigned *result)
{
    return with_element_view(view, [&](Window *window, HELEMENT element) {
        return (window->api->*operation)(element, result);
    });
}

template<auto operation, auto receiver>
int dom_view_text(const xl_sciter_element_view *view, void **data, size_t *length)
{
    return with_element_view(view, [&](Window *window, HELEMENT element) {
        return read_dom_text<operation, receiver>(window, element, data, length, nullptr);
    });
}

int dom_view_attribute(const xl_sciter_element_view *view, const char *key, size_t key_length,
                       void **data, size_t *length, int *present)
{
    return with_element_view(view, [&](Window *window, HELEMENT element) {
        std::string name;
        int status = dom_cstring(key, key_length, name);
        if (status != SCDOM_OK) return status;
        return read_dom_text<&ISciterAPI::SciterGetAttributeByNameCB, DomText::wide_text>(
            window, element, data, length, present, name.c_str());
    });
}

int dom_view_retain(const xl_sciter_element_view *view, void **result)
{
    return with_element_view(view, [&](Window *window, HELEMENT element) {
        return hold_dom(window, element, result);
    });
}

int dom_create_element(void *opaque, const char *tag, size_t tag_length,
                       const char *text, size_t text_length, int has_text, void **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->loading_document) return XL_SCITER_BUSY;
    std::string name;
    int status = dom_cstring(tag, tag_length, name);
    if (status != SCDOM_OK) return status;
    std::basic_string<WCHAR> content;
    if (has_text) {
        if (!dom_cstring_valid(text, text_length)) return XL_SCITER_BAD_INPUT;
        status = wide_value_input(text, text_length, content);
        if (status != SCDOM_OK) return status;
    }
    DomCall call(window);
    HELEMENT element = nullptr;
    status = window->api->SciterCreateElement(name.c_str(), has_text ? content.c_str() : nullptr, &element);
    if (status != SCDOM_OK) return status;
    return adopt_dom(window, element, result);
}

int dom_clone_element(void *opaque, void **result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        HELEMENT copy = nullptr;
        int status = window->api->SciterCloneElement(element, &copy);
        if (status != SCDOM_OK) return status;
        return adopt_dom(window, copy, result);
    });
}

template<auto operation>
int dom_create_node(void *opaque, const char *text, size_t length, void **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->loading_document) return XL_SCITER_BUSY;
    std::basic_string<WCHAR> content;
    int status = wide_value_input(text, length, content);
    if (status != SCDOM_OK) return status;
    DomCall call(window);
    HNODE node = nullptr;
    status = (window->api->*operation)(content.c_str(), static_cast<UINT>(content.size()), &node);
    if (status != SCDOM_OK) return status;
    return adopt_dom(window, node, result);
}

template<typename Native, typename Action>
int with_dom_pair(void *first, void *second, Action act)
{
    return with_dom<Native>(first, [&](Window *first_window, Native first_native) {
        return with_dom<Native>(second, [&](Window *second_window, Native second_native) -> int {
            if (first_window->api != second_window->api) return XL_SCITER_WRONG_ENGINE;
            return act(first_window, first_native, second_window, second_native);
        });
    });
}

struct ElementSort {
    Window *window;
    xl_sciter_element_comparator compare;
    void *user;
    int status = SCDOM_OK;
};

INT SC_CALLBACK compare_elements(HELEMENT first, HELEMENT second, LPVOID user)
{
    auto &sort = *static_cast<ElementSort *>(user);
    Window *window = sort.window;
    if (sort.status != SCDOM_OK || !window_accepts_values(window)) return 0;

    const auto *api = window->api;
    int order = 0;
    sort.status = api->Sciter_UseElement(first);
    if (sort.status != SCDOM_OK) return 0;
    sort.status = api->Sciter_UseElement(second);
    if (sort.status == SCDOM_OK) {
        const xl_sciter_element_view a{&dom_operations, window, first};
        const xl_sciter_element_view b{&dom_operations, window, second};
        order = sort.compare(&a, &b, sort.user);
        api->Sciter_UnuseElement(second);
    }
    api->Sciter_UnuseElement(first);
    if (!window_accepts_values(window)) return 0;
    return (order > 0) - (order < 0);
}

int dom_sort(void *opaque, unsigned first, unsigned end, xl_sciter_element_comparator compare, void *user)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT parent) -> int {
        if (!compare || first > end) return SCDOM_INVALID_PARAMETER;
        const auto *api = window->api;
        if (!api->SciterSortElements || !api->SciterGetChildrenCount ||
            !api->Sciter_UseElement || !api->Sciter_UnuseElement) return XL_SCITER_UNSUPPORTED;
        UINT count = 0;
        int status = api->SciterGetChildrenCount(parent, &count);
        if (status != SCDOM_OK) return status;
        if (end > count) return SCDOM_INVALID_PARAMETER;
        if (end - first < 2) return SCDOM_OK;

        // Only the borrowed views are available for inspecting this DOM during a sort.
        ElementSort sort{window, compare, user};
        window->sorting = true;
        status = api->SciterSortElements(parent, first, end, compare_elements, &sort);
        window->sorting = false;
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        return status == SCDOM_OK ? sort.status : status;
    });
}

int dom_show_popup(void *popup, void *anchor, unsigned placement)
{
    return with_dom_pair<HELEMENT>(popup, anchor,
        [placement](Window *window, HELEMENT panel, Window *other, HELEMENT target) -> int {
            if (window != other || panel == target) return SCDOM_INVALID_PARAMETER;
            if (placement != 2 && placement != 4 && placement != 6 && placement != 8)
                return SCDOM_INVALID_PARAMETER;
            if (!window->api->SciterShowPopup) return XL_SCITER_UNSUPPORTED;
            return window->api->SciterShowPopup(panel, target, placement);
        });
}

int dom_show_popup_at(void *popup, int x, int y, unsigned placement)
{
    return with_dom<HELEMENT>(popup, [&](Window *window, HELEMENT panel) -> int {
        if (placement < 1 || placement > 9) return SCDOM_INVALID_PARAMETER;
        if (!window->api->SciterShowPopupAt) return XL_SCITER_UNSUPPORTED;
        return window->api->SciterShowPopupAt(panel, POINT{x, y}, placement);
    });
}

int dom_hide_popup(void *element)
{
    return with_dom<HELEMENT>(element, [](Window *window, HELEMENT target) -> int {
        if (!window->api->SciterHidePopup) return XL_SCITER_UNSUPPORTED;
        return window->api->SciterHidePopup(target);
    });
}

int dom_swap(void *first, void *second)
{
    return with_dom_pair<HELEMENT>(first, second, [](Window *window, HELEMENT a, Window *other, HELEMENT b) -> int {
        if (window != other) return SCDOM_INVALID_PARAMETER;
        const auto *api = window->api;
        if (!api->SciterSwapElements || !api->SciterGetParentElement || !api->Sciter_UseElement ||
            !api->Sciter_UnuseElement) return XL_SCITER_UNSUPPORTED;
        if (a == b) return SCDOM_OK;
        // An ancestor cannot be exchanged with its own descendant.
        for (HELEMENT child : {a, b}) {
            HELEMENT current = child;
            do {
                int status = api->Sciter_UseElement(current);
                if (status != SCDOM_OK) return status;
                HELEMENT parent = nullptr;
                status = api->SciterGetParentElement(current, &parent);
                api->Sciter_UnuseElement(current);
                if (status != SCDOM_OK) return status;
                if (parent == a || parent == b || (!parent && current == child)) return SCDOM_INVALID_PARAMETER;
                current = parent;
            } while (current);
        }
        return api->SciterSwapElements(a, b);
    });
}

bool in_element_subtree(const ISciterAPI *api, HELEMENT current, HELEMENT root)
{
    while (current) {
        if (current == root) return true;
        if (api->Sciter_UseElement(current) != SCDOM_OK) return false;
        HELEMENT parent = nullptr;
        int status = api->SciterGetParentElement(current, &parent);
        api->Sciter_UnuseElement(current);
        if (status != SCDOM_OK) return false;
        current = parent;
    }
    return false;
}

bool in_moving_subtree(const ISciterAPI *api, const DomHandle *handle, HELEMENT root, HNODE root_node)
{
    HELEMENT current = nullptr;
    if (handle->element) {
        current = static_cast<HELEMENT>(handle->native);
    } else {
        HNODE node = static_cast<HNODE>(handle->native);
        if (node == root_node) return true;
        if (!root) return false;
        if (api->SciterNodeCastToElement(node, &current) != SCDOM_OK || !current) {
            current = nullptr;
            if (api->SciterNodeParent(node, &current) != SCDOM_OK) return false;
        }
    }
    return root && in_element_subtree(api, current, root);
}

// A cross-window SDK move can keep the same native handles. Transfer the references
// to the receiving document before the source window can retire them.
class MovingDomHandles {
    std::vector<DomHandle *> held;

public:
    int collect(Window *source, HELEMENT root, HNODE root_node)
    {
        try {
            for (auto *handle = source->dom_handles; handle; handle = handle->next) {
                if (!in_moving_subtree(source->api, handle, root, root_node)) continue;
                held.push_back(handle);
                ++handle->pins;
            }
            return SCDOM_OK;
        } catch (const std::bad_alloc &) {
            return XL_SCITER_NO_MEMORY;
        } catch (const std::length_error &) {
            return XL_SCITER_NO_MEMORY;
        }
    }

    void transfer(Window *source, Window *destination)
    {
        for (auto *handle : held) {
            if (handle->owner != source) continue;
            if (!destination->handle) {
                handle->clear();
                continue;
            }
            handle->unlink();
            handle->link(destination);
            if (handle->event_subscription) move_event_subscription(handle->event_subscription, destination);
        }
    }

    ~MovingDomHandles()
    {
        for (auto *handle : held) handle->unpin();
    }
};

template<typename Action>
int dom_move(Window *source, Window *destination, HELEMENT root, HNODE root_node, Action move)
{
    if (source == destination) return move();
    MovingDomHandles handles;
    int status = handles.collect(source, root, root_node);
    if (status != SCDOM_OK) return status;
    status = move();
    if (status == SCDOM_OK) handles.transfer(source, destination);
    return status;
}

int dom_insert_element(void *opaque, void *parent, unsigned index)
{
    // Both SDK C++ append helpers use the largest positive signed index.
    if (index > 0x7fffffffU) index = 0x7fffffffU;
    return with_dom_pair<HELEMENT>(opaque, parent,
        [&](Window *source, HELEMENT element, Window *destination, HELEMENT container) -> int {
            if (source == destination && in_element_subtree(source->api, container, element))
                return SCDOM_INVALID_PARAMETER;
            return dom_move(source, destination, element, nullptr, [&] {
                return source->api->SciterInsertElement(element, container, index);
            });
        });
}

template<auto operation>
int dom_element_action(void *opaque)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return (window->api->*operation)(element);
    });
}

HELEMENT node_element(const ISciterAPI *api, HNODE node)
{
    HELEMENT element = nullptr;
    return api->SciterNodeCastToElement(node, &element) == SCDOM_OK ? element : nullptr;
}

HELEMENT node_insertion_parent(const ISciterAPI *api, HNODE target, unsigned where)
{
    if (where == NIT_APPEND || where == NIT_PREPEND) return node_element(api, target);
    HELEMENT parent = nullptr;
    return api->SciterNodeParent(target, &parent) == SCDOM_OK ? parent : nullptr;
}

int dom_insert_node(void *opaque, unsigned where, void *inserted)
{
    if (where > NIT_PREPEND) return SCDOM_INVALID_PARAMETER;
    return with_dom_pair<HNODE>(opaque, inserted,
        [&](Window *destination, HNODE target, Window *source, HNODE node) -> int {
            if (target == node) return SCDOM_INVALID_PARAMETER;
            HELEMENT element = node_element(source->api, node);
            if (source == destination && element &&
                in_element_subtree(source->api, node_insertion_parent(source->api, target, where), element))
                return SCDOM_INVALID_PARAMETER;
            return dom_move(source, destination, element, node, [&] {
                return source->api->SciterNodeInsert(target, where, node);
            });
        });
}

int dom_remove_node(void *opaque, int finalize)
{
    return with_dom<HNODE>(opaque, [&](Window *window, HNODE node) {
        return window->api->SciterNodeRemove(node, finalize != 0);
    });
}

int dom_set_state(void *opaque, unsigned set, unsigned clear, int update)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return window->api->SciterSetElementState(element, set, clear, update != 0);
    });
}

template<auto operation>
int dom_element_flag(void *opaque, int *result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        SBOOL flag = false;
        int status = (window->api->*operation)(element, &flag);
        if (status == SCDOM_OK) *result = flag != 0;
        return status;
    });
}

template<auto operation>
int dom_element_bool_action(void *opaque, int flag)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return (window->api->*operation)(element, flag != 0);
    });
}

xl_sciter_element_rect dom_rect(const RECT &area)
{
    static_assert(sizeof(area.left) <= sizeof(int32_t), "Sciter coordinate width");
    return {static_cast<int32_t>(area.left), static_cast<int32_t>(area.top),
            static_cast<int32_t>(area.right), static_cast<int32_t>(area.bottom)};
}

int dom_location(void *opaque, unsigned area, xl_sciter_element_rect *result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
#ifndef SCITER_STANDARD
        if (area & 0x8000u) return XL_SCITER_UNSUPPORTED; // Standard-only AS_PPX.
#else
        static_assert(AS_PPX == 0x8000u, "Sciter location flag");
#endif
        RECT rect{};
        int status = window->api->SciterGetElementLocation(element, &rect, area);
        if (status == SCDOM_OK) *result = dom_rect(rect);
        return status;
    });
}

int dom_intrinsic_widths(void *opaque, int *minimum, int *maximum)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return window->api->SciterGetElementIntrinsicWidths(element, minimum, maximum);
    });
}

int dom_intrinsic_height(void *opaque, int for_width, int *result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return window->api->SciterGetElementIntrinsicHeight(element, for_width, result);
    });
}

int dom_refresh(void *opaque, const xl_sciter_element_rect *area)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!area) return SCDOM_INVALID_PARAMETER;
        return window->api->SciterRefreshElementArea(element,
            RECT{area->left, area->top, area->right, area->bottom});
    });
}

int dom_scroll_info(void *opaque, xl_sciter_scroll_info *result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        POINT position{};
        RECT viewport{};
        SIZE content{};
        static_assert(sizeof(position.x) <= sizeof(int32_t) && sizeof(content.cx) <= sizeof(int32_t),
                      "Sciter scroll geometry field width");
        int status = window->api->SciterGetScrollInfo(element, &position, &viewport, &content);
        if (status == SCDOM_OK) {
            *result = {static_cast<int32_t>(position.x), static_cast<int32_t>(position.y), dom_rect(viewport),
                       static_cast<int32_t>(content.cx), static_cast<int32_t>(content.cy)};
        }
        return status;
    });
}

int dom_set_scroll_position(void *opaque, int x, int y, int smooth)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return window->api->SciterSetScrollPos(element, POINT{x, y}, smooth != 0);
    });
}

int dom_scroll_to_view(void *opaque, unsigned flags)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        return window->api->SciterScrollToView(element, flags);
    });
}

int dom_native_window(void *opaque, int root_window, void **result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) {
        HWINDOW native = nullptr;
        int status = window->api->SciterGetElementHwnd(element, &native, root_window != 0);
        if (status == SCDOM_OK) *result = native;
        return status;
    });
}

// A null handle removes the association. Sciter lays out the child but
// the caller still owns it and must detach before destroying it.
int dom_attach_window(void *opaque, void *child)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
#ifdef _WIN32
        const auto *api = window->api;
        if (!api->SciterAttachHwndToElement || !api->SciterGetElementHwnd) return XL_SCITER_UNSUPPORTED;
        const DWORD thread = GetCurrentThreadId();
        if (GetWindowThreadProcessId(window->handle, nullptr) != thread) return XL_SCITER_BAD_INPUT;
        HWND control = static_cast<HWND>(child);
        if (control && (GetWindowThreadProcessId(control, nullptr) != thread ||
                        !(GetWindowLongPtrW(control, GWL_STYLE) & WS_CHILD) ||
                        GetParent(control) != window->handle)) return XL_SCITER_BAD_INPUT;
        HWINDOW root = nullptr;
        int status = api->SciterGetElementHwnd(element, &root, TRUE);
        if (status != SCDOM_OK) return status;
        if (root != window->handle) return SCDOM_INVALID_HWND;
        return api->SciterAttachHwndToElement(element, control);
#else
        (void)window;
        (void)element;
        (void)child;
        return XL_SCITER_UNSUPPORTED;
#endif
    });
}

int dom_set_highlighted(void *opaque, void *target)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->loading_document) return XL_SCITER_BUSY;
    if (!target) {
        DomCall call(window);
        return window->api->SciterSetHighlightedElement(window->handle, nullptr);
    }
    return with_dom<HELEMENT>(target, [&](Window *owner, HELEMENT element) -> int {
        if (owner != window) return SCDOM_INVALID_PARAMETER;
        return window->api->SciterSetHighlightedElement(window->handle, element);
    });
}

int element_image(void *, void **);
int text_open(void *, const char *, size_t, const char *, size_t, int, void **);

template<typename Native, auto operation>
int dom_wrap(void *opaque, SciterValue **result)
{
    return with_dom<Native>(opaque, [&](Window *window, Native native) -> int {
        auto wrap = window->api->*operation;
        if (!wrap) return XL_SCITER_UNSUPPORTED;
        return create_value(window, result, [&](VALUE *out) { return wrap(out, native); });
    });
}

int element_asset(void *opaque, const char *name, size_t length, SciterValue **result);

int element_expando(void *opaque, int force, SciterValue **result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterGetExpando) return XL_SCITER_UNSUPPORTED;
        return create_value(window, result, [&](VALUE *out) {
            return window->api->SciterGetExpando(element, out, force != 0);
        });
    });
}

int view_expando(void *opaque, SciterValue **result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterGetViewExpando) return XL_SCITER_UNSUPPORTED;
    return create_value(window, result, [&](VALUE *out) -> int {
        if (!window->api->SciterGetViewExpando(window->handle, out)) return XL_SCITER_REJECTED;
        return HV_OK;
    });
}

template<typename Native, auto operation>
int dom_unwrap(SciterValue *opaque, void **result)
{
    auto *value = static_cast<Value *>(opaque);
    int status = value_status(value);
    if (status != HV_OK) return status;
    Window *window = value->owner;
    if (window->sorting) return XL_SCITER_BUSY;
    const auto *api = window->api;
    auto unwrap = api->*operation;
    if (!unwrap) return XL_SCITER_UNSUPPORTED;
    DomCall call(window);
    ValuePin pin(value);
    Native native = nullptr;
    status = static_cast<int>(unwrap(&value->data, &native));
    if (status != SCDOM_OK || !native) return status;

    // Unwrap returns a borrowed reference. Secure an independent hold before
    // releasing the VALUE, then reject a subtree moved to another window.
    void *held = nullptr;
    status = hold_dom(window, native, &held);
    if (status != SCDOM_OK) return status;
    HELEMENT element = nullptr;
    if constexpr (std::is_same_v<Native, HELEMENT>) {
        element = native;
    } else {
        if (api->SciterNodeCastToElement && api->SciterNodeCastToElement(native, &element) != SCDOM_OK)
            element = nullptr;
        if (!element && api->SciterNodeParent && api->SciterNodeParent(native, &element) != SCDOM_OK)
            element = nullptr;
    }
    if (element && api->SciterGetElementHwnd) {
        HWINDOW actual = nullptr;
        if (api->SciterGetElementHwnd(element, &actual, true) == SCDOM_OK && actual && actual != window->handle) {
            dom_close(held);
            return SCDOM_INVALID_PARAMETER;
        }
    }
    if (!window_accepts_values(window)) {
        dom_close(held);
        return XL_SCITER_CLOSED;
    }
    *result = held;
    return SCDOM_OK;
}

int engine_class_name(void *opaque, void **result, size_t *length)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterClassName) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    LPCWSTR text = window->api->SciterClassName();
    if (!text) return XL_SCITER_REJECTED;
    size_t units = std::char_traits<WCHAR>::length(text);
    if (units > (std::numeric_limits<UINT>::max)()) return XL_SCITER_BAD_INPUT;
    return copy_utf16(text, static_cast<UINT>(units), result, length);
}

int graphics_caps(void *opaque, unsigned *result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!window->api->SciterGraphicsCaps) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    UINT caps = 0;
    if (!window->api->SciterGraphicsCaps(&caps)) return XL_SCITER_REJECTED;
    *result = caps;
    return HV_OK;
}

int update_window(void *opaque)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->loading_document || window->sorting) return XL_SCITER_BUSY;
    if (!window->api->SciterUpdateWindow) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    window->api->SciterUpdateWindow(window->handle);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return HV_OK;
}

int dom_type_name(void *opaque, void **result, size_t *length)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterGetElementType) return XL_SCITER_UNSUPPORTED;
        LPCSTR type = nullptr;
        int status = window->api->SciterGetElementType(element, &type);
        if (status != SCDOM_OK) return status;
        if (!type) return XL_SCITER_REJECTED;
        size_t size = std::strlen(type);
        if (size > (std::numeric_limits<UINT>::max)()) return XL_SCITER_BAD_INPUT;
        DomText text;
        DomText::narrow_text(type, static_cast<UINT>(size), &text);
        return text.take(result, length, nullptr);
    });
}

#ifdef _WIN32
// Both Windows engines can truncate the tail of a link on a multibyte ANSI
// code page. Resolve ASCII twice so that literal escapes and base URL text
// are never mistaken for the UTF-16 units inserted here. The engine still
// handles dot segments, including those that remove encoded characters.
int combine_unicode_url(Window *window, HELEMENT element, std::basic_string<WCHAR> &url, unsigned capacity)
{
    constexpr char hex[] = "0123456789abcdef";
    std::basic_string<WCHAR> encoded, mask;
    size_t extra = 0;
    for (WCHAR c : url)
        if (c >= 128) extra += 3;
    if (extra >= (std::numeric_limits<UINT>::max)() - capacity) return XL_SCITER_BAD_INPUT;
    // One spare unit distinguishes a full result from truncation.
    const UINT limit = capacity + static_cast<UINT>(extra) + 1;
    encoded.reserve(limit);
    mask.reserve(limit);
    for (WCHAR c : url) {
        if (c < 128) {
            encoded.push_back(c);
            mask.push_back(c);
        } else {
            for (int shift = 12; shift >= 0; shift -= 4)
                encoded.push_back(hex[(c >> shift) & 15]);
            mask.append(4, '_');
        }
    }

    for (auto *part : {&encoded, &mask}) {
        part->resize(limit, 0);
        int status = window->api->SciterCombineURL(element, part->data(), limit);
        if (status != SCDOM_OK) return status;
        auto end = part->find(static_cast<WCHAR>(0));
        if (end == part->npos || end + 1 >= limit) return XL_SCITER_REJECTED;
        part->resize(end);
    }
    if (encoded.size() != mask.size()) return XL_SCITER_REJECTED;
    url.clear();
    for (size_t i = 0; i < encoded.size();) {
        if (encoded[i] == mask[i]) {
            url.push_back(encoded[i++]);
            continue;
        }
        if (encoded.size() - i < 4) return XL_SCITER_REJECTED;
        unsigned unit = 0;
        for (int j = 0; j < 4; ++j, ++i) {
            WCHAR c = encoded[i];
            if (mask[i] != '_') return XL_SCITER_REJECTED;
            if (c >= '0' && c <= '9') unit = unit * 16 + (c - '0');
            else if (c >= 'a' && c <= 'f') unit = unit * 16 + (c - 'a' + 10);
            else return XL_SCITER_REJECTED;
        }
        if (unit < 128) return XL_SCITER_REJECTED;
        url.push_back(static_cast<WCHAR>(unit));
    }
    return url.size() < capacity ? SCDOM_OK : XL_SCITER_REJECTED;
}
#endif

int dom_combine_url(void *opaque, const char *input, size_t size, unsigned capacity, void **result, size_t *length)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterCombineURL) return XL_SCITER_UNSUPPORTED;
        if (!capacity) return XL_SCITER_BAD_INPUT;
        std::basic_string<WCHAR> buffer;
        int status = dom_selector(input, size, buffer);
        if (status != SCDOM_OK) return status;
        if (buffer.size() >= capacity) return XL_SCITER_BAD_INPUT;
        try {
#ifdef _WIN32
            if (buffer.size() != size) {
                status = combine_unicode_url(window, element, buffer, capacity);
                if (status != SCDOM_OK) return status;
                return copy_utf16(buffer.data(), static_cast<UINT>(buffer.size()), result, length);
            }
#endif
            buffer.resize(capacity, 0);
        } catch (const std::bad_alloc &) {
            return XL_SCITER_NO_MEMORY;
        } catch (const std::length_error &) {
            return XL_SCITER_BAD_INPUT;
        }
        status = window->api->SciterCombineURL(element, buffer.data(), capacity);
        if (status != SCDOM_OK) return status;
        auto units = buffer.find(static_cast<WCHAR>(0));
        if (units == buffer.npos) return XL_SCITER_REJECTED;
        return copy_utf16(buffer.data(), static_cast<UINT>(units), result, length);
    });
}

// Use the raw VALUE layout so C++ constructors cannot load a second engine.
struct BehaviorValue {
    UINT methodID;
    VALUE val;
};
static_assert(DO_CLICK == 0 && IS_EMPTY == 0xfc && GET_VALUE == 0xfd && SET_VALUE == 0xfe);
static_assert(offsetof(METHOD_PARAMS, methodID) == 0 && offsetof(IS_EMPTY_PARAMS, methodID) == 0);
static_assert(offsetof(VALUE_PARAMS, methodID) == 0);
static_assert(sizeof(BehaviorValue) == sizeof(VALUE_PARAMS));
static_assert(alignof(BehaviorValue) == alignof(VALUE_PARAMS));
static_assert(offsetof(BehaviorValue, val) == offsetof(VALUE_PARAMS, val));

// The caller owns the initialized register, including any partial result on
// failure. Transfer it back before create_value or the pinned snapshot unwinds.
int behavior_value(Window *window, HELEMENT element, UINT method, VALUE *reg)
{
    BehaviorValue call{method, *reg};
    int status = window->api->SciterCallBehaviorMethod(element, reinterpret_cast<METHOD_PARAMS *>(&call));
    *reg = call.val;
    if (status == SCDOM_OK && !window_accepts_values(window)) return XL_SCITER_CLOSED;
    return status;
}

int dom_behavior_click(void *opaque)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterCallBehaviorMethod) return XL_SCITER_UNSUPPORTED;
        METHOD_PARAMS params{DO_CLICK};
        int status = window->api->SciterCallBehaviorMethod(element, &params);
        if (status == SCDOM_OK && !window_accepts_values(window)) return XL_SCITER_CLOSED;
        return status;
    });
}

int dom_behavior_empty(void *opaque, int *result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterCallBehaviorMethod) return XL_SCITER_UNSUPPORTED;
        IS_EMPTY_PARAMS params;
        int status = window->api->SciterCallBehaviorMethod(element, reinterpret_cast<METHOD_PARAMS *>(&params));
        if (status != SCDOM_OK) return status;
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        *result = params.is_empty != 0;
        return SCDOM_OK;
    });
}

int dom_behavior_get(void *opaque, SciterValue **result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterCallBehaviorMethod) return XL_SCITER_UNSUPPORTED;
        return create_value(window, result, [&](VALUE *out) {
            return behavior_value(window, element, GET_VALUE, out);
        });
    });
}

int dom_behavior_set(void *opaque, SciterValue *source)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        auto *value = static_cast<Value *>(source);
        int status = value_status(value);
        if (status != HV_OK) return status;
        if (value->owner != window) return HV_BAD_PARAMETER;
        if (!window->api->SciterCallBehaviorMethod) return XL_SCITER_UNSUPPORTED;
        ValuePin pin(value);
        Value snapshot(window->api);
        status = copy_to_stack(snapshot, &value->data);
        if (status != HV_OK) return status;
        return behavior_value(window, element, SET_VALUE, &snapshot.data);
    });
}

int dom_control_type(void *opaque, unsigned *result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterControlGetType) return XL_SCITER_UNSUPPORTED;
        UINT type = 0;
        int status = window->api->SciterControlGetType(element, &type);
        if (status != SCDOM_OK) return status;
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        *result = type;
        return SCDOM_OK;
    });
}

int dom_control_get(void *opaque, SciterValue **result)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        if (!window->api->SciterGetValue) return XL_SCITER_UNSUPPORTED;
        return create_value(window, result, [&](VALUE *out) {
            return window->api->SciterGetValue(element, out);
        });
    });
}

int dom_control_set(void *opaque, SciterValue *source)
{
    return with_dom<HELEMENT>(opaque, [&](Window *window, HELEMENT element) -> int {
        auto *value = static_cast<Value *>(source);
        int status = value_status(value);
        if (status != HV_OK) return status;
        if (value->owner != window) return HV_BAD_PARAMETER;
        if (!window->api->SciterSetValue) return XL_SCITER_UNSUPPORTED;

        // A control's setter may call script and release or replace the input.
        ValuePin pin(value);
        Value snapshot(window->api);
        status = copy_to_stack(snapshot, &value->data);
        if (status != HV_OK) return status;
        status = window->api->SciterSetValue(element, &snapshot.data);
        if (status == SCDOM_OK && !window_accepts_values(window)) return XL_SCITER_CLOSED;
        return status;
    });
}

const SciterDomOperations dom_operations = {
    window_dom_root<&ISciterAPI::SciterGetRootElement>,
    window_dom_root<&ISciterAPI::SciterGetFocusElement>,
    window_dom_find,
    window_dom_uid,
    dom_close,
    dom_number<HELEMENT, &ISciterAPI::SciterGetChildrenCount>,
    dom_child<HELEMENT, &ISciterAPI::SciterGetNthChild>,
    dom_relation<HELEMENT, HELEMENT, &ISciterAPI::SciterGetParentElement>,
    dom_number<HELEMENT, &ISciterAPI::SciterGetElementIndex>,
    dom_number<HELEMENT, &ISciterAPI::SciterGetElementUID>,
    dom_text<HELEMENT, &ISciterAPI::SciterGetElementTypeCB, DomText::narrow_text>,
    dom_text<HELEMENT, &ISciterAPI::SciterGetElementTextCB, DomText::wide_text>,
    dom_set_text<HELEMENT, &ISciterAPI::SciterSetElementText>,
    dom_relation<HELEMENT, HNODE, &ISciterAPI::SciterNodeCastFromElement>,
    dom_relation<HNODE, HELEMENT, &ISciterAPI::SciterNodeCastToElement>,
    dom_number<HNODE, &ISciterAPI::SciterNodeType>,
    dom_number<HNODE, &ISciterAPI::SciterNodeChildrenCount>,
    dom_child<HNODE, &ISciterAPI::SciterNodeNthChild>,
    dom_relation<HNODE, HNODE, &ISciterAPI::SciterNodeFirstChild>,
    dom_relation<HNODE, HNODE, &ISciterAPI::SciterNodeLastChild>,
    dom_relation<HNODE, HNODE, &ISciterAPI::SciterNodeNextSibling>,
    dom_relation<HNODE, HNODE, &ISciterAPI::SciterNodePrevSibling>,
    dom_relation<HNODE, HELEMENT, &ISciterAPI::SciterNodeParent>,
    dom_text<HNODE, &ISciterAPI::SciterNodeGetText, DomText::wide_text>,
    dom_set_text<HNODE, &ISciterAPI::SciterNodeSetText>,
    dom_get_html,
    dom_set_html,
    dom_number<HELEMENT, &ISciterAPI::SciterGetAttributeCount>,
    dom_indexed_attribute<&ISciterAPI::SciterGetNthAttributeNameCB, DomText::narrow_text>,
    dom_indexed_attribute<&ISciterAPI::SciterGetNthAttributeValueCB, DomText::wide_text>,
    dom_get_attribute<&ISciterAPI::SciterGetAttributeByNameCB>,
    dom_set_attribute<&ISciterAPI::SciterSetAttributeByName>,
    dom_clear_attributes,
    dom_get_attribute<&ISciterAPI::SciterGetStyleAttributeCB>,
    dom_set_attribute<&ISciterAPI::SciterSetStyleAttribute>,
    dom_sort,
    dom_show_popup,
    dom_show_popup_at,
    dom_hide_popup,
    dom_swap,
    dom_select<WCHAR, &ISciterAPI::SciterSelectElementsW>,
    dom_select<char, &ISciterAPI::SciterSelectElements>,
    dom_select_parent<WCHAR, &ISciterAPI::SciterSelectParentW>,
    dom_select_parent<char, &ISciterAPI::SciterSelectParent>,
    dom_view_number<&ISciterAPI::SciterGetElementUID>,
    dom_view_number<&ISciterAPI::SciterGetChildrenCount>,
    dom_view_text<&ISciterAPI::SciterGetElementTypeCB, DomText::narrow_text>,
    dom_view_text<&ISciterAPI::SciterGetElementTextCB, DomText::wide_text>,
    dom_view_attribute,
    dom_view_retain,
    dom_create_element,
    dom_clone_element,
    dom_insert_element,
    dom_element_action<&ISciterAPI::SciterDetachElement>,
    dom_element_action<&ISciterAPI::SciterDeleteElement>,
    dom_create_node<&ISciterAPI::SciterCreateTextNode>,
    dom_create_node<&ISciterAPI::SciterCreateCommentNode>,
    dom_insert_node,
    dom_remove_node,
    engine_class_name,
    graphics_caps,
    update_window,
    dom_type_name,
    dom_combine_url,
    dom_wrap<HELEMENT, &ISciterAPI::SciterElementWrap>,
    dom_wrap<HNODE, &ISciterAPI::SciterNodeWrap>,
    dom_unwrap<HELEMENT, &ISciterAPI::SciterElementUnwrap>,
    dom_unwrap<HNODE, &ISciterAPI::SciterNodeUnwrap>,
    element_asset,
    element_expando,
    view_expando,
    dom_behavior_click,
    dom_behavior_empty,
    dom_behavior_get,
    dom_behavior_set,
    dom_control_type,
    dom_control_get,
    dom_control_set,
    dom_number<HELEMENT, &ISciterAPI::SciterGetElementState>,
    dom_set_state,
    dom_element_flag<&ISciterAPI::SciterIsElementVisible>,
    dom_element_flag<&ISciterAPI::SciterIsElementEnabled>,
    dom_location,
    dom_intrinsic_widths,
    dom_intrinsic_height,
    dom_element_bool_action<&ISciterAPI::SciterUpdateElement>,
    dom_refresh,
    dom_scroll_info,
    dom_set_scroll_position,
    dom_scroll_to_view,
    dom_element_action<&ISciterAPI::SciterSetCapture>,
    dom_element_action<&ISciterAPI::SciterReleaseCapture>,
    dom_native_window,
    dom_attach_window,
    window_dom_root<&ISciterAPI::SciterGetHighlightedElement>,
    dom_set_highlighted,
    element_image,
    text_open,
    &event_operations
};
