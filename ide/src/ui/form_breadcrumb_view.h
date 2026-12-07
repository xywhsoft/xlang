#ifndef XIDE_FORM_BREADCRUMB_VIEW_H
#define XIDE_FORM_BREADCRUMB_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_breadcrumb_view xide_form_breadcrumb_view;
int xideFormBreadcrumbViewOpen(xide_form_breadcrumb_view **owner,xide_app *app,uid_document *document,uid_id id,
                              xui_widget focus,xui_widget canvas,int index);
int xideFormBreadcrumbViewIsOpen(const xide_form_breadcrumb_view *view);
void xideFormBreadcrumbViewAfterLayout(xide_form_breadcrumb_view *view);
void xideFormBreadcrumbViewDestroy(xide_form_breadcrumb_view *view);
#endif
