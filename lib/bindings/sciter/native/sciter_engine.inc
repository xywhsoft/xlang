#include <cstring>
#include <cstdlib>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <type_traits>

#ifndef _WIN32
#include <dlfcn.h>
#include <iconv.h>
#endif

namespace {

struct Value;

struct Window {
    const ISciterAPI *api;
    HWINDOW handle;
    Value *values;
    size_t active_enumerations;
    bool close_pending;
};

void close_window(void *opaque);
std::basic_string<WCHAR> wide(const char *source, size_t length)
{
    if (!length) return {};
#ifdef _WIN32
    if (length > (std::numeric_limits<int>::max)()) throw std::length_error("UTF-8 input too large");
    int input_size = static_cast<int>(length);
    int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source, input_size, nullptr, 0);
    if (!size) throw std::runtime_error("Invalid UTF-8 input");
    std::basic_string<WCHAR> result(static_cast<size_t>(size), 0);
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source, input_size, result.data(), size))
        throw std::runtime_error("Invalid UTF-8 input");
    return result;
#else
    static_assert(sizeof(WCHAR) == 2, "The Linux Sciter SDK expects UTF-16");
    size_t input_size = length;
    std::basic_string<WCHAR> result(input_size, 0);
    char *input = const_cast<char *>(source);
    char *output = reinterpret_cast<char *>(result.data());
    size_t output_size = input_size * sizeof(WCHAR);
    iconv_t converter = iconv_open("UTF-16LE", "UTF-8");
    if (converter == reinterpret_cast<iconv_t>(-1)) throw std::runtime_error("UTF-16 unavailable");
    size_t status = iconv(converter, &input, &input_size, &output, &output_size);
    iconv_close(converter);
    if (status == static_cast<size_t>(-1)) throw std::runtime_error("Invalid UTF-8 input");
    result.resize(result.size() - output_size / sizeof(WCHAR));
    return result;
#endif
}

#include "sciter_value.inc"

UINT SC_CALLBACK on_engine_notification(LPSCITER_CALLBACK_NOTIFICATION notification, LPVOID tag)
{
    if (tag && notification->code == SC_ENGINE_DESTROYED) {
        auto *window = static_cast<Window *>(tag);
        window->handle = nullptr;
        clear_window_values(window);
    }
    return 0;
}

#if !defined(_WIN32) && !defined(SCITER_STANDARD)
// The older GTK engine returns a child widget. Its application loop belongs
// to GTK, while the current windowed SDK supplies its own application loop.
struct Gtk {
    int (*init)(int *, char ***);
    void *(*toplevel)(void *);
    void (*destroy)(void *);
    void (*show)(void *);
    void (*run)();
    void (*quit)();
    unsigned long (*connect)(void *, const char *, void (*)(void *, void *),
                             void *, void *, int);
};

Gtk gtk;

bool legacy_gtk()
{
    if (gtk.init) return true;
    void *module = dlopen("libgtk-3.so.0", RTLD_NOW | RTLD_GLOBAL);
    if (!module) return false;
    gtk.init = reinterpret_cast<decltype(gtk.init)>(dlsym(module, "gtk_init_check"));
    gtk.toplevel = reinterpret_cast<decltype(gtk.toplevel)>(dlsym(module, "gtk_widget_get_toplevel"));
    gtk.destroy = reinterpret_cast<decltype(gtk.destroy)>(dlsym(module, "gtk_widget_destroy"));
    gtk.show = reinterpret_cast<decltype(gtk.show)>(dlsym(module, "gtk_widget_show_all"));
    gtk.run = reinterpret_cast<decltype(gtk.run)>(dlsym(module, "gtk_main"));
    gtk.quit = reinterpret_cast<decltype(gtk.quit)>(dlsym(module, "gtk_main_quit"));
    gtk.connect = reinterpret_cast<decltype(gtk.connect)>(dlsym(module, "g_signal_connect_data"));
    if (gtk.init && gtk.toplevel && gtk.destroy && gtk.show && gtk.run && gtk.quit &&
        gtk.connect && gtk.init(nullptr, nullptr)) return true;
    gtk = {};
    dlclose(module);
    return false;
}
#endif

const ISciterAPI *load_engine(const char *path)
{
    // Window procedures can outlive the last package window. Pin each
    // validated engine in the process where its API has been initialized.
    static std::map<std::string, const ISciterAPI *> loaded;
    auto found = loaded.find(path);
    if (found != loaded.end()) return found->second;
    auto entry = loaded.emplace(path, nullptr).first;
#ifdef _WIN32
    auto filename = wide(path, std::strlen(path));
    HMODULE library = LoadLibraryW(filename.c_str());
    auto lookup = library ? GetProcAddress(library, "SciterAPI") : nullptr;
#else
    void *library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    auto lookup = library ? dlsym(library, "SciterAPI") : nullptr;
#endif
    using GetApi = const ISciterAPI *(SCAPI *)();
    GetApi get_api = nullptr;
    static_assert(sizeof(get_api) == sizeof(lookup), "Sciter function pointer size");
    std::memcpy(&get_api, &lookup, sizeof(get_api));
    const ISciterAPI *api = get_api ? get_api() : nullptr;
    if (!api || api->version != SCITER_API_VERSION) {
        if (library) {
#ifdef _WIN32
            FreeLibrary(library);
#else
            dlclose(library);
#endif
        }
        loaded.erase(entry);
        return nullptr;
    }
#ifdef SCITER_STANDARD
    api->SciterExec(SCITER_APP_INIT, 0, 0);
#endif
    entry->second = api;
    return api;
}

