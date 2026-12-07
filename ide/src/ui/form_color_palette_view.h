#ifndef XIDE_FORM_COLOR_PALETTE_VIEW_H
#define XIDE_FORM_COLOR_PALETTE_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_color_palette_view xide_form_color_palette_view;
int xideFormColorPaletteViewOpen(xide_form_color_palette_view **owner,xide_app *app,uid_document *document,uid_id id,xui_widget focus);
int xideFormColorPaletteViewIsOpen(const xide_form_color_palette_view *view);
void xideFormColorPaletteViewDestroy(xide_form_color_palette_view *view);
#endif
