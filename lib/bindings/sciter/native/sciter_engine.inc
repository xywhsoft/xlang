#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <dlfcn.h>
#include <iconv.h>
#endif

namespace {

struct Value;
struct Window;
struct DomHandle;
struct EventSubscription;
struct ResourceRequest;

struct ResourceHandler {
    xl_sciter_resource_handler invoke = nullptr;
    void *user = nullptr;
    xl_sciter_functor_owner owner{};
};

struct FunctorWindow {
    Window *window;
    std::thread::id thread;
};

// A diagnostic callback can run while a script is on the native stack.
// Never call back into the VM from that stack. Store an independent copy
// and pass only a monotonically assigned token through the engine.
struct DebugMessage {
    unsigned source = 0;
    unsigned severity = 0;
    size_t length = 0;
    std::unique_ptr<void, decltype(&std::free)> data{nullptr, std::free};
};

struct DebugLog {
    std::vector<DebugMessage> messages;
    size_t head = 0;
    size_t count = 0;
    size_t bytes = 0;
    uint64_t dropped = 0;
    uintptr_t token = 0;
    DebugLog *next = nullptr;
};

struct IntegerAsset;

#if defined(_WIN32) && !defined(SCITER_STANDARD)
struct DirectXFrame;
#endif

struct Window {
    const ISciterAPI *api;
    HWINDOW handle;
    IntegerAsset *assets = nullptr;
    DebugLog diagnostics;
    Value *values;
    DomHandle *dom_handles;
    EventSubscription *subscriptions;
    ResourceHandler resources;
    ResourceRequest *requests = nullptr;
    std::thread::id resource_thread = std::this_thread::get_id();
    std::shared_ptr<FunctorWindow> functor_window;
    size_t active_calls;
    size_t active_functors;
    size_t dom_calls;
    bool querying_asset = false;
    bool sorting = false;
    bool loading_document;
    bool close_pending;
#if defined(_WIN32) && !defined(SCITER_STANDARD)
    std::shared_ptr<DirectXFrame> directx;
#endif
    bool embedded = false;
    bool close_posted;
    bool disposing;
    bool running;
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
    unsigned close_source;
    void *owned_widget = nullptr;
    void *preview_host = nullptr;
#endif
};

void close_window(void *opaque);
void finish_window_close(Window *window);
void post_window_close(Window *window);
bool has_document_host(const Window *window);

bool window_accepts_values(const Window *window)
{
    return window && window->handle && !window->close_pending;
}

class WindowCall {
    Window *window;

public:
    explicit WindowCall(Window *owner) : window(owner) { ++window->active_calls; }
    ~WindowCall()
    {
        --window->active_calls;
        finish_window_close(window);
    }
};

static const char posted_close_tag = 0;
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
#include "sciter_functor.inc"
#include "sciter_dom.inc"
#include "sciter_events.inc"
#include "sciter_debug.inc"
#include "sciter_window.inc"
#include "sciter_assets.inc"
#include "sciter_resources.inc"
#include "sciter_graphics.inc"

void invalidate_window(Window *window)
{
    detach_debug(window, false);
    WindowCall call(window);
    window->handle = nullptr;
    if (window->functor_window) window->functor_window->window = nullptr;
    clear_global_assets(window, false);
    clear_resources(window);
    clear_event_subscriptions(window, false);
    clear_dom_handles(window);
    clear_window_values(window);
}

UINT SC_CALLBACK on_engine_notification(LPSCITER_CALLBACK_NOTIFICATION notification, LPVOID tag)
{
    auto *window = static_cast<Window *>(tag);
    if (!window) return 0;
    if (notification->code == SC_LOAD_DATA || notification->code == SC_DATA_LOADED)
        return resource_notification(window, notification);
    if (notification->code == SC_ENGINE_DESTROYED) {
        invalidate_window(window);
    } else if (notification->code == SC_POSTED_NOTIFICATION) {
        auto *posted = reinterpret_cast<LPSCN_POSTED_NOTIFICATION>(notification);
        if (posted->wparam == reinterpret_cast<UINT_PTR>(&posted_close_tag)) {
            window->close_posted = false;
            finish_window_close(window);
        }
    }
    return 0;
}

#if !defined(_WIN32) && !defined(SCITER_STANDARD)
// The older GTK engine returns a child widget. Its application loop belongs
// to GTK, while the current windowed SDK supplies its own application loop.
struct Gtk {
    void *(*parent)(void *);
    int (*is_type)(void *, size_t);
    size_t (*window_type)();
    void *(*new_window)(int);
    void (*add_child)(void *, void *);
    int (*init)(int *, char ***);
    void *(*toplevel)(void *);
    void (*destroy)(void *);
    void (*show)(void *);
    void (*run)();
    void (*quit)();
    unsigned long (*connect)(void *, const char *, void (*)(void *, void *),
                             void *, void *, int);
    unsigned (*idle_add)(int, int (*)(void *), void *, void (*)(void *));
    int (*source_remove)(unsigned);
    void (*disconnect)(void *, unsigned long);
    void *(*ref_sink)(void *);
    void (*unref)(void *);
    void (*set_data)(void *, const char *, void *, void (*)(void *));
};

Gtk gtk;

bool legacy_gtk()
{
    if (gtk.init) return true;
    void *module = dlopen("libgtk-3.so.0", RTLD_NOW | RTLD_GLOBAL);
    if (!module) return false;
    gtk.parent = reinterpret_cast<decltype(gtk.parent)>(dlsym(module, "gtk_widget_get_parent"));
    gtk.is_type = reinterpret_cast<decltype(gtk.is_type)>(dlsym(module, "g_type_check_instance_is_a"));
    gtk.window_type = reinterpret_cast<decltype(gtk.window_type)>(dlsym(module, "gtk_window_get_type"));
    gtk.new_window = reinterpret_cast<decltype(gtk.new_window)>(dlsym(module, "gtk_window_new"));
    gtk.add_child = reinterpret_cast<decltype(gtk.add_child)>(dlsym(module, "gtk_container_add"));
    gtk.init = reinterpret_cast<decltype(gtk.init)>(dlsym(module, "gtk_init_check"));
    gtk.toplevel = reinterpret_cast<decltype(gtk.toplevel)>(dlsym(module, "gtk_widget_get_toplevel"));
    gtk.destroy = reinterpret_cast<decltype(gtk.destroy)>(dlsym(module, "gtk_widget_destroy"));
    gtk.show = reinterpret_cast<decltype(gtk.show)>(dlsym(module, "gtk_widget_show_all"));
    gtk.run = reinterpret_cast<decltype(gtk.run)>(dlsym(module, "gtk_main"));
    gtk.quit = reinterpret_cast<decltype(gtk.quit)>(dlsym(module, "gtk_main_quit"));
    gtk.connect = reinterpret_cast<decltype(gtk.connect)>(dlsym(module, "g_signal_connect_data"));
    gtk.disconnect = reinterpret_cast<decltype(gtk.disconnect)>(dlsym(module, "g_signal_handler_disconnect"));
    gtk.idle_add = reinterpret_cast<decltype(gtk.idle_add)>(dlsym(module, "g_idle_add_full"));
    gtk.source_remove = reinterpret_cast<decltype(gtk.source_remove)>(dlsym(module, "g_source_remove"));
    gtk.ref_sink = reinterpret_cast<decltype(gtk.ref_sink)>(dlsym(module, "g_object_ref_sink"));
    gtk.unref = reinterpret_cast<decltype(gtk.unref)>(dlsym(module, "g_object_unref"));
    gtk.set_data = reinterpret_cast<decltype(gtk.set_data)>(dlsym(module, "g_object_set_data_full"));
    if (gtk.init && gtk.toplevel && gtk.destroy && gtk.show && gtk.run && gtk.quit &&
        gtk.connect && gtk.disconnect && gtk.idle_add && gtk.source_remove && gtk.init(nullptr, nullptr)) return true;
    gtk = {};
    dlclose(module);
    return false;
}
#endif

const ISciterAPI *initialize_engine(const char *path)
{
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
        return nullptr;
    }
#ifdef SCITER_STANDARD
    api->SciterExec(SCITER_APP_INIT, 0, 0);
#endif
    return api;
}

