#ifndef XIDE_FORM_MENU_VIEW_H
#define XIDE_FORM_MENU_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"
typedef struct xide_form_menu_view xide_form_menu_view;
int xideFormMenuViewOpen(xide_form_menu_view **owner, xide_app *app, uid_document *model,
                         uid_id node, int kind, int part, const char *path, xui_widget focus, int item);
int xideFormMenuViewIsOpen(const xide_form_menu_view *view);
void xideFormMenuViewDestroy(xide_form_menu_view *view);
#endif
