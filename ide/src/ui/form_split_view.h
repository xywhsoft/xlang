#ifndef XIDE_FORM_SPLIT_VIEW_H
#define XIDE_FORM_SPLIT_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_split_view xide_form_split_view;
int xideFormSplitViewOpen(xide_form_split_view**, xide_app*, uid_document*, uid_id, xui_widget focus, int paneId);
int xideFormSplitViewIsOpen(const xide_form_split_view*);
void xideFormSplitViewDestroy(xide_form_split_view*);

#endif
