/* Private Windows x64 backing. Each independently allocated XRT span
 * occupies one slot in a reserved region of equal-sized slots. */
#define SPAN_VM_PAGE 4096u
#define SPAN_VM_REGION (64u * SPAN_VM_PAGE)
#define SPAN_VM_BUCKETS 3u
#define SPAN_VM_COMMIT_SLOTS 8u

typedef struct span_vm_region span_vm_region;
typedef struct span_vm_slot {
    span_vm_region* owner;
    uint32 index;
} span_vm_slot;
struct span_vm_region {
    span_vm_region* next;
    span_vm_region** link;
    span_vm_region* nextDirty;
    unsigned char* base;
    uint64 used;
    uint64 committed;
    uint64 mask;
    uint32 stride;
    uint32 bucket;
    bool dirty;
};

static bool spanVmEnabled;
static xrt_spinlock spanVmLock = XRT_SPIN_INIT;
static span_vm_region* spanVmAvailable[SPAN_VM_BUCKETS];

static uint32 spanVmBlockCount(size_t spanHeader, size_t stride)
{
    size_t prefix = __xrtHeapAlign(sizeof(span_vm_slot));
    size_t minimum = prefix + spanHeader + stride * XRT_HEAP_SPAN_MIN_BLOCKS;
    size_t pages = (minimum + SPAN_VM_PAGE - 1u) & ~(size_t)(SPAN_VM_PAGE - 1u);
    return (uint32)((pages - prefix - spanHeader) / stride);
}

static uint64 spanVmMask(uint32 count)
{
    return UINT64_MAX >> (64u - count);
}

static void spanVmAddAvailable(span_vm_region* region)
{
    span_vm_region** link = &spanVmAvailable[region->bucket];
    region->link = link;
    region->next = *link;
    if (*link) (*link)->link = &region->next;
    *link = region;
}

static void spanVmRemoveAvailable(span_vm_region* region)
{
    if (!region->link) return;
    *region->link = region->next;
    if (region->next) region->next->link = region->link;
    region->next = NULL;
    region->link = NULL;
}

static span_vm_region* spanVmCreate(uint32 bucket)
{
    span_vm_region* region = calloc(1, sizeof(*region));
    if (!region) return NULL;
    region->stride = (bucket + 1u) * SPAN_VM_PAGE;
    region->bucket = bucket;
    region->mask = spanVmMask(SPAN_VM_REGION / region->stride);
    region->base = VirtualAlloc(NULL, SPAN_VM_REGION, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!region->base) {
        free(region);
        return NULL;
    }
    region->committed = region->mask;
    spanVmAddAvailable(region);
    return region;
}

static ptr spanVmAllocate(size_t bytes)
{
    size_t prefix = __xrtHeapAlign(sizeof(span_vm_slot));
    uint32 pages = (uint32)((bytes + prefix + SPAN_VM_PAGE - 1u) / SPAN_VM_PAGE);
    if (!pages || pages > SPAN_VM_BUCKETS) return NULL;
    uint32 bucket = pages - 1u;
    __xrtSpinLock(&spanVmLock);
    span_vm_region* region = spanVmAvailable[bucket];
    if (region && !(region->committed & ~region->used) && region->next &&
        (region->next->committed & ~region->next->used)) region = region->next;
    if (!region) region = spanVmCreate(bucket);
    if (!region) {
        __xrtSpinUnlock(&spanVmLock);
        return NULL;
    }

    uint64 available = region->committed & ~region->used;
    uint32 index;
    if (available) {
        index = (uint32)__builtin_ctzll(available);
    } else {
        uint64 vacant = region->mask & ~region->committed;
        index = (uint32)__builtin_ctzll(vacant);
        uint64 upcoming = vacant >> index;
        uint32 count = 1;
        while (count < SPAN_VM_COMMIT_SLOTS && (upcoming & (UINT64_C(1) << count))) ++count;
        if (!VirtualAlloc(region->base + index * region->stride, count * region->stride, MEM_COMMIT, PAGE_READWRITE)) {
            __xrtSpinUnlock(&spanVmLock);
            return NULL;
        }
        region->committed |= spanVmMask(count) << index;
    }
    region->used |= UINT64_C(1) << index;
    if (region->used == region->mask) spanVmRemoveAvailable(region);
    __xrtSpinUnlock(&spanVmLock);

    span_vm_slot* slot = (span_vm_slot*)(region->base + index * region->stride);
    slot->owner = region;
    slot->index = index;
    __xrtMemStatsRecord(XRT_MEM_STATS_OP_BACKING_ALLOC, bytes);
    return (unsigned char*)slot + prefix;
}

/* The XRT trimmer serializes retirements. Allocation still uses spanVmLock. */
static void spanVmRetire(void* allocation, span_vm_region** dirty)
{
    size_t prefix = __xrtHeapAlign(sizeof(span_vm_slot));
    span_vm_slot* slot = (span_vm_slot*)((unsigned char*)allocation - prefix);
    span_vm_region* region = slot->owner;
    uint64 bit = UINT64_C(1) << slot->index;
    __xrtSpinLock(&spanVmLock);
    if (region->used == region->mask) spanVmAddAvailable(region);
    region->used &= ~bit;
    __xrtSpinUnlock(&spanVmLock);
    __xrtMemStatsRecord(XRT_MEM_STATS_OP_BACKING_FREE, 0);
    if (!region->dirty) {
        region->dirty = true;
        region->nextDirty = *dirty;
        *dirty = region;
    }
}

static void spanVmReturnIdle(span_vm_region* dirty)
{
    while (dirty) {
        span_vm_region* region = dirty;
        dirty = region->nextDirty;
        region->dirty = false;
        __xrtSpinLock(&spanVmLock);
        spanVmRemoveAvailable(region);
        uint64 idle = region->committed & ~region->used;
        bool empty = !region->used;
        __xrtSpinUnlock(&spanVmLock);

        /* Temporarily withholding this region excludes concurrent use of
         * the idle slots. Live slots stay mapped throughout. */
        if (empty && VirtualFree(region->base, 0, MEM_RELEASE)) {
            free(region);
            continue;
        }
        uint64 decommitted = 0;
        while (idle) {
            uint32 index = (uint32)__builtin_ctzll(idle);
            uint64 upcoming = idle >> index;
            uint32 count = 1;
            while (count < 64u && (upcoming & (UINT64_C(1) << count))) ++count;
            uint64 range = spanVmMask(count) << index;
            if (VirtualFree(region->base + index * region->stride, count * region->stride, MEM_DECOMMIT))
                decommitted |= range;
            idle &= ~range;
        }

        __xrtSpinLock(&spanVmLock);
        region->committed &= ~decommitted;
        if (region->used != region->mask) spanVmAddAvailable(region);
        __xrtSpinUnlock(&spanVmLock);
    }
}
