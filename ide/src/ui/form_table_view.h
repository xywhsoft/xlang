#ifndef XIDE_FORM_TABLE_VIEW_H
#define XIDE_FORM_TABLE_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_table_view xide_form_table_view;
typedef struct xide_form_table_editor xide_form_table_editor;
int xideFormTableEditorOpen(xide_form_table_editor**, xide_app*, uid_context*, uid_document*,
                            uid_id, const char* property, const char* formPath, xui_widget, int columnId, int row);
int xideFormTableEditorIsOpen(const xide_form_table_editor*);
void xideFormTableEditorDestroy(xide_form_table_editor*);
int xideFormDockViewOpen(xide_form_table_view**, xide_app*, uid_document*, uid_id, xui_widget, int windowId);
int xideFormTableViewIsOpen(const xide_form_table_view*);
void xideFormTableViewDestroy(xide_form_table_view*);

typedef struct xide_form_table_style_view xide_form_table_style_view;
int xideFormTableStyleViewOpen(xide_form_table_style_view**, xide_app*, uid_document*, uid_id, xui_widget,
                               int cells, int row, int columnId);
int xideFormTableStyleViewIsOpen(const xide_form_table_style_view*);
void xideFormTableStyleViewDestroy(xide_form_table_style_view*);

typedef struct xide_form_table_selection_view xide_form_table_selection_view;
int xideFormTableSelectionViewOpen(xide_form_table_selection_view**,xide_app*,uid_context*,
                                   uid_document*,uid_id,xui_widget);
int xideFormTableSelectionViewIsOpen(const xide_form_table_selection_view*);
void xideFormTableSelectionViewDestroy(xide_form_table_selection_view*);

#endif
