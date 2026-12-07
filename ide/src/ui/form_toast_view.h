#ifndef XIDE_FORM_TOAST_VIEW_H
#define XIDE_FORM_TOAST_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"
typedef struct xide_form_toast_view xide_form_toast_view;
int xideFormToastViewOpen(xide_form_toast_view **owner,xide_app *app,uid_document *model,uid_id node,xui_widget focus,int row);
int xideFormToastViewIsOpen(const xide_form_toast_view *view);
void xideFormToastViewAfterLayout(xide_form_toast_view *view);
void xideFormToastViewDestroy(xide_form_toast_view *view);
#endif
