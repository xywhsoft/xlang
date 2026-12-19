#include "xs_reload.h"
#define XL_STATIC_EMBED
#include <xl.h>
#include <string.h>

/* ABI 1 is deliberately scalar. Code is trusted local input. The host owns
 * every context and retires it only when the last pinned connection leaves. */
typedef int (*XSInit)(int);
typedef int (*XSHandle)(int);
typedef struct Edition {
    XL_Context *context;
    XL_Module *module;
    XSHandle handle;
    bool active;
    size_t users;
    struct Edition *next;
} Edition;

typedef struct SessionLink {
    void *key;
    Edition *edition;
    struct SessionLink *next;
} SessionLink;

struct XLHostSlot {
    volatile int32 refs;
    xmutex *lock;
    Edition *current, *old;
    SessionLink *clients;
};

static void discard(Edition *item)
{
    if (item->active) xlDeactivateModule(item->context, item->module);
    if (item->module) xlDestroyModule(item->module);
    if (item->context) xlDestroyContext(item->context);
    xrtFree(item);
}

int xsSlotOpen(XLHostSlot **output)
{
    *output = NULL;
    XLHostSlot *slot = xrtCalloc(1, sizeof(*slot));
    if (!slot) return -1;
    slot->refs = 1;
    slot->lock = xrtMutexCreate();
    if (!slot->lock) { xrtFree(slot); return -1; }
    *output = slot;
    return 0;
}

size_t xsSlotCollect(XLHostSlot *slot)
{
    Edition *freeList = NULL;
    size_t waiting = 0;
    xrtMutexLock(slot->lock);
    Edition **link = &slot->old;
    while (*link) {
        Edition *item = *link;
        if (item->users) {
            link = &item->next;
            waiting++;
        } else {
            *link = item->next;
            item->next = freeList;
            freeList = item;
        }
    }
    xrtMutexUnlock(slot->lock);
    while (freeList) {
        Edition *next = freeList->next;
        discard(freeList);
        freeList = next;
    }
    return waiting;
}

void xsSlotDrop(XLHostSlot *slot)
{
    if (!slot || xrtRefRelease(&slot->refs)) return;
    while (slot->clients) {
        SessionLink *link = slot->clients;
        slot->clients = link->next;
        link->edition->users--;
        xrtFree(link);
    }
    xsSlotCollect(slot);
    if (slot->current) discard(slot->current);
    xrtMutexDestroy(slot->lock);
    xrtFree(slot);
}

static bool releaseSlot(void *ptr) { xsSlotDrop(ptr); return true; }
const XL6_ForeignViewDescriptorV1 xlHostSlotPolicy = {
    .size = sizeof(XL6_ForeignViewDescriptorV1), .abiTag = XL6_FOREIGN_VIEW_V1_TAG,
    .family = "xs.reload.slot", .watchAlignment = 1, .callAlignment = 1,
    .Destroy = releaseSlot, .flags = XL6_FOREIGN_VIEW_THREAD_NEUTRAL_LEAF
};

bool xsSlotPublish(XLHostSlot *slot, xstrview source, bool isC)
{
    if (!source.Size || source.Size > 1048576 || memchr(source.Data, 0, source.Size))
        return false;
    Edition *item = xrtCalloc(1, sizeof(*item));
    if (!item) return false;
    char *code = xrtStrDupN(source.Data, source.Size);
    XL_ContextOptions opts = xlDefaultContextOptions();
    item->context = xlCreateContext(&opts);
    if (code && item->context) {
        item->module = isC ? xlCompileCSourceStringToModule(item->context, code)
                            : xlCompileScriptStringToModule(item->context, code);
    }
    xrtFree(code);
    if (!item->module) { discard(item); return false; }
    XSInit init = (XSInit)xlModuleGetSymbol(item->module, "xs_init");
    item->handle = (XSHandle)xlModuleGetSymbol(item->module, "xs_handle");
    if (!init || !item->handle || !xlActivateModule(item->context, item->module, NULL)) {
        discard(item);
        return false;
    }
    item->active = true;
    if (init(1) != 1) { discard(item); return false; }

    xrtMutexLock(slot->lock);
    if (slot->current) {
        slot->current->next = slot->old;
        slot->old = slot->current;
    }
    slot->current = item;
    xrtMutexUnlock(slot->lock);
    xsSlotCollect(slot);
    return true;
}

static void opened(xhttpserver *server, xhttpconn *conn, ptr data)
{
    XLHostSlot *slot = data;
    SessionLink *link = xrtMalloc(sizeof(*link));
    if (!link) { xrtHttpConnAbort(conn); return; }
    xrtMutexLock(slot->lock);
    link->key = conn;
    link->edition = slot->current;
    link->edition->users++;
    link->next = slot->clients;
    slot->clients = link;
    xrtMutexUnlock(slot->lock);
}

static void unlinkSession(XLHostSlot *slot, void *conn)
{
    xrtMutexLock(slot->lock);
    SessionLink **cursor = &slot->clients;
    while (*cursor && (*cursor)->key != conn) cursor = &(*cursor)->next;
    SessionLink *link = *cursor;
    if (link) {
        *cursor = link->next;
        link->edition->users--;
    }
    xrtMutexUnlock(slot->lock);
    if (link) xrtFree(link);
}

static void closed(xhttpserver *server, xhttpconn *conn, xnetresult result, const xerror *error, ptr data)
{
    unlinkSession(data, conn);
}

static void stopped(xhttpserver *server, ptr data) { xsSlotDrop(data); }

int xsSlotStart(XLHostSlot *slot, xhttpserverrouter *router, xvalue *engine, xvalue *address,
                const XL6HttpServiceConfig *config, xhttpserver **output)
{
    *output = NULL;
    xrtMutexLock(slot->lock);
    bool ready = slot->current && xrtRefRetain(&slot->refs) > 0;
    xrtMutexUnlock(slot->lock);
    if (!ready) return -1;
    xhttpserverevents events = {0};
    events.Open = opened;
    events.Close = closed;
    events.Shutdown = stopped;
    events.Data = slot;
    return xl6HttpRouterObserve(router, engine, address, config, &events, output);
}

static int invoke(XLHostSlot *slot, void *conn, int value)
{
    int result = -1;
    xrtMutexLock(slot->lock);
    for (SessionLink *item = slot->clients; item; item = item->next) {
        if (item->key == conn) {
            /* Scalar plugins are synchronous. Serialize entry into each context. */
            result = item->edition->handle(value);
            break;
        }
    }
    xrtMutexUnlock(slot->lock);
    return result;
}

int xsSlotCall(XLHostSlot *slot, xhttpconn *conn, int value)
{
    return invoke(slot, conn, value);
}

/* Upgrade removes the HTTP protocol without a regular Close event. Transfer
 * the existing connection pin to the WebSocket and release it on WS close. */
bool xsSlotUpgrade(XLHostSlot *slot, xhttpconn *conn, xwsconn *ws)
{
    bool found = false;
    xrtMutexLock(slot->lock);
    for (SessionLink *link = slot->clients; link; link = link->next) {
        if (link->key == conn) {
            link->key = ws;
            found = true;
            break;
        }
    }
    xrtMutexUnlock(slot->lock);
    return found;
}

int xsSlotWsCall(XLHostSlot *slot, xwsconn *ws, int value)
{
    return invoke(slot, ws, value);
}

void xsSlotWsClose(XLHostSlot *slot, xwsconn *ws)
{
    unlinkSession(slot, ws);
}