// Window procedures can outlive the last window. Pin each validated engine,
// but never hold a cache lock while calling the OS loader or Sciter. A second
// open during initialization (including reentry) can retry once it finishes.
struct EngineCache {
    std::mutex lock;
    std::map<std::string, const ISciterAPI *> loaded;

    const ISciterAPI *get(const char *path, const ISciterAPI *(*initialize)(const char *))
    {
        if (!path || !*path) return nullptr;
        decltype(loaded)::iterator entry;
        {
            std::lock_guard<std::mutex> guard(lock);
            entry = loaded.find(path);
            if (entry != loaded.end()) return entry->second;
            entry = loaded.emplace(path, nullptr).first;
        }
        const ISciterAPI *api = nullptr;
        try {
            api = initialize(path);
        } catch (...) {
            std::lock_guard<std::mutex> guard(lock);
            loaded.erase(entry);
            throw;
        }
        std::lock_guard<std::mutex> guard(lock);
        if (api) entry->second = api;
        else loaded.erase(entry);
        return api;
    }
};

const ISciterAPI *load_engine(const char *path)
{
    static EngineCache cache;
    return cache.get(path, initialize_engine);
}

int apply_master_css(const ISciterAPI *api, const char *data, size_t length, bool append)
{
    auto update = append ? api->SciterAppendMasterCSS : api->SciterSetMasterCSS;
    if (!update) return XL_SCITER_UNSUPPORTED;
    if (!update(reinterpret_cast<LPCBYTE>(data ? data : ""), static_cast<UINT>(length)))
        return XL_SCITER_REJECTED;
    return HV_OK;
}

