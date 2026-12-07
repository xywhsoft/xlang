#ifndef XIDE_FORM_PROPERTY_GRID_VIEW_H
#define XIDE_FORM_PROPERTY_GRID_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_property_grid_view xide_form_property_grid_view;
int xideFormPropertyGridViewOpen(xide_form_property_grid_view **,xide_app *,uid_document *,uid_id,const char *,xui_widget,int);
int xideFormPropertyGridViewIsOpen(const xide_form_property_grid_view *);
void xideFormPropertyGridViewDestroy(xide_form_property_grid_view *);

#endif
