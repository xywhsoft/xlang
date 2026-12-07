#ifndef XIDE_FORM_CANVAS_VIEW_H
#define XIDE_FORM_CANVAS_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uid_canvas.h"

typedef struct xide_form_canvas_view xide_form_canvas_view;

int xideFormCanvasViewOpen(xide_form_canvas_view **owner, xide_app *app, uid_document *model, uid_id node,
                           const char *formPath, xui_widget focus, const uid_canvas_target *target);
int xideFormCanvasViewIsOpen(const xide_form_canvas_view *view);
void xideFormCanvasViewDestroy(xide_form_canvas_view *view);

#endif
