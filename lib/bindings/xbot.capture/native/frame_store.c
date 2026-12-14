#include "frame_store.h"
#include <string.h>
#define XBC_LIMIT 4096u
void xbc_init(xbc_store *s) {
    InitializeSRWLock(&s->lock); s->pixels=NULL; s->bytes=0;
    s->width=s->height=0; s->generation=0; s->closed=0;
}
int xbc_publish(xbc_store *s, unsigned w, unsigned h, size_t pitch,
                const void *src, size_t src_bytes) {
    size_t row, need, bytes, y; unsigned char *next, *old; int result=XBC_OK;
    if (!s || !src || !w || !h || w>XBC_LIMIT || h>XBC_LIMIT) return XBC_INVALID;
    row=(size_t)w*4u; if (pitch<row || (size_t)(h-1) > (SIZE_MAX-row)/pitch) return XBC_INVALID;
    need=(size_t)(h-1)*pitch+row; if (src_bytes<need) return XBC_INVALID;
    bytes=row*(size_t)h;
    next=(unsigned char*)HeapAlloc(GetProcessHeap(),0,bytes); if (!next) return XBC_NOMEM;
    for (y=0;y<h;++y) memcpy(next+y*row,(const unsigned char*)src+y*pitch,row);
    AcquireSRWLockExclusive(&s->lock);
    if (s->closed) result=XBC_CLOSED;
    else if (s->generation==UINT64_MAX) result=XBC_EXHAUSTED;
    else {
        old=s->pixels; s->pixels=next; next=old; s->bytes=bytes;
        s->width=w; s->height=h; ++s->generation;
    }
    ReleaseSRWLockExclusive(&s->lock);
    if (next) HeapFree(GetProcessHeap(),0,next);
    return result;
}
int xbc_snapshot(xbc_store *s, void *dst, size_t cap,
                 uint64_t *seen, unsigned *w, unsigned *h) {
    int result;
    if (!s || !dst || !seen || !w || !h) return XBC_INVALID;
    AcquireSRWLockShared(&s->lock);
    if (s->closed) result=XBC_CLOSED;
    else if (!s->pixels || *seen==s->generation) result=XBC_NO_FRAME;
    else if (cap<s->bytes) result=XBC_SMALL;
    else {
        memcpy(dst,s->pixels,s->bytes); *w=s->width; *h=s->height;
        *seen=s->generation; result=XBC_OK;
    }
    ReleaseSRWLockShared(&s->lock); return result;
}
void xbc_close(xbc_store *s) {
    unsigned char *old;
    if (!s) return;
    AcquireSRWLockExclusive(&s->lock);
    old=s->pixels; s->pixels=NULL; s->bytes=0; s->closed=1;
    ReleaseSRWLockExclusive(&s->lock);
    if (old) HeapFree(GetProcessHeap(),0,old);
}
