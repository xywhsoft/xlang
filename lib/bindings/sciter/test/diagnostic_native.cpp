#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
#else
#include "../native/sciter_legacy.cpp"
#endif
#include <cassert>
#include <cstdio>
#include <cstring>

thread_local size_t sciter_active_callbacks = 0;

namespace {
LPVOID last_param;
DEBUG_OUTPUT_PROC last_sink;

void SCAPI setup(HWINDOW handle, LPVOID parameter, DEBUG_OUTPUT_PROC sink)
{
    assert(handle);
    last_param = parameter;
    last_sink = sink;
}

LPVOID SCAPI callback_parameter(HWINDOW handle)
{
    return reinterpret_cast<LPVOID>(handle);
}

void check_queue()
{
    ISciterAPI api{};
    Window window{};
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(&window);
    int attached = 0;
    assert(window_debug(&window, 2) == XL_SCITER_UNSUPPORTED);
    assert(window_host_attached(&window, &attached) == XL_SCITER_UNSUPPORTED);
    api.SciterGetCallbackParam = callback_parameter;
    api.SciterSetupDebugOutput = setup;
    assert(window_host_attached(&window, &attached) == HV_OK && attached == 1);
    assert(window_debug(&window, 2) == HV_OK);
    auto sink = last_sink;
    auto old = last_param;
    assert(sink && old);
    const WCHAR sample[] = {'A', 0, 'B', 0x4E2D};
    const WCHAR bad[] = {static_cast<WCHAR>(0xD800)};
    sink(old, 21, 13, sample, 4);
    sink(old, 0, 0, bad, 1);
    sink(old, 0, 0, nullptr, 1);
    sink(old, 0, 0, sample, 65537);
    sink(old, 22, 0, nullptr, 0);
    sink(old, 0, 0, sample, 4);
    unsigned count = 0;
    uint64_t lost = 0;
    int active = 0;
    assert(window_debug_status(&window, &count, &lost, &active) == HV_OK);
    assert(count == 2 && lost == 4 && active);
    assert(window_debug(&window, 0) == HV_OK);
    assert(!last_sink && !last_param);
    unsigned source = 0, severity = 0;
    void *data = nullptr;
    size_t length = 0;
    assert(window_next_debug(&window, &source, &severity, &data, &length) == HV_OK_TRUE);
    assert(source == 21 && severity == 13 && length == 6 && !memcmp(data, "A\0B\xe4\xb8\xad", 6));
    void *copy = data;
    assert(window_next_debug(&window, &source, &severity, &data, &length) == HV_OK_TRUE);
    assert(source == 22 && !length && !data);
    assert(window_next_debug(&window, &source, &severity, &data, &length) == HV_OK);

    // An in-flight call from the previous capture cannot target the next one.
    assert(window_debug(&window, 24) == HV_OK && last_param && last_param != old);
    sink(old, 3, 1, sample, 4);
    assert(window_debug_status(&window, &count, &lost, &active) == HV_OK);
    assert(!count && !lost && active);
    std::vector<WCHAR> full(65536, static_cast<WCHAR>('A'));
    for (int i = 0; i < 17; ++i)
        sink(last_param, 0, 0, full.data(), static_cast<UINT>(full.size()));
    assert(window_debug_status(&window, &count, &lost, &active) == HV_OK);
    assert(count == 16 && lost == 1 && active);
    auto second = last_param;
    detach_debug(&window, false);
    sink(second, 0, 0, sample, 4);
    assert(window_debug_status(&window, &count, &lost, &active) == HV_OK);
    assert(count == 16 && lost == 1 && !active);
    assert(!memcmp(copy, "A\0B\xe4\xb8\xad", 6));
    std::free(copy);
    assert(!debug_logs);
}
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    check_queue();
    auto *w = static_cast<Window *>(open_window(argv[1], 320, 120));
    assert(w && set_html(w, "<html><body>Capture</body></html>"));
    int attached = 0;
    assert(window_host_attached(w, &attached) == HV_OK && attached);
    assert(window_debug(w, 4) == HV_OK);
    auto token = w->diagnostics.token;
    int value = 0;
#ifdef XL_SCITER_TEST_STANDARD
    eval_integer(w, "console.log('B17')", &value);
#else
    eval_integer(w, "stdout.println('B17')", &value);
#endif
    unsigned source = 0, severity = 0;
    void *data = nullptr;
    size_t length = 0;
    assert(window_next_debug(w, &source, &severity, &data, &length) == HV_OK_TRUE);
    assert(source == 3 && severity == OS_INFO && data && length >= 3);
    close_window(w);
    const WCHAR late[] = {'X'};
    debug_output(reinterpret_cast<void *>(token), 0, 0, late, 1);
    assert(!debug_logs && !memcmp(data, "B17", 3));
    std::free(data);
    auto *out = std::fopen(argv[2], "w");
    assert(out);
    std::fprintf(out, "Sciter diagnostic token, limits and native lifetime ok\n");
    assert(!std::fclose(out));
}
