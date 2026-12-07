#ifndef XIDE_FORM_INPUT_DECORATION_VIEW_H
#define XIDE_FORM_INPUT_DECORATION_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_input_decoration_view xide_form_input_decoration_view;
int xideFormInputDecorationViewOpen(xide_form_input_decoration_view **owner,xide_app *app,uid_document *model,
                                     uid_id node,const char *formPath,xui_widget focus);
int xideFormInputDecorationViewIsOpen(const xide_form_input_decoration_view *view);
void xideFormInputDecorationViewDestroy(xide_form_input_decoration_view *view);
#endif