int master_css(const char *path, const char *data, size_t length, bool append)
{
    if (sciter_active_callbacks) return XL_SCITER_BUSY;
    if (!path || !*path || !document_size_valid(data, length)) return XL_SCITER_BAD_INPUT;
    try {
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
        if (!legacy_gtk()) return XL_SCITER_REJECTED;
#endif
        const ISciterAPI *api = load_engine(path);
        if (!api) return XL_SCITER_WRONG_ENGINE;
        return apply_master_css(api, data, length, append);
    } catch (const std::bad_alloc &) {
        return XL_SCITER_NO_MEMORY;
    } catch (...) {
        return XL_SCITER_REJECTED;
    }
}

#ifdef _WIN32
// A child can outlive a call into the host. Keep just the pinned API table
// on its HWND, never a pointer to the xlang window wrapper or a stack frame.
constexpr wchar_t child_api_key[] = L"xl.sciter.child.api";
thread_local const ISciterAPI *creating_child = nullptr;

template<bool DefaultProc>
LRESULT CALLBACK child_proc(HWND child, UINT message, WPARAM wparam, LPARAM lparam)
{
    auto *api = static_cast<const ISciterAPI *>(GetPropW(child, child_api_key));
    if (message == WM_NCCREATE) {
        api = creating_child;
        const auto *args = reinterpret_cast<const CREATESTRUCTW *>(lparam);
        if (!api || args->lpCreateParams != api ||
            !SetPropW(child, child_api_key, const_cast<ISciterAPI *>(api))) return FALSE;
    }
    if (!api) return DefWindowProcW(child, message, wparam, lparam);
    SBOOL handled = FALSE;
    LRESULT result;
    if constexpr (DefaultProc) {
        result = api->SciterProc(child, message, wparam, lparam);
        handled = TRUE;
    } else {
        result = api->SciterProcND(child, message, wparam, lparam, &handled);
    }
    if (message == WM_NCDESTROY) RemovePropW(child, child_api_key);
    return handled ? result : DefWindowProcW(child, message, wparam, lparam);
}

HWND create_child(const ISciterAPI *api, HWND parent, int width, int height, bool use_default)
{
    if (use_default ? !api->SciterProc : !api->SciterProcND) return nullptr;
    WNDCLASSW cls{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            child_api_key, &cls.hInstance)) return nullptr;
#ifdef SCITER_STANDARD
    cls.lpszClassName = L"xl.sciter.standard.child";
#else
    cls.lpszClassName = use_default ? L"xl.sciter.legacy.default" : L"xl.sciter.legacy.child";
#endif
    cls.lpfnWndProc = use_default ? child_proc<true> : child_proc<false>;
    if (!RegisterClassW(&cls)) {
        WNDCLASSW existing{};
        if (GetLastError() != ERROR_CLASS_ALREADY_EXISTS ||
            !GetClassInfoW(cls.hInstance, cls.lpszClassName, &existing) ||
            existing.lpfnWndProc != cls.lpfnWndProc) return nullptr;
    }
    // The host owns the event loop and decides when to show the view.
    const ISciterAPI *previous = creating_child;
    creating_child = api;
    HWND child = CreateWindowExW(WS_EX_NOPARENTNOTIFY, cls.lpszClassName, L"",
                                 WS_CHILD | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
                                 0, 0, width, height, parent, nullptr, cls.hInstance,
                                 const_cast<ISciterAPI *>(api));
    creating_child = previous;
    return child;
}
#endif

