#ifndef XS_RELOAD_H
#define XS_RELOAD_H
#include "xlang_http_service.h"
#include "xlang_xws_connection.h"

typedef struct XLHostSlot XLHostSlot;
extern const XL6_ForeignViewDescriptorV1 xlHostSlotPolicy;
int xsSlotOpen(XLHostSlot**);
void xsSlotDrop(XLHostSlot*);
bool xsSlotPublish(XLHostSlot*, xstrview, bool);
size_t xsSlotCollect(XLHostSlot*);
int xsSlotStart(XLHostSlot*, xhttpserverrouter*, xvalue*, xvalue*, const XL6HttpServiceConfig*, xhttpserver**);
int xsSlotCall(XLHostSlot*, xhttpconn*, int);
bool xsSlotUpgrade(XLHostSlot*, xhttpconn*, xwsconn*);
int xsSlotWsCall(XLHostSlot*, xwsconn*, int);
void xsSlotWsClose(XLHostSlot*, xwsconn*);
#endif
