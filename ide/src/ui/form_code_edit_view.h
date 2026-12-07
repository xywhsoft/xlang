#ifndef XIDE_FORM_CODE_EDIT_VIEW_H
#define XIDE_FORM_CODE_EDIT_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uid_code_edit.h"

typedef struct xide_form_code_edit_view xide_form_code_edit_view;
int xideFormCodeEditViewOpen(xide_form_code_edit_view **,xide_app *,uid_document *,uid_id,int,xui_widget);
int xideFormCodeEditViewIsOpen(const xide_form_code_edit_view *);
void xideFormCodeEditViewDestroy(xide_form_code_edit_view *);

#endif
