#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
constexpr char path[] = "app://desk/stock.bin";
constexpr char payload[] = "A\0B";
int holds;
int deliveries;
unsigned delivered_type;
unsigned delivered_status;

int load(const xl_sciter_resource_view *view, void *)
{
    if (view->code != SC_LOAD_DATA) return 0;
    void *uri = nullptr;
    size_t size = 0;
    assert(!view->uri(&uri, &size));
    if (size == sizeof(path) - 1 && !std::memcmp(uri, path, size))
        assert(!view->supply(payload, sizeof(payload) - 1));
    std::free(uri);
    return 0;
}

unsigned sent;
SCDOM_RESULT SCAPI capture_http(HELEMENT element, LPCWSTR url, UINT type, UINT method,
                                REQUEST_PARAM *params, UINT count)
{
    assert(element && type == RT_DATA_RAW && method == sent);
    assert(std::basic_string<WCHAR>(url) == wide(path, sizeof(path) - 1));
    if (method == GET_ASYNC) {
        assert(!params && !count);
    } else {
        assert(params && count == 3);
        assert(std::basic_string<WCHAR>(params[0].name) == wide("sku", 3));
        assert(std::basic_string<WCHAR>(params[0].value) == wide("A 21", 4));
        assert(std::basic_string<WCHAR>(params[1].name) == wide(u8"城市", 6));
        assert(std::basic_string<WCHAR>(params[1].value) == wide(u8"南京", 6));
        assert(std::basic_string<WCHAR>(params[2].name) == wide("sku", 3));
        assert(params[2].value && !*params[2].value);
    }
    ++sent;
    return SCDOM_OPERATION_FAILED;
}

int receive(const xl_sciter_event_view *view, void *)
{
    assert(view->group != HANDLE_TIMER);
    if (view->group != HANDLE_DATA_ARRIVED) return 0;
    auto *raw = static_cast<const DATA_ARRIVED_PARAMS *>(view->payload);
    assert(raw && raw->data && raw->uri && raw->initiator == view->listener);
    assert(raw->dataSize == sizeof(payload) - 1 && !std::memcmp(raw->data, payload, raw->dataSize));
    unsigned size = 0;
    assert(!event_arrival(view, &delivered_type, &delivered_status, &size));
    assert(delivered_type == raw->dataType && delivered_status == raw->status && size == raw->dataSize);
    void *source = nullptr;
    assert(!event_source(view, &source) && source && dom_handle(source)->native == raw->initiator);
    dom_close(source);
    void *p = nullptr;
    size_t n = 0;
    assert(!event_arrival_uri(view, &p, &n) && p && n == sizeof(path) - 1 && !std::memcmp(p, path, n));
    std::free(p);
    int present = 0;
    assert(!event_arrival_bytes(view, &p, &n, &present));
    assert(present && p && n == size && !std::memcmp(p, raw->data, n));
    std::free(p);
    ++deliveries;
    auto *window = static_cast<Window *>(view->window);
    if (window->running) close_window(window);
    return 0;
}

void empty_payload()
{
    DATA_ARRIVED_PARAMS raw{};
    xl_sciter_event_view view{&event_operations, nullptr, nullptr, HANDLE_DATA_ARRIVED, &raw};
    void *data = nullptr;
    size_t size = 0;
    int present = 0;
    assert(event_arrival_uri(&view, &data, &size) == SCDOM_OK_NOT_HANDLED);
    assert(!event_arrival_bytes(&view, &data, &size, &present) && !data && !size && !present);
    raw.dataSize = 1;
    assert(event_arrival_bytes(&view, &data, &size, &present) == XL_SCITER_BAD_INPUT);
    raw.dataSize = 0;
    raw.data = reinterpret_cast<LPCBYTE>("");
    assert(!event_arrival_bytes(&view, &data, &size, &present) && !data && !size && present);
    const WCHAR uri[] = {'a', '/', 0x8ba2, 0x5355, 0};
    raw.uri = uri;
    assert(!event_arrival_uri(&view, &data, &size));
    assert(size == 8 && !std::memcmp(data, u8"a/订单", size));
    std::free(data);
}
}  // namespace

int main(int argc, char **argv)
{
    assert(argc == 3);
    empty_payload();
    auto *window = static_cast<Window *>(open_window(argv[1], 360, 160));
    assert(window && set_html(window, "<html><body>Inventory</body></html>"));
    auto *api = window->api;
    xl_sciter_functor_owner owner{};
    owner.Hold = [](const void *) { ++holds; return true; };
    owner.Drop = [](const void *) { assert(holds > 0); --holds; return true; };
    assert(!set_resource_handler(window, load, &holds, &owner));
    void *root = nullptr;
    void *subscription = nullptr;
    assert(!dom_operations.root(window, &root) && root);
    assert(!prepare_event(&subscription));
    assert(!event_element_subscribe(root, HANDLE_DATA_ARRIVED | HANDLE_TIMER, receive, &holds, &owner, subscription));
    ISciterAPI mock = *api;
    mock.SciterHttpRequest = nullptr;
    mock.SciterRequestElementData = nullptr;
    window->api = &mock;
    assert(event_request_data(root, path, sizeof(path) - 1, RT_DATA_RAW, root) == XL_SCITER_UNSUPPORTED);
    auto send = [&](unsigned method, const char *const *names, const char *const *values, int count) {
        return event_http_request(root, RT_DATA_RAW, method, names, values, count, path, sizeof(path) - 1);
    };
    assert(send(GET_ASYNC, nullptr, nullptr, 0) == XL_SCITER_UNSUPPORTED);
    mock.SciterHttpRequest = capture_http;
    const char *names[] = {"sku", u8"城市", "sku"};
    const char *values[] = {"A 21", u8"南京", ""};
    assert(send(4, nullptr, nullptr, 0) == XL_SCITER_BAD_INPUT);
    assert(send(GET_SYNC, nullptr, values, 3) == XL_SCITER_BAD_INPUT);
    assert(send(GET_SYNC, names, nullptr, 3) == XL_SCITER_BAD_INPUT);
    assert(send(GET_SYNC, names, values, -1) == XL_SCITER_BAD_INPUT);
    assert(send(GET_ASYNC, nullptr, nullptr, 0) == SCDOM_OPERATION_FAILED);
    for (unsigned method = POST_ASYNC; method <= POST_SYNC; ++method)
        assert(send(method, names, values, 3) == SCDOM_OPERATION_FAILED);
    assert(sent == 4);
    window->api = api;
    assert(event_request_data(root, path, size_t(UINT32_MAX) + 1, RT_DATA_RAW, root) == XL_SCITER_BAD_INPUT);

    // Invoke the SDK directly. Compare every copied field with its raw notification.
    auto native = static_cast<HELEMENT>(dom_handle(root)->native);
    auto url = wide(path, sizeof(path) - 1);
    assert(api->SciterRequestElementData(native, url.c_str(), RT_DATA_RAW, native) == SCDOM_OK);
    bool immediate = deliveries != 0;
    if (!immediate) {
        assert(!event_set_timer(root, 5000, 1));
        assert(!run_window(window));
    } else close_window(window);
    dom_close(root);
    event_release(subscription);
    assert(deliveries == 1 && holds == 0);
    auto *log = std::fopen(argv[2], "w");
    assert(log);
    std::fprintf(log, "Sciter ABI %u arrival SDK comparison ok type=%u status=%u immediate=%d\n",
                 unsigned(api->version), delivered_type, delivered_status, int(immediate));
    return std::fclose(log);
}
