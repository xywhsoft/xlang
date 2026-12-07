#ifndef XIDE_FORM_MARKDOWN_VIEW_H
#define XIDE_FORM_MARKDOWN_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uid_markdown.h"

typedef struct xide_form_markdown_view xide_form_markdown_view;
int xideFormMarkdownViewOpen(xide_form_markdown_view **owner,xide_app *app,uid_document *document,
                             uid_id node,int kind,xui_widget focus);
int xideFormMarkdownViewIsOpen(const xide_form_markdown_view *view);
void xideFormMarkdownViewDestroy(xide_form_markdown_view *view);

#endif
