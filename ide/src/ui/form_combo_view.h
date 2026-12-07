#ifndef XIDE_FORM_COMBO_VIEW_H
#define XIDE_FORM_COMBO_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_combo_view xide_form_combo_view;
int xideFormComboViewOpen(xide_form_combo_view**,xide_app*,uid_document*,uid_id,xui_widget);
int xideFormComboViewIsOpen(const xide_form_combo_view*);
void xideFormComboViewDestroy(xide_form_combo_view*);

#endif
