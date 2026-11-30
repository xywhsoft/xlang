#if defined(__linux__) && defined(__GLIBC__) && !defined(XRT_FEATURE_MEMORY_DEBUG)
#include <malloc.h>
#define XLS_RUNTIME_GLIBC_TRIM 1
#endif

#if !defined(XRT_FEATURE_MEMORY_DEBUG)
typedef struct idle_span {
    uintptr_t first;
    uintptr_t end;
    xrt_heap_span* span;
    uint32 freeBlocks;
} idle_span;

/* The allocator only adds spans. Serializing trims keeps the descriptors
 * in each snapshot alive until this trim unlinks its retired spans. */
static xatomic32 heapTrimming = XRT_ATOMIC32_INIT(0);

static int idleSpanCompare(const void* a, const void* b)
{
    uintptr_t left = ((const idle_span*)a)->first;
    uintptr_t right = ((const idle_span*)b)->first;
    return (left > right) - (left < right);
}

static idle_span* idleSpanFind(idle_span* spans, size_t count, uint16 index,
                               size_t stride, const xrt_heap_free* block)
{
    uintptr_t address = (uintptr_t)block;
    size_t first = 0, end = count;
    while (first < end) {
        size_t middle = first + (end - first) / 2;
        if (spans[middle].first <= address) first = middle + 1;
        else end = middle;
    }
    if (!first) return NULL;
    idle_span* span = &spans[first - 1];
    return address < span->end && span->span->Class == index &&
           (address - span->first) % stride == 0 ? span : NULL;
}

static void trimIdleClass(idle_span* spans, size_t count, uint16 index,
                          const xcancel* cancel)
{
    xrt_heap_class* cls = &__xrtHeap.Classes[index];
    /* Leave a bounded supply available to threads that resume mid-scan. */
    const uint32 reserve = 8u * XRT_HEAP_CACHE_LIMIT;
    __xrtSpinLock(&cls->Lock);
    if (cls->FreeCount <= reserve) {
        __xrtSpinUnlock(&cls->Lock);
        return;
    }
    xrt_heap_free* reserveTail = cls->Free;
    for (uint32 i = 1; i < reserve; ++i) reserveTail = reserveTail->Next;
    xrt_heap_free* head = reserveTail->Next;
    uint32 detached = cls->FreeCount - reserve;
    reserveTail->Next = NULL;
    cls->FreeCount = reserve;
    __xrtSpinUnlock(&cls->Lock);

    size_t stride = __xrtHeapAlign(__xrtHeapHeaderSize() + __xrtHeapClassCapacity(index));
    xrt_heap_free* tail = NULL;
    uint32 visited = 0;
    bool cancelled = false;
    /* A span qualifies only when every block belongs to this detached chain.
     * Live blocks, thread caches and concurrent frees cannot be counted here. */
    for (xrt_heap_free* block = head; block; block = block->Next) {
        if (!cancelled && visited % 1024u == 0) cancelled = xrtCancelRequested(cancel);
        if (!cancelled) {
            idle_span* span = idleSpanFind(spans, count, index, stride, block);
            if (span) ++span->freeBlocks;
        }
        ++visited;
        tail = block;
    }
    if (cancelled || visited != detached || xrtCancelRequested(cancel)) {
        __xrtHeapPush(index, head, tail, detached);
        return;
    }

    xrt_heap_free* kept = NULL;
    xrt_heap_free** nextKept = &kept;
    uint32 remaining = 0, retired = 0;
    tail = NULL;
    /* Once rewriting the chain starts, finish the class before cancelling. */
    for (xrt_heap_free* block = head; block;) {
        xrt_heap_free* next = block->Next;
        idle_span* span = idleSpanFind(spans, count, index, stride, block);
        if (span && span->freeBlocks == span->span->BlockCount) {
            if (!span->span->Reserved) {
                span->span->Reserved = 1;
                ++retired;
            }
        } else {
            *nextKept = block;
            nextKept = &block->Next;
            tail = block;
            ++remaining;
        }
        block = next;
    }
    *nextKept = NULL;
    if (kept) __xrtHeapPush(index, kept, tail, remaining);
    if (retired) {
        __xrtSpinLock(&cls->Lock);
        cls->SpanCount -= retired;
        __xrtSpinUnlock(&cls->Lock);
    }
}

