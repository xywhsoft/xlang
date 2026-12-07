#ifndef XIDE_FORM_DOCK_VIEW_H
#define XIDE_FORM_DOCK_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_dock_view xide_form_dock_view;
typedef struct xide_form_dock_window_view xide_form_dock_window_view;
enum { XIDE_DOCK_REGIONS, XIDE_DOCK_MENU_TITLES, XIDE_DOCK_TOOLTIPS, XIDE_DOCK_FORM_COUNT };
int xideFormDockSettingsOpen(xide_form_dock_view**, xide_app*, uid_document*, uid_id, int kind, xui_widget focus);
int xideFormDockSettingsIsOpen(const xide_form_dock_view*);
void xideFormDockSettingsDestroy(xide_form_dock_view*);
int xideFormDockWindowOpen(xide_form_dock_window_view**, xide_app*, uid_dock_windows*, int index,
                          const uid_document*, uid_id, xui_widget focus);
void xideFormDockWindowDestroy(xide_form_dock_window_view*);

#endif
