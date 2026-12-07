#ifndef XIDE_FORM_LIST_VIEW_H
#define XIDE_FORM_LIST_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_list_view xide_form_list_view;
int xideFormListViewOpen(xide_form_list_view**, xide_app*, uid_document*, uid_id, xui_widget, int row);
int xideFormStepsViewOpen(xide_form_list_view**, xide_app*, uid_document*, uid_id, xui_widget, int row);
int xideFormRadioOptionsOpen(xide_form_list_view**,xide_app*,uid_document*,uid_id,xui_widget);
int xideFormListViewIsOpen(const xide_form_list_view*);
void xideFormListViewDestroy(xide_form_list_view*);

#endif
