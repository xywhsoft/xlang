#include "connect_reference.h"

#include <stdlib.h>

typedef struct WsClientBench {
    volatile int32 References;
    xevent Ready;
    xhttpcall* Call;
    xwsconn* Connection;
    xhttpresponse* Response;
    xnetresult Result;
} WsClientBench;

static void release(WsClientBench* pending)
{
    if (xrtRefRelease(&pending->References) != 0) return;
    if (pending->Connection) (void)xrtWsConnAbort(pending->Connection);
    xrtWsConnDestroy(pending->Connection);
    xrtHttpResponseDestroy(pending->Response);
    xrtHttpCallDestroy(pending->Call);
    (void)xrtEventUnit(&pending->Ready);
    xrtFree(pending);
}

void xwsClientBenchHeap(WsClientHeap* output)
{
    xmemdebugsnapshot heap;
    xrtMemDebugSnapshot(&heap);
    *output = (WsClientHeap){heap.AllocCount, heap.ReallocCount};
}

static void complete(xhttpcall* call, xnetresult result, xwsconn* connection, xhttpresponse* response,
    const xerror* error, void* data)
{
    (void)call;
    (void)error;
    WsClientBench* pending = data;
    pending->Connection = connection;
    pending->Response = response;
    pending->Result = result;
    (void)xrtEventSet(&pending->Ready);
    release(pending);
}

void* xwsClientBenchOpen(xhttpclient* client, xstrview url, xstrview protocols)
{
    WsClientBench* pending = xrtCalloc(1, sizeof(*pending));
    if (!pending) return NULL;
    if (!xrtEventInit(&pending->Ready, true, false)) {
        xrtFree(pending);
        return NULL;
    }
    xwsclientconfig config;
    xrtWsClientConfigInit(&config);
    config.Protocols = protocols;
    pending->References = 2;
    pending->Call = xrtWsConnect(client, url, &config, NULL, NULL, complete, pending);
    if (pending->Call) return pending;

    (void)xrtEventUnit(&pending->Ready);
    xrtFree(pending);
    return NULL;
}

uint16 xwsClientBenchStatus(void* raw)
{
    WsClientBench* pending = raw;
    if (xrtEventWaitFor(&pending->Ready, 5000) != XWAIT_OK || pending->Result != XNET_RESULT_OK ||
        !pending->Connection || !pending->Response) return 0;
    return xrtHttpResponseStatus(pending->Response);
}

void xwsClientBenchDrop(void* raw)
{
    WsClientBench* pending = raw;
    if (!pending) return;
    if (xrtEventWaitFor(&pending->Ready, 0) != XWAIT_OK) {
        (void)xrtHttpCallCancel(pending->Call);
        /* The isolated benchmark may terminate if native completion cannot retire. */
        if (xrtEventWaitFor(&pending->Ready, 5000) != XWAIT_OK) abort();
    }
    if (pending->Connection) (void)xrtWsConnAbort(pending->Connection);
    xrtWsConnDestroy(pending->Connection);
    pending->Connection = NULL;
    xrtHttpResponseDestroy(pending->Response);
    pending->Response = NULL;
    release(pending);
}