void *open_child(const char *path, void *parent, int width, int height, bool use_default)
{
#ifdef _WIN32
    auto hwnd = static_cast<HWND>(parent);
    if (GetWindowThreadProcessId(hwnd, nullptr) != GetCurrentThreadId()) return nullptr;
    try {
        auto *api = load_engine(path);
        if (!api || GetWindowThreadProcessId(hwnd, nullptr) != GetCurrentThreadId()) return nullptr;
        auto window = std::make_unique<Window>();
        window->api = api;
        window->embedded = true;
        window->handle = create_child(api, hwnd, width, height, use_default);
        if (!window->handle) return nullptr;
        api->SciterSetCallback(window->handle, on_engine_notification, window.get());
        return window.release();
    } catch (...) {
        return nullptr;
    }
#else
    (void)path;
    (void)parent;
    (void)width;
    (void)height;
    (void)use_default;
    return nullptr;
#endif
}

#include "sciter_gtk.inc"
#include "sciter_directx.inc"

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
        unsigned flags = 0;
#ifdef SCITER_STANDARD
        // Only the standard engine owns the application loop. Classic SW_MAIN
        // posts WM_QUIT on Windows or stops the active GTK loop, even when
        // closing a hidden helper. Classic run_window watches its own window.
        flags |= SW_MAIN;
#endif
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

#if !defined(_WIN32) && !defined(SCITER_STANDARD)
int close_from_gtk_idle(void *opaque)
{
    auto *window = static_cast<Window *>(opaque);
    window->close_source = 0;
    window->close_posted = false;
    finish_window_close(window);
    return G_SOURCE_REMOVE;
}
#endif

void post_window_close(Window *window)
{
    if (!window->close_pending || window->close_posted || !window->handle || window->active_calls)
        return;
    window->close_posted = true;
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
    // The GTK engine posts notifications from an engine-owned idle handler.
    // Closing there tears down the handler before its dispatch has ended.
    window->close_source = gtk.idle_add(G_PRIORITY_LOW, close_from_gtk_idle, window, nullptr);
    if (!window->close_source) window->close_posted = false;
#else
    window->api->SciterPostCallback(window->handle, reinterpret_cast<UINT_PTR>(&posted_close_tag), 0, 1);
#endif
}

void finish_window_close(Window *window)
{
    if (!window->close_pending || window->active_calls || window->active_functors || window->disposing)
        return;
    window->disposing = true;
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
    if (window->close_source) {
        gtk.source_remove(window->close_source);
        window->close_source = 0;
        window->close_posted = false;
    }
#endif
    clear_global_assets(window, true);
    detach_debug(window, true);
    clear_resources(window);
    clear_event_subscriptions(window, true);
    clear_dom_handles(window);
    clear_window_values(window);
#if !defined(_WIN32) && !defined(SCITER_STANDARD)
    // In embedded mode only the child is ours. Even after an engine
    // notification the GTK object can still be waiting for destruction.
    if (window->owned_widget) gtk.destroy(window->owned_widget);
    if (window->preview_host) {
        gtk.destroy(window->preview_host);
        gtk.unref(window->preview_host);
        window->preview_host = nullptr;
    }
#endif
    // Keep the host callback installed until native teardown completes.
    if (window->handle) {
#ifdef SCITER_STANDARD
#ifdef _WIN32
        if (window->embedded) {
            if (IsWindow(window->handle)) DestroyWindow(window->handle);
        } else
#endif
        {
            window->api->SciterWindowExec(window->handle, SCITER_WINDOW_SET_STATE, SCITER_WINDOW_STATE_CLOSED, 1);
            if (window->handle)
                window->api->SciterSetCallback(window->handle, on_engine_notification, nullptr);
        }
#elif defined(_WIN32)
        if (IsWindow(window->handle)) DestroyWindow(window->handle);
#else
        if (!window->embedded) gtk.destroy(gtk.toplevel(window->handle));
#endif
        window->handle = nullptr;
    }
    clear_event_subscriptions(window, false);
    if (window->running) {
        window->disposing = false;
        return;
    }
    delete window;
}

void close_window(void *opaque)
{
    auto *window = static_cast<Window *>(opaque);
    window->close_pending = true;
    if (window->functor_window) window->functor_window->window = nullptr;
    finish_window_close(window);
}

