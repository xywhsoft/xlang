#ifndef XIDE_FORM_TIMELINE_VIEW_H
#define XIDE_FORM_TIMELINE_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_timeline_view xide_form_timeline_view;
struct uid_timeline_target;
int xideFormTimelineViewOpen(xide_form_timeline_view **,xide_app *,uid_document *,uid_id,int,xui_widget,
                              const struct uid_timeline_target *);
int xideFormTimelineViewIsOpen(const xide_form_timeline_view *);
void xideFormTimelineViewDestroy(xide_form_timeline_view *);

#endif