void *open_window(const char *path, int width, int height)
{
    try {
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
        if (!legacy_gtk()) return nullptr;
#endif
        const ISciterAPI *api = load_engine(path);
        if (!api) return nullptr;
        auto window = std::make_unique<Window>();
        RECT bounds = {0, 0, width, height};
        window->api = api;
        unsigned flags = SW_MAIN;
#ifndef SCITER_STANDARD
        flags |= SW_TITLEBAR | SW_RESIZEABLE | SW_CONTROLS;
#endif
        window->handle = api->SciterCreateWindow(flags, &bounds, nullptr, nullptr, nullptr);
        if (!window->handle) return nullptr;
        api->SciterSetCallback(window->handle, on_engine_notification, window.get());
        return window.release();
    } catch (...) {
        return nullptr;
    }
}

void close_window(void *opaque)
{
    auto *pending = static_cast<Window *>(opaque);
    if (pending->active_enumerations) {
        pending->close_pending = true;
        clear_window_values(pending);
        return;
    }
    std::unique_ptr<Window> window(pending);
    clear_window_values(window.get());
    if (!window->handle) return;
    // Keep the host callback installed until native teardown completes.
#ifdef SCITER_STANDARD
    window->api->SciterWindowExec(window->handle, SCITER_WINDOW_SET_STATE, SCITER_WINDOW_STATE_CLOSED, 1);
    if (window->handle)
        window->api->SciterSetCallback(window->handle, on_engine_notification, nullptr);
#elif defined(_WIN32)
    if (IsWindow(window->handle)) DestroyWindow(window->handle);
#else
    if (window->handle) gtk.destroy(gtk.toplevel(window->handle));
#endif
}

int set_html(void *opaque, const char *html)
{
    auto *window = static_cast<Window *>(opaque);
    size_t size = std::strlen(html);
    if (!window->handle || size > (std::numeric_limits<UINT>::max)()) return 0;
    return window->api->SciterLoadHtml(window->handle, reinterpret_cast<LPCBYTE>(html),
                                        static_cast<UINT>(size), nullptr);
}

int eval_integer(void *opaque, const char *source, int *result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window->handle) return 0;
    try {
        auto script = wide(source, std::strlen(source));
        if (script.size() > (std::numeric_limits<UINT>::max)()) return 0;
        // The engine fills the C VALUE representation. The C++ wrapper's
        // constructor would call the SDK's implicit loader for this process.
        static_assert(sizeof(VALUE) == sizeof(SCITER_VALUE), "Sciter value ABI");
        VALUE value;
        window->api->ValueInit(&value);
        const bool success = window->api->SciterEval(window->handle, script.c_str(),
                    static_cast<UINT>(script.size()), reinterpret_cast<SCITER_VALUE *>(&value)) &&
                             value.t == T_INT && window->api->ValueIntData(&value, result) == 0;
        window->api->ValueClear(&value);
        return success;
    } catch (...) {
        return 0;
    }
}

void show_window(void *opaque)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window->handle) return;
#ifdef SCITER_STANDARD
    window->api->SciterWindowExec(window->handle, SCITER_WINDOW_SET_STATE, SCITER_WINDOW_STATE_SHOWN, 0);
#elif defined(_WIN32)
    ShowWindow(window->handle, SW_SHOW);
#else
    gtk.show(gtk.toplevel(window->handle));
#endif
}

#if !defined(_WIN32) && !defined(SCITER_STANDARD)
void on_gtk_close(void *, void *opaque)
{
    static_cast<Window *>(opaque)->handle = nullptr;
    gtk.quit();
}
#endif

int run_window(void *opaque)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window->handle) return XL_SCITER_CLOSED;
    // Either engine's loop can dispatch destruction while another engine's
    // iterator still owns borrowed script values on this GUI thread.
    if (sciter_active_enumerations) return XL_SCITER_BUSY;
    show_window(window);
#ifdef SCITER_STANDARD
    window->api->SciterExec(SCITER_APP_LOOP, 0, 0);
#elif defined(_WIN32)
    MSG message = {};
    while (IsWindow(window->handle) && GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (message.message == WM_QUIT) PostQuitMessage(static_cast<int>(message.wParam));
#else
    gtk.connect(gtk.toplevel(window->handle), "destroy", on_gtk_close, window, nullptr, 0);
    gtk.run();
#endif
    return HV_OK;
}

}  // namespace

const SciterOperations SCITER_OPERATIONS = {open_window, close_window, set_html, eval_integer,
                                            show_window, run_window, eval_value, new_value,
                                            close_value, value_type, value_get<&ISciterAPI::ValueIntData, int>,
                                            value_get<&ISciterAPI::ValueInt64Data, INT64, int64_t>,
                                            value_get<&ISciterAPI::ValueFloatData, double>, value_text,
                                            value_bytes, value_set_bytes, value_get<&ISciterAPI::ValueElementsCount, int>,
                                            value_element<&ISciterAPI::ValueNthElementValue>,
                                            value_element<&ISciterAPI::ValueNthElementKey>, value_isolate,
                                            value_reset, value_clone, value_compare,
                                            value_set_number<&ISciterAPI::ValueIntDataSet, int>,
                                            value_set_number<&ISciterAPI::ValueInt64DataSet, int64_t>,
                                            value_set_number<&ISciterAPI::ValueFloatDataSet, double>,
                                            value_set_text, value_set_item, value_lookup, value_set_key,
                                            value_to_string, value_from_string, value_is_native_functor,
                                            value_invoke, value_enumerate, view_type,
                                            view_get<&ISciterAPI::ValueIntData, int>,
                                            view_get<&ISciterAPI::ValueInt64Data, INT64, int64_t>,
                                            view_get<&ISciterAPI::ValueFloatData, double>,
                                            view_text, view_bytes,
                                            view_get<&ISciterAPI::ValueElementsCount, int>, view_copy};
