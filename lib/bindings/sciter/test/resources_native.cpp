#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
int held;
bool allow_hold;
int loads;
SciterRequestHandle *saved;
bool exact;

bool retain(const void *)
{
    if (!allow_hold) return false;
    ++held;
    return true;
}

bool release(const void *)
{
    assert(held > 0);
    --held;
    return true;
}

int receive(const xl_sciter_resource_view *view, void *)
{
    if (view->code != SC_LOAD_DATA) return 0;
    ++loads;
    assert(held == 2);
    auto *notice = static_cast<const ResourceNotice *>(view);
    auto *table = notice->window->api->GetSciterRequestAPI();
    HREQUEST id = notice->load->requestId;
    assert(id && table);

    void *result = nullptr;
    assert(view->request(LOAD_MYSELF, &result) == REQUEST_OK);
    saved = static_cast<SciterRequestHandle *>(result);

    // Compare the SDK's native UTF-16 parameter/receiver path to the binding's
    // UTF-8 conversion. Some engines transform HTTP header values internally.
    const WCHAR key[] = {'X', '-', 'H', 0};
    const WCHAR value[] = {0x6d4b, 0x8bd5, 0};
    assert(table->RequestSetRspHeader(id, key, value) == REQUEST_OK);
    DomText native;
    assert(table->RequestGetNthRspHeaderValue(id, 0, DomText::wide_text, &native) == REQUEST_OK);
    assert(native.status == 0);
    const char utf8[] = "\xe6\xb5\x8b\xe8\xaf\x95";
    assert(saved->header(true, "X-H", 3, utf8, sizeof(utf8) - 1) == REQUEST_OK);
    void *output = nullptr;
    size_t length = 0;
    assert(saved->read(11, 0, &output, &length) == REQUEST_OK);
    assert(length == native.length && (!length || !std::memcmp(output, native.data, length)));
    exact = length == sizeof(utf8) - 1 && !std::memcmp(output, utf8, length);
    std::free(output);
    assert(saved->write(0, 0, "a", size_t(UINT32_MAX) + 1) == XL_SCITER_BAD_INPUT);
    assert(saved->write(0, 0, nullptr, 1) == XL_SCITER_BAD_INPUT);
    assert(saved->header(false, "X", 1, "a\0b", 3) == XL_SCITER_BAD_INPUT);
    assert(saved->set_type(false, "text/html", 9) == REQUEST_OK);
    // Clear the installed handler inside the notification. Its active invocation stays pinned.
    assert(set_resource_handler(notice->window, nullptr, nullptr, nullptr) == REQUEST_OK);
    assert(held == 1);
    return 0;
}
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 3);
    auto *host = static_cast<Window *>(open_window(argv[1], 500, 320));
    assert(host);
    xl_sciter_functor_owner owner{};
    owner.Hold = retain;
    owner.Drop = release;
    assert(set_resource_handler(host, receive, &loads, &owner) == XL_SCITER_NO_MEMORY);
    assert(held == 0);
    allow_hold = true;
    assert(set_resource_handler(host, receive, &loads, &owner) == REQUEST_OK && held == 1);
    allow_hold = false;
    const char denied[] = "app://ui/denied.htm";
    assert(window_load_file(host, denied, sizeof(denied) - 1) == XL_SCITER_REJECTED);
    assert(!loads && held == 1);
    allow_hold = true;
    const char path[] = "app://ui/test.htm";
    assert(window_load_file(host, path, sizeof(path) - 1) == XL_SCITER_REJECTED);
    assert(saved && loads == 1 && held == 0);
    close_window(host);
    unsigned state = 0, code = 0;
    assert(saved->info(5, &state, &code) == XL_SCITER_CLOSED);
    saved->close();
    FILE *report = argc == 3 ? std::fopen(argv[2], "wb") : stdout;
    assert(report);
    std::fprintf(report, "Sciter resource ownership and SDK comparison ok (header UTF-8 preserved: %d)\n", int(exact));
    if (argc == 3) assert(std::fclose(report) == 0);
}
