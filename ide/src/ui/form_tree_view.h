#ifndef XIDE_FORM_TREE_VIEW_H
#define XIDE_FORM_TREE_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_tree_view xide_form_tree_view;
int xideFormTreeViewOpen(xide_form_tree_view**, xide_app*, uid_document*, uid_id, xui_widget, int initialMember);
int xideFormCascaderViewOpen(xide_form_tree_view**, xide_app*, uid_document*, uid_id, xui_widget);
int xideFormTreeViewIsOpen(const xide_form_tree_view*);
void xideFormTreeViewDestroy(xide_form_tree_view*);

#endif
