#ifndef XIDE_FORM_GRAPH_VIEW_H
#define XIDE_FORM_GRAPH_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uid_graph.h"

typedef struct xide_form_graph_view xide_form_graph_view;
int xideFormGraphViewOpen(xide_form_graph_view **owner,xide_app *app,uid_document *doc,uid_id node,int part,xui_widget focus,
                          const char *itemId,const char *itemOwner);
int xideFormGraphViewIsOpen(const xide_form_graph_view *view);
void xideFormGraphViewDestroy(xide_form_graph_view *view);

#endif
