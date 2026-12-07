#ifndef XIDE_FORM_SCROLL_VIEWPORT_H
#define XIDE_FORM_SCROLL_VIEWPORT_H
#include "app/xide_app.h"
#include "designer/uid/uidesign_xui.h"

typedef struct xide_form_scroll_viewport xide_form_scroll_viewport;
int xideFormScrollViewportProperty(const char *type,const char *key);
int xideFormScrollViewportOpen(xide_form_scroll_viewport **,xide_app *,uid_document *,uid_id,
                              const uid_editor *,xui_widget focus);
int xideFormScrollViewportIsOpen(const xide_form_scroll_viewport *);
void xideFormScrollViewportDestroy(xide_form_scroll_viewport *);
#endif
