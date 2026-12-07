#ifndef XIDE_FORM_DATE_PICKER_VIEW_H
#define XIDE_FORM_DATE_PICKER_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_date_picker_view xide_form_date_picker_view;
int xideFormDatePickerViewOpen(xide_form_date_picker_view **owner,xide_app *app,uid_document *document,uid_id id,xui_widget focus);
int xideFormDatePickerViewIsOpen(const xide_form_date_picker_view *view);
void xideFormDatePickerViewDestroy(xide_form_date_picker_view *view);
#endif