static void reclaimIdleSpans(const xcancel* cancel)
{
    size_t capacity = 0;
    __xrtHeapEnsure();
    __xrtSpinLock(&__xrtHeap.SpanLock);
    for (xrt_heap_span* span = __xrtHeap.Spans; span; span = span->Next) ++capacity;
    __xrtSpinUnlock(&__xrtHeap.SpanLock);
    if (!capacity || xrtCancelRequested(cancel)) return;

    idle_span* spans = calloc(capacity, sizeof(*spans));
    if (!spans) return;
    size_t count = 0;
    __xrtSpinLock(&__xrtHeap.SpanLock);
    for (xrt_heap_span* span = __xrtHeap.Spans; span && count < capacity; span = span->Next) {
        uintptr_t first = (uintptr_t)((unsigned char*)span + __xrtHeapAlign(sizeof(*span)) + __xrtHeapHeaderSize());
        size_t stride = __xrtHeapAlign(__xrtHeapHeaderSize() + __xrtHeapClassCapacity(span->Class));
        spans[count++] = (idle_span){first, first + stride * span->BlockCount, span, 0};
    }
    __xrtSpinUnlock(&__xrtHeap.SpanLock);
    qsort(spans, count, sizeof(*spans), idleSpanCompare);
    for (uint16 index = 0; index < XRT_HEAP_CLASS_COUNT && !xrtCancelRequested(cancel); ++index)
        trimIdleClass(spans, count, index, cancel);
    free(spans);

    /* Reserved is initialized to zero by this XRT allocator. Only this idle
     * trim marks it. Unlink under the span lock, then free outside it. */
    xrt_heap_span* retired = NULL;
    __xrtSpinLock(&__xrtHeap.SpanLock);
    xrt_heap_span** link = &__xrtHeap.Spans;
    while (*link) {
        xrt_heap_span* span = *link;
        if (span->Reserved != 1) {
            link = &span->Next;
            continue;
        }
        *link = span->Next;
        span->Next = retired;
        retired = span;
    }
    __xrtSpinUnlock(&__xrtHeap.SpanLock);
#if defined(XLS_RUNTIME_WIN64_SPAN_BACKING)
    if (spanVmEnabled) {
        span_vm_region* dirty = NULL;
        while (retired) {
            xrt_heap_span* next = retired->Next;
            spanVmRetire(retired->Allocation, &dirty);
            retired = next;
        }
        spanVmReturnIdle(dirty);
        return;
    }
#endif
    while (retired) {
        xrt_heap_span* next = retired->Next;
        __xrtBackingFree(retired->Allocation);
        retired = next;
    }
}
#endif

void xlsRuntimeEnableIdleHeapPages(void)
{
#if defined(XLS_RUNTIME_WIN64_SPAN_BACKING)
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    if (system.dwPageSize != SPAN_VM_PAGE || SPAN_VM_PAGE % XRT_HEAP_ALIGNMENT) return;

    /* Select a single backing for the lifetime of this standalone process.
     * A caller that supplied its own XRT allocator retains that allocator. */
    __xrtSpinLock(&__xrtAllocatorLock);
    if (!__xrtAllocatorLocked && !__xrtAllocator.Context &&
        __xrtAllocator.Alloc == __xrtSystemAlloc && __xrtAllocator.Realloc == __xrtSystemRealloc &&
        __xrtAllocator.Free == __xrtSystemFree) {
        spanVmEnabled = true;
        __xrtAllocatorLocked = true;
    }
    __xrtSpinUnlock(&__xrtAllocatorLock);
#endif
}

void xlsRuntimeTrimIdleHeap(const xcancel* cancel)
{
#if defined(XRT_FEATURE_MEMORY_DEBUG)
    /* Debug allocation inspection requires stable pooled span descriptors. */
    (void)cancel;
#else
    uint32 expected = 0;
    if (xrtCancelRequested(cancel) ||
        !xrtAtomic32CompareExchange(&heapTrimming, &expected, 1, XMEMORY_ACQUIRE, XMEMORY_RELAXED)) return;
    reclaimIdleSpans(cancel);
#if defined(XLS_RUNTIME_GLIBC_TRIM)
    /* Freeing complete XRT spans can leave their pages resident in glibc
     * arenas. At idle, ask the standalone server's default heap to return
     * those pages. Release the XRT lock before invoking the system allocator. */
    __xrtSpinLock(&__xrtAllocatorLock);
    bool systemHeap = !__xrtAllocator.Context &&
        __xrtAllocator.Alloc == __xrtSystemAlloc && __xrtAllocator.Realloc == __xrtSystemRealloc &&
        __xrtAllocator.Free == __xrtSystemFree;
    __xrtSpinUnlock(&__xrtAllocatorLock);
    if (systemHeap && !xrtCancelRequested(cancel)) (void)malloc_trim(0);
#endif
    xrtAtomic32Store(&heapTrimming, 0, XMEMORY_RELEASE);
#endif
}
