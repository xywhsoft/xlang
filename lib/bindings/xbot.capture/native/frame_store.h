#ifndef XBOT_CAPTURE_FRAME_STORE_H
#define XBOT_CAPTURE_FRAME_STORE_H
/* Experimental in-process primitive only. Never copy an initialized store. */
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
typedef struct xbc_store {
    SRWLOCK lock;
    unsigned char *pixels;
    size_t bytes;
    unsigned width, height;
    uint64_t generation;
    int closed;
} xbc_store;
enum { XBC_OK=0, XBC_NO_FRAME=1, XBC_CLOSED=2, XBC_INVALID=3, XBC_NOMEM=4, XBC_SMALL=5, XBC_EXHAUSTED=6 };
/* Init once on an unshared object. Keep object alive until all callers join. */
void xbc_init(xbc_store *s);
/* Source is top-down BGRA, with a possibly padded positive pitch. Caller
   guarantees readable source storage, no mutation during copy and no overlap
   with the store or output objects. */
int xbc_publish(xbc_store *s, unsigned width, unsigned height, size_t pitch,
                const void *src, size_t src_bytes);
/* On OK only, copies a complete tightly packed frame and updates outputs.
   If generation == *seen, returns NO_FRAME and leaves all outputs unchanged.
   Caller owns distinct, non-overlapping outputs and synchronizes their use. */
int xbc_snapshot(xbc_store *s, void *dst, size_t capacity,
                 uint64_t *seen, unsigned *width, unsigned *height);
/* Idempotent; can race publish/snapshot. Never reinitialize while shared. */
void xbc_close(xbc_store *s);
#endif
