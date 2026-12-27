// Exercise ABI 10 without relying on the presence of a particular EGL driver.
#include "../native/sciter_standard.cpp"

#include <cassert>
#include <cstdio>
#include <cstring>

thread_local size_t sciter_active_callbacks = 0;

namespace {
unsigned lookups, events, releases;
int identity;
DomHandle *current;
constexpr uintptr_t job = UINT64_C(0x1200000041);

void procedure() {}

proc_ptr_t SCAPI lookup(const char *name)
{
    ++lookups;
    if (!std::strcmp(name, "glUnknownXlangProcedure")) return procedure;
    assert(std::strcmp(name, "glDrawArrays") == 0);
    return lookups == 1 ? procedure : nullptr;
}

SCDOM_RESULT SCAPI release(HELEMENT element)
{
    assert(static_cast<void *>(element) == &identity);
    ++releases;
    return SCDOM_OK;
}

SCDOM_RESULT SCAPI dispatch(HELEMENT element, UINT code, UINT_PTR reason)
{
    assert(static_cast<void *>(element) == &identity && code == 0x135 && reason == job);
    ++events;
    assert(current->pins);
    if (events == 1) return SCDOM_OK_NOT_HANDLED;
    return SCDOM_OPERATION_FAILED;
}
}

int main()
{
    ISciterAPI api{};
    Window window{};
    window.api = &api;
    window.handle = reinterpret_cast<HWINDOW>(&window);
    api.Sciter_UnuseElement = release;
    DomHandle field(&window, &identity, true);
    current = &field;

    void *address = &identity;
    const char name[] = "glDrawArrays.extension";
    assert(event_egl_proc(&field, name, 12, &address) == XL_SCITER_UNSUPPORTED && !address);
    assert(event_egl_send(&field, 0x135, job) == XL_SCITER_UNSUPPORTED);
    api.SciterEGLGetProcAddress = lookup;
    api.SciterEGLSendEvent = dispatch;
    assert(event_egl_proc(&field, nullptr, 1, &address) == XL_SCITER_BAD_INPUT);
    assert(event_egl_proc(&field, "", 0, &address) == XL_SCITER_BAD_INPUT);
    assert(event_egl_proc(&field, "gl\0DrawArrays", 13, &address) == XL_SCITER_BAD_INPUT);
    assert(event_egl_proc(&field, name, SIZE_MAX, &address) == XL_SCITER_BAD_INPUT);
    assert(!lookups && !address);

    assert(event_egl_proc(&field, name, 12, &address) == SCDOM_OK);
    assert(reinterpret_cast<proc_ptr_t>(address) == procedure);
    assert(event_egl_proc(&field, name, 12, &address) == SCDOM_OK && !address);
    // Some dispatchers allocate entry points for arbitrary names.
    constexpr char unknown[] = "glUnknownXlangProcedure";
    assert(event_egl_proc(&field, unknown, sizeof(unknown) - 1, &address) == SCDOM_OK);
    assert(reinterpret_cast<proc_ptr_t>(address) == procedure);
    assert(event_egl_send(&field, 0x135, job) == SCDOM_OK_NOT_HANDLED);
    assert(event_egl_send(&field, 0x135, job) == SCDOM_OPERATION_FAILED);
    assert(!field.pins);

    field.clear();
    address = &identity;
    assert(event_egl_proc(&field, name, 12, &address) == XL_SCITER_CLOSED && !address);
    assert(event_egl_send(&field, 0x135, job) == XL_SCITER_CLOSED);
    assert(lookups == 3 && events == 2 && releases == 1);
    std::puts("Sciter EGL dispatch, borrowed procedures and 64-bit reasons ok");
}
