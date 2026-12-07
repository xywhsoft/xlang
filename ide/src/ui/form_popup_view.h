#ifndef XIDE_FORM_POPUP_VIEW_H
#define XIDE_FORM_POPUP_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"
typedef struct xide_form_popup_view xide_form_popup_view;
int xideFormPopupViewOpen(xide_form_popup_view **owner, xide_app *app, uid_document *model, uid_id node, xui_widget focus,int index);
int xideFormPopupViewIsOpen(const xide_form_popup_view *view);
void xideFormPopupViewAfterLayout(xide_form_popup_view *view);
void xideFormPopupViewDestroy(xide_form_popup_view *view);
#endif
