#ifndef XIDE_FORM_INPUT_VIEW_H
#define XIDE_FORM_INPUT_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

enum { XIDE_INPUT_TAGS, XIDE_INPUT_MENU, XIDE_INPUT_RANGE, XIDE_INPUT_TEXT, XIDE_INPUT_FIND,
       XIDE_INPUT_SELECTION, XIDE_INPUT_FORMS };
typedef struct xide_form_input_view xide_form_input_view;
int xideFormInputViewOpen(xide_form_input_view **owner,xide_app *app,uid_document *model,uid_id id,int kind,int part,xui_widget focus,int tagIndex);
int xideFormInputViewIsOpen(const xide_form_input_view *view);
void xideFormInputViewAfterLayout(xide_form_input_view *view);
void xideFormInputViewDestroy(xide_form_input_view *view);
#endif