int set_html(void *opaque, const char *html)
{
    auto *window = static_cast<Window *>(opaque);
    size_t size = std::strlen(html);
    if (!window_accepts_values(window) || size > (std::numeric_limits<UINT>::max)()) return 0;
    if (window->dom_calls || window->loading_document || !has_document_host(window)) return 0;
    DocumentLoad call(window);
    if (!window_accepts_values(window) || !has_document_host(window)) return 0;
    return window->api->SciterLoadHtml(window->handle, reinterpret_cast<LPCBYTE>(html),
                                        static_cast<UINT>(size), nullptr);
}

int eval_integer(void *opaque, const char *source, int *result)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return 0;
    WindowCall call(window);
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
                             window_accepts_values(window) && value.t == T_INT &&
                             window->api->ValueIntData(&value, result) == 0;
        window->api->ValueClear(&value);
        return success;
    } catch (...) {
        return 0;
    }
}

void show_window(void *opaque)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return;
    WindowCall call(window);
#if defined(SCITER_STANDARD) && defined(_WIN32)
    if (window->embedded) {
        ShowWindow(window->handle, SW_SHOW);
        return;
    }
#endif
#ifdef SCITER_STANDARD
    window->api->SciterWindowExec(window->handle, SCITER_WINDOW_SET_STATE, SCITER_WINDOW_STATE_SHOWN, 0);
#elif defined(_WIN32)
    ShowWindow(window->handle, SW_SHOW);
#else
    gtk.show(window->embedded ? window->handle : gtk.toplevel(window->handle));
#endif
}

#if !defined(_WIN32) && !defined(SCITER_STANDARD)
struct GtkLoop {
    Window *window;
    unsigned long hook = 0;
};

void on_gtk_close(void *top, void *opaque)
{
    auto *loop = static_cast<GtkLoop *>(opaque);
    gtk.disconnect(top, loop->hook);
    loop->hook = 0;
    loop->window->handle = nullptr;
    gtk.quit();
}
#endif

#ifdef _WIN32
void dispatch_message(Window *window, MSG &message)
{
#ifndef SCITER_STANDARD
    // Classic popup handling may consume translation, not dispatch.
    auto translate = window->api->SciterTranslateMessage;
    if (!translate || !translate(&message)) TranslateMessage(&message);
#else
    (void)window;
    TranslateMessage(&message);
#endif
    DispatchMessageW(&message);
}
#endif

int visit_factory(void *opaque, bool writing, xl_sciter_factory_visitor visit, void *user)
{
    auto *window = static_cast<Window *>(opaque);
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#if defined(_WIN32) && !defined(SCITER_STANDARD)
    if (window->active_calls || sciter_active_callbacks) return XL_SCITER_BUSY;
    auto acquire = writing ? window->api->SciterDWFactory : window->api->SciterD2DFactory;
    if (!acquire) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    IUnknown *object = nullptr;
    const bool accepted = acquire(&object) != 0;
    if (!object) return XL_SCITER_REJECTED;
    // The SDK gives the caller one reference, including on every repeat lookup.
    auto release = [](IUnknown *value) { value->Release(); };
    std::unique_ptr<IUnknown, decltype(release)> owned(object, release);
    if (!accepted) return XL_SCITER_REJECTED;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    const xl_sciter_factory_view view{object, writing};
    CallbackBoundary callback;
    const int ok = visit(&view, user);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return ok ? static_cast<int>(HV_OK) : XL_SCITER_REJECTED;
#else
    (void)writing;
    (void)visit;
    (void)user;
    return XL_SCITER_UNSUPPORTED;
#endif
}

int render_d2d(void *opaque, void *target)
{
    auto *window = static_cast<Window *>(opaque);
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (!target) return XL_SCITER_BAD_INPUT;
#if defined(_WIN32) && !defined(SCITER_STANDARD)
    if (window->active_calls || sciter_active_callbacks) return XL_SCITER_BUSY;
    auto render = window->api->SciterRenderD2D;
    if (!render) return XL_SCITER_UNSUPPORTED;
    WindowCall call(window);
    const bool ok = render(window->handle, static_cast<IUnknown *>(target)) != 0;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return ok ? static_cast<int>(HV_OK) : XL_SCITER_REJECTED;
#else
    return XL_SCITER_UNSUPPORTED;
#endif
}

