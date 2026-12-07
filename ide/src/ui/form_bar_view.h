#ifndef XIDE_FORM_BAR_VIEW_H
#define XIDE_FORM_BAR_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_bar_view xide_form_bar_view;

int xideFormBarViewOpen(xide_form_bar_view **owner, xide_app *app, uid_document *model, uid_id node,
                       int kind, const char *formPath, xui_widget focus, int item);
int xideFormBarViewIsOpen(const xide_form_bar_view *view);
void xideFormBarViewDestroy(xide_form_bar_view *view);

#endif
