#ifndef XIDE_FORM_CHART_VIEW_H
#define XIDE_FORM_CHART_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_chart_view xide_form_chart_view;
enum { XIDE_CHART_SERIES, XIDE_CHART_POINTS, XIDE_CHART_VIEWPORT, XIDE_CHART_BRUSH, XIDE_CHART_FORMS };

int xideFormChartViewOpen(xide_form_chart_view **owner, xide_app *app, uid_document *model, uid_id node,
                         int mode, xui_widget focus, const xui_chart_hit_t *target);
int xideFormChartViewIsOpen(const xide_form_chart_view *view);
void xideFormChartViewDestroy(xide_form_chart_view *view);

#endif
