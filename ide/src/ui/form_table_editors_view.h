#ifndef XIDE_FORM_TABLE_EDITORS_VIEW_H
#define XIDE_FORM_TABLE_EDITORS_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"
#include "designer/uid/uid_table_edit.h"

typedef struct xide_form_table_editors_view xide_form_table_editors_view;
int xideFormTableEditorsViewOpen(xide_form_table_editors_view**, xide_app*, uid_document*, uid_id, xui_widget,
                                int row, int columnId);
int xideFormTableEditorsViewIsOpen(const xide_form_table_editors_view*);
void xideFormTableEditorsViewDestroy(xide_form_table_editors_view*);

int xideFormPropertyValueEditorOpen(xide_form_table_editors_view **,xide_app *,uid_table_editor_rule *,
                                    int type,xui_widget focus,void (*applied)(void *),void *user);

#endif
