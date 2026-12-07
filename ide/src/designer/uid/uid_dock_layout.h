#ifndef UID_DOCK_LAYOUT_H
#define UID_DOCK_LAYOUT_H

#include "uid_dock_fields.h"
#include <xui.h>

#define UID_DOCK_LAYOUT_KEY "data.dockLayout"

int uidDockHasLayout(const uid_document *, uid_id);
int uidDockStateForWindows(const uid_document *, uid_id, const uid_dock_windows *, float zoom, xvalue **);
int uidDockStateForDraft(const uid_document *, uid_id, const uid_dock_windows *, float zoom, xvalue **);
int uidDockReadActiveFlags(const uid_document *, uid_id, uid_dock_windows *);
int uidDockSetDraftActive(const uid_document *, uid_id, uid_dock_windows *, int index, int active);
int uidDockImportLayout(uid_document *, uid_id, const char *json);
int uidDockCaptureLayout(uid_document *, uid_id, xui_widget, float zoom);
int uidDockReconcileWindows(const uid_document *, uid_id, const char *newWindows, char **layout, char **normalizedWindows);

#endif
