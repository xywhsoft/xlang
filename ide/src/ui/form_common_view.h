#ifndef XIDE_FORM_COMMON_VIEW_H
#define XIDE_FORM_COMMON_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uid_common.h"

typedef struct xide_form_common_view xide_form_common_view;
int xideFormCommonViewOpen(xide_form_common_view **,xide_app *,uid_document *,uid_id,const char *key,
                           const char *form_path,xui_widget focus,xui_widget cacheWidget);
int xideFormCommonViewIsOpen(const xide_form_common_view *);
void xideFormCommonViewDestroy(xide_form_common_view *);
#endif
