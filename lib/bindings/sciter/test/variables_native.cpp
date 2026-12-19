#ifdef XL_SCITER_TEST_STANDARD
#include "../native/sciter_standard.cpp"
using VariableName = LPCSTR;
#else
#include "../native/sciter_legacy.cpp"
using VariableName = LPCWSTR;
#endif

#include <cassert>
#include <cstdio>

thread_local size_t sciter_active_callbacks = 0;

namespace {
void SC_CALLBACK receive(LPCSTR name, UINT count, LPVOID tag)
{
    static_cast<std::string *>(tag)->assign(name, count);
}

UINT SCAPI reject_value(HWINDOW, VariableName, VALUE *result)
{
    result->t = T_INT;
    result->d = 99;
    return 23;
}

SBOOL SCAPI rejected_name(UINT64, LPCSTR_RECEIVER *receiver, LPVOID data)
{
    receiver("discard", 7, data);
    return false;
}

void compare_name(Window *win, const char *name)
{
    const size_t size = std::strlen(name);
    uint64_t actual = 0;
    assert(window_atom(win, name, size, &actual) == HV_OK);
    auto expected = win->api->SciterAtomValue(name);
    assert(actual == expected);
    std::string original;
    assert(win->api->SciterAtomNameCB(expected, receive, &original));
    void *bytes = nullptr;
    size_t length = 0;
    assert(window_atom_name(win, actual, &bytes, &length) == HV_OK);
    assert(length == original.size());
    assert(!length || !std::memcmp(bytes, original.data(), length));
    std::free(bytes);
}

void compare_variable(Window *win, const char *name)
{
    auto *api = win->api;
    Value value(api), original(api);
    assert(value.init() == HV_OK && original.init() == HV_OK);
    value.attach(win);
    assert(api->ValueIntDataSet(&value.data, 17, T_INT, 0) == HV_OK);
#ifdef XL_SCITER_TEST_STANDARD
    auto key = name;
#else
    auto wide_name = wide(name, std::strlen(name));
    auto key = wide_name.c_str();
#endif
    auto expected = api->SciterSetVariable(win->handle, key, &value.data);
    assert(window_set_variable(win, name, std::strlen(name), &value) == static_cast<int>(expected));
    auto read = api->SciterGetVariable(win->handle, key, &original.data);
    SciterValue *result = nullptr;
    assert(window_get_variable(win, name, std::strlen(name), &result) == static_cast<int>(read));
    assert(!read && result);
    std::unique_ptr<Value> copy(static_cast<Value *>(result));
    assert(copy->data.t == original.data.t && copy->data.u == original.data.u && copy->data.d == original.data.d);
#ifdef XL_SCITER_TEST_STANDARD
    assert(copy->data.t == T_INT && copy->data.d == 17);
#else
    assert(copy->data.t == T_UNDEFINED);
#endif
}
}  // namespace

int main(int argc, char **argv)
{
    assert(argc == 3);
    auto *win = static_cast<Window *>(open_window(argv[1], 300, 150));
    assert(win && set_html(win, "<html><body>Stock</body></html>"));
    for (auto *name : {"order", "order.ready", u8"发货", ""}) {
        compare_name(win, name);
        compare_variable(win, name);
    }

    // The fallback table is local. Never patch the shared runtime.
    const auto *api = win->api;
    ISciterAPI mock = *api;
    win->api = &mock;
    assert(!win->values);
    mock.SciterGetVariable = reject_value;
    mock.SciterAtomNameCB = rejected_name;
    SciterValue *result = nullptr;
    assert(window_get_variable(win, "key", 3, &result) == 23 && !result && !win->values);
    void *bytes = nullptr;
    size_t length = 0;
    assert(window_atom_name(win, 11, &bytes, &length) == XL_SCITER_REJECTED && !bytes && !length);
    mock.SciterAtomNameCB = nullptr;
    mock.SciterAtomValue = nullptr;
    mock.SciterGetVariable = nullptr;
    mock.SciterSetVariable = nullptr;
    uint64_t atom = 0;
    assert(window_atom(win, "key", 3, &atom) == XL_SCITER_UNSUPPORTED);
    assert(window_atom_name(win, 11, &bytes, &length) == XL_SCITER_UNSUPPORTED);
    assert(window_get_variable(win, "key", 3, &result) == XL_SCITER_UNSUPPORTED);
    assert(window_set_variable(win, "key", 3, nullptr) == XL_SCITER_UNSUPPORTED);
    win->api = api;
    close_window(win);
    auto *log = std::fopen(argv[2], "w");
    assert(log);
    std::fprintf(log, "Sciter ABI %u atoms and variables SDK comparison ok\n", unsigned(api->version));
    return std::fclose(log);
}
