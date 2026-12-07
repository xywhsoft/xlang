#ifndef XIDE_FORM_MSGBOX_VIEW_H
#define XIDE_FORM_MSGBOX_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_msgbox_view xide_form_msgbox_view;
int xideFormMsgBoxViewOpen(xide_form_msgbox_view **owner,xide_app *app,uid_document *model,
                          uid_id node,int requested,int target,const char *formPath,xui_widget focus);
int xideFormMsgBoxViewIsOpen(const xide_form_msgbox_view *view);
void xideFormMsgBoxViewAfterLayout(xide_form_msgbox_view *view);
void xideFormMsgBoxViewDestroy(xide_form_msgbox_view *view);
#endif
