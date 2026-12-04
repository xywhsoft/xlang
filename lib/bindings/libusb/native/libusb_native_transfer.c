#include "libusb_internal.h"
#include "../include/libusb_native_transfer_abi.h"

#include <stdlib.h>

#if defined(_WIN32) && defined(XL_USB_HEAP_DLL)
typedef void *(__cdecl *AllocateBuffer)(size_t);
typedef void (__cdecl *FreeBuffer)(void *);

static FARPROC heap_function(const char *name)
{
    /* The staged libusb DLL loads its CRT through its imports. */
    HMODULE heap = GetModuleHandleW(XL_USB_HEAP_DLL);
    return heap ? GetProcAddress(heap, name) : NULL;
}
#endif

XL_USB_API unsigned char *xl_usb_native_buffer_allocate(size_t length)
{
#ifdef _WIN32
    #ifdef XL_USB_HEAP_DLL
    union { FARPROC address; AllocateBuffer allocate; } heap;
    heap.address = heap_function("malloc");
    return heap.address ? heap.allocate(length ? length : 1) : NULL;
    #else
    (void)length;
    return NULL;
    #endif
#else
    return malloc(length ? length : 1);
#endif
}

XL_USB_API void xl_usb_native_buffer_free(unsigned char *buffer)
{
#ifdef _WIN32
    #ifdef XL_USB_HEAP_DLL
    union { FARPROC address; FreeBuffer release; } heap;
    heap.address = heap_function("free");
    if (heap.address) heap.release(buffer);
    #else
    (void)buffer;
    #endif
#else
    free(buffer);
#endif
}
