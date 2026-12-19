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

void compare_script(Window *win)
{
    const auto *api = win->api;
    WindowCall call(win);
    const char *setup = "function unitCount(){return 9;} function broken(){throw 'message';} 1";
    SciterValue *defined = nullptr;
    assert(eval_value(win, setup, std::strlen(setup), &defined) == HV_OK);
    delete static_cast<Value *>(defined);
    HELEMENT root = nullptr;
    assert(api->SciterGetRootElement(win->handle, &root) == SCDOM_OK && root);
    assert(api->Sciter_UseElement(root) == SCDOM_OK);
    for (int mode = 0; mode < 4; ++mode) {
        for (const char *name : {"unitCount", "missingFunction", "broken"}) {
            Value expected(api);
            assert(expected.init() == HV_OK);
            int code;
            if (mode == 0) {
                bool ok = api->SciterCall(win->handle, name, 0, nullptr,
                    reinterpret_cast<SCITER_VALUE *>(&expected.data));
                code = ok ? 0 : XL_SCITER_EVAL_FAILED;
            } else if (mode == 1) {
                code = api->SciterCallScriptingFunction(root, name, nullptr, 0, &expected.data);
            } else if (mode == 2) {
                code = api->SciterCallScriptingMethod(root, name, nullptr, 0, &expected.data);
            } else {
                name = !std::strcmp(name, "unitCount") ? "3+6" : "(()";
                auto text = wide(name, std::strlen(name));
                code = api->SciterEvalElementScript(root, text.c_str(), static_cast<UINT>(text.size()), &expected.data);
            }
            SciterValue *output = nullptr;
            int result = call_script(win, root, mode, name, std::strlen(name), nullptr, &output);
            assert(result == code && output);
            std::unique_ptr<Value> actual(static_cast<Value *>(output));
            assert(actual->data.t == expected.data.t && actual->data.u == expected.data.u);
            if (expected.data.t == T_INT) assert(actual->data.d == expected.data.d);
        }
    }
    assert(api->Sciter_UnuseElement(root) == SCDOM_OK);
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

    compare_script(win);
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
    mock.SciterCall = nullptr;
    mock.SciterCallScriptingMethod = nullptr;
    mock.SciterCallScriptingFunction = nullptr;
    mock.SciterEvalElementScript = nullptr;
    for (int mode = 0; mode < 4; ++mode) {
        assert(call_script(win, nullptr, mode, "none", 4, nullptr, &result) == XL_SCITER_UNSUPPORTED);
        assert(!result && !win->values);
    }
    win->api = api;
    close_window(win);
    auto *log = std::fopen(argv[2], "w");
    assert(log);
    std::fprintf(log, "Sciter ABI %u atoms, variables and script calls SDK comparison ok\n", unsigned(api->version));
    return std::fclose(log);
}
