#ifndef XIDE_FORM_MESSAGE_VIEW_H
#define XIDE_FORM_MESSAGE_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uid_message.h"

typedef struct xide_form_message_view xide_form_message_view;
int xideFormMessageViewOpen(xide_form_message_view **,xide_app *,uid_document *,uid_id,int,const char *,xui_widget,
                           const uid_message_target *);
int xideFormMessageViewIsOpen(const xide_form_message_view *);
void xideFormMessageViewAfterLayout(xide_form_message_view *);
void xideFormMessageViewDestroy(xide_form_message_view *);

#endif
