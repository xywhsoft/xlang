#ifndef XIDE_FORM_WINDOW_VIEW_H
#define XIDE_FORM_WINDOW_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_window_view xide_form_window_view;
enum { XIDE_FORM_WINDOW_EDGES, XIDE_FORM_WINDOW_ICON, XIDE_FORM_QR_ICON, XIDE_FORM_PROGRESS_TRACK,
       XIDE_FORM_PROGRESS_FILL, XIDE_FORM_QR_VALUE, XIDE_FORM_IMAGE, XIDE_FORM_MSGTIP_ICON, XIDE_FORM_MSGBOX_ICON,
       XIDE_FORM_BREADCRUMB_ICON, XIDE_FORM_INDICATOR, XIDE_FORM_TOGGLE_INDICATOR,
       XIDE_FORM_JOYSTICK_BASE, XIDE_FORM_JOYSTICK_BASE_ACTIVE, XIDE_FORM_JOYSTICK_KNOB,
       XIDE_FORM_JOYSTICK_KNOB_ACTIVE, XIDE_FORM_JOYSTICK_RIPPLE,
       XIDE_FORM_BUTTON_ICON, XIDE_FORM_BUTTON_BADGE, XIDE_FORM_BUTTON_PATCHES, XIDE_FORM_CHECKBOX_INDICATOR,
       XIDE_FORM_PANEL_ICON, XIDE_FORM_ARTWORK_COUNT };
int xideFormWindowViewOpen(xide_form_window_view**, xide_app*, uid_document*, uid_id, int kind,
                           const char* formPath, xui_widget focus);
int xideFormWindowViewIsOpen(const xide_form_window_view*);
void xideFormWindowViewDestroy(xide_form_window_view*);
int xideFormArtworkPixel(xui_proxy proxy,xui_widget image,xui_surface texture,int worldX,int worldY,
                         int insideOnly,int *x,int *y);

#endif
