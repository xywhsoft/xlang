#ifndef XIDE_FORM_TEXT_VIEW_H
#define XIDE_FORM_TEXT_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_text_view xide_form_text_view;
typedef int (*xide_form_text_apply_proc)(const char *text,void *user);
int xideFormTextViewOpen(xide_form_text_view **,xide_app *,uid_document *,const uid_id *,int,
                         const uid_property_desc *,xui_widget);
int xideFormTextViewOpenDraft(xide_form_text_view **,xide_app *,const char *title,const char *text,
                              xui_widget focus,xide_form_text_apply_proc,void *user);
int xideFormTextViewIsOpen(const xide_form_text_view *);
void xideFormTextViewDestroy(xide_form_text_view *);
#endif
