#ifndef XIDE_FORM_FILE_DIALOG_VIEW_H
#define XIDE_FORM_FILE_DIALOG_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"
typedef struct xide_form_file_dialog_view xide_form_file_dialog_view;

int xideFormFileDialogViewOpen(xide_form_file_dialog_view **owner,xide_app *app,uid_document *model,
    uid_id node,int part,int index,const char *formPath,xui_widget focus);
int xideFormFileDialogViewIsOpen(const xide_form_file_dialog_view *view);
void xideFormFileDialogViewAfterLayout(xide_form_file_dialog_view *view);
void xideFormFileDialogViewDestroy(xide_form_file_dialog_view *view);

#endif