int pump_messages(void *opaque, unsigned limit, unsigned *dispatched, int *quit)
{
    auto *window = static_cast<Window *>(opaque);
    if (window->resource_thread != std::this_thread::get_id()) return XL_SCITER_BUSY;
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (sciter_active_callbacks || window->active_calls || window->running) return XL_SCITER_BUSY;
#ifdef _WIN32
    // Both PeekMessage and DispatchMessage can call back into xlang. Defer
    // disposal until the final status and count have been copied out.
    WindowCall call(window);
    const HWND target = window->handle;
    MSG message = {};
    // A quit belongs to the entire UI thread. Leave the original message
    // and its exit code in the queue for the outer event loop.
    if (PeekMessageW(&message, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE)) {
        *quit = 1;
        if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
        return HV_OK;
    }
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#ifdef SCITER_STANDARD
    // Sciter queues DOM posts and timers outside the HWND message queue.
    // Poll its scheduler without entering SCITER_APP_LOOP_ITERATION.
    if (window->api->SciterExec)
        window->api->SciterExec(SCITER_APP_LOOP_HEARTBIT, 0, 0);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
#endif
    while (*dispatched < limit && window_accepts_values(window) &&
           PeekMessageW(&message, target, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
            PostQuitMessage(static_cast<int>(message.wParam));
            *quit = 1;
            break;
        }
        if (!window_accepts_values(window)) break;
        dispatch_message(window, message);
        ++*dispatched;
    }
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    return HV_OK;
#else
    (void)limit;
    (void)dispatched;
    (void)quit;
    return XL_SCITER_UNSUPPORTED;
#endif
}

int run_window(void *opaque)
{
    auto *window = static_cast<Window *>(opaque);
    if (!window_accepts_values(window)) return XL_SCITER_CLOSED;
    if (window->embedded) return XL_SCITER_BUSY;
    // Either engine's loop can dispatch destruction while a script callback
    // still owns borrowed values on this GUI thread.
    if (sciter_active_callbacks || window->running) return XL_SCITER_BUSY;
    window->running = true;
    show_window(window);
    if (window->handle) {
#ifdef SCITER_STANDARD
        window->api->SciterExec(SCITER_APP_LOOP, 0, 0);
#elif defined(_WIN32)
        MSG message = {};
        while (IsWindow(window->handle) && GetMessageW(&message, nullptr, 0, 0) > 0) {
            dispatch_message(window, message);
        }
        if (message.message == WM_QUIT) PostQuitMessage(static_cast<int>(message.wParam));
#else
        void *top = gtk.toplevel(window->handle);
        GtkLoop loop{window};
        loop.hook = gtk.connect(top, "destroy", on_gtk_close, &loop, nullptr, 0);
        if (!loop.hook) {
            window->running = false;
            return XL_SCITER_REJECTED;
        }
        gtk.run();
        // A host may stop the loop without destroying this window. Remove
        // the hook before its stack data expires or another loop starts.
        if (loop.hook) gtk.disconnect(top, loop.hook);
#endif
    }
    window->running = false;
    finish_window_close(window);
    return HV_OK;
}

}  // namespace

const SciterOperations SCITER_OPERATIONS = {open_window, close_window, set_html, eval_integer,
                                            show_window, pump_messages, run_window, eval_value, new_value,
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
                                            view_get<&ISciterAPI::ValueElementsCount, int>, view_copy,
                                            value_set_functor,
                                            functor_set_number<&ISciterAPI::ValueIntDataSet, int>,
                                            functor_set_number<&ISciterAPI::ValueInt64DataSet, int64_t>,
                                            functor_set_number<&ISciterAPI::ValueFloatDataSet, double>,
                                            functor_set_text, functor_set_bytes, functor_set_value,
                                            window_load_file,
                                            window_load_html,
                                            window_set_text<&ISciterAPI::SciterSetHomeURL>,
                                            master_css,
                                            window_set_css,
                                            window_set_text<&ISciterAPI::SciterSetMediaType>,
                                            window_set_media_vars, window_set_option, window_get_ppi,
                                            window_min_width, window_min_height, window_engine_version,
                                            window_debug, window_debug_status, window_next_debug, window_host_attached,
                                            window_atom, global_integers, window_atom_name, window_set_variable, window_get_variable, script_operation,
                                            window_get_state, window_set_state, window_activate,
                                            window_get_placement, window_set_placement, &dom_operations,
                                            text_wrap, text_unwrap, graphic_wrap, graphic_unwrap,
                                            image_open, set_resource_handler,
                                            open_archive, archive_item, close_archive,
                                            visit_factory, open_child, render_d2d, open_directx, paint_directx,
                                            open_gtk_widget, gtk_handle, attach_gtk_preview};
