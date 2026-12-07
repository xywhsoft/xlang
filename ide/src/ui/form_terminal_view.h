#ifndef XIDE_FORM_TERMINAL_VIEW_H
#define XIDE_FORM_TERMINAL_VIEW_H

#include "designer/uid/uid_terminal.h"
#include "app/xide_app.h"

enum { XIDE_TERMINAL_TEXT=UID_TERMINAL_PARTS, XIDE_TERMINAL_FORMS };
typedef struct xide_form_terminal_view xide_form_terminal_view;
int xideFormTerminalViewOpen(xide_form_terminal_view **owner,xide_app *app,uid_document *model,
                             uid_id id,int part,xui_widget focus);
int xideFormTerminalViewIsOpen(const xide_form_terminal_view *view);
void xideFormTerminalViewDestroy(xide_form_terminal_view *view);

#endif
