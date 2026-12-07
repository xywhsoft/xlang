#ifndef XIDE_FORM_BATCH_VIEW_H
#define XIDE_FORM_BATCH_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign_xui.h"

typedef struct xide_form_batch_view xide_form_batch_view;
int xideFormBatchViewOpen(xide_form_batch_view **,xide_app *,const uid_context *,uid_document *,
                          uid_editor *,const uid_id *,int,const uid_property_desc *,xui_widget focus);
int xideFormBatchViewIsOpen(const xide_form_batch_view *);
void xideFormBatchViewDestroy(xide_form_batch_view *);
#endif
