#ifndef UIDESIGN_XUI_H
#define UIDESIGN_XUI_H
#include "uidesign.h"
#include "xui.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct uid_editor uid_editor;
typedef struct uid_clipboard uid_clipboard;
typedef struct uid_preview uid_preview;
int uidXuiDockAddWindows(xui_widget, xui_font, const uid_document *, uid_id,
                        const uid_dock_windows *, float zoom, int draft);
int uidXuiSetTableColumns(xui_widget, const uid_document *, uid_id,
                          const uid_table_columns *, int grid, float zoom);
typedef struct uid_runtime_event {
    uid_id node;
    const char *name, *event_id, *handler;
    uid_value value;
    xui_widget sender;
    uid_value additional_values[UID_MAX_EVENT_ARGS - 1];
    int value_count;
} uid_runtime_event;
/* The runtime API is also used by generated code; it contains no designer. */
typedef struct uid_runtime_host {
    size_t size;
    void *user;
    void (*dispatch)(const uid_runtime_event *, void *user);
    xui_font (*font)(float size, void *user);
    char *(*asset_path)(const char *source, void *user); /* Caller frees the resolved path. */
} uid_runtime_host;
xui_font uidXuiResolveAuthoredFont(xui_context, const uid_document *, uid_id, float zoom,
                                 const uid_runtime_host *, xui_font fallback, xui_font *owned);
typedef void (*uid_emit_event_proc)(const char *event_id, uid_value, void *emitter);
typedef struct uid_xui_adapter {
    size_t size;
    const char *type;
    int (*create)(xui_context, xui_font, const uid_document *, uid_id, xui_widget *, void *);
    int (*apply)(xui_widget, const uid_document *, uid_id, float zoom, void *);
    xui_widget (*child_host)(xui_widget, const char *slot, void *);
    void *user;
    /* A custom adapter has no C export unless it explicitly opts into one of
       the documented built-in runtime contracts. Otherwise export fails. */
    const char *c_runtime_type;
    /* Optional custom runtime wiring. Store emitter only until widget destroy.
       No business code is executed on the design surface. */
    int (*bind_events)(xui_widget, uid_emit_event_proc, void *emitter, void *user);
} uid_xui_adapter;
int uidXuiRegisterAdapter(uid_context *, const uid_xui_adapter *);
int uidXuiRegisterBuiltins(uid_context *);
int uidXuiSetTreeItems(xui_widget widget, const uid_tree_items *items);
void uidXuiReadSplitSizes(xui_widget, uid_split_panes *, int divider, float scale);
typedef struct uid_editor_desc {
    size_t size;
    uint32_t version;
    xui_context xui;
    xui_widget parent;
    xui_font font;
    float font_size;
    void *user;
    void (*invalidate)(void *);
    /* Called outside a document transaction. Must return an idempotent,
       compatible handler identifier; empty output cancels without binding. */
    int (*ensure_handler)(uid_document *, uid_id, const uid_event_desc *, const char *existing,
                          char *out, size_t capacity, void *);
    void (*show_code)(const char *handler, void *);
    int (*validate_handler)(const uid_event_desc *, const char *handler, void *);
    void (*status)(const char *, void *);
    xui_font (*resolve_font)(float, void *);
    /* Coalesced view-only notification on uidEditorUpdate, never dirty/undo. */
    void (*selection_changed)(uid_editor *, const uid_id *, int count, void *);
    /* Optional picker for UID_CUSTOM_EDITOR and expanded plain-text properties.
       A zero-kind output cancels. String output must remain valid until the
       API returns; it is immediately copied into the model. */
    int (*edit_property)(uid_document *, const uid_id *, int count, const uid_property_desc *,
                         xui_rect_t anchor, uid_value *out, void *);
    int separate_panels;
    char *(*asset_path)(const char *source, void *user);
} uid_editor_desc;
enum uid_editor_command {
    UID_EDIT_UNDO, UID_EDIT_REDO, UID_EDIT_ALIGN_LEFT, UID_EDIT_ALIGN_TOP,
    UID_EDIT_ZOOM_IN, UID_EDIT_ZOOM_OUT, UID_EDIT_SNAP,
    UID_EDIT_ALIGN_CENTER, UID_EDIT_ALIGN_RIGHT, UID_EDIT_ALIGN_MIDDLE, UID_EDIT_ALIGN_BOTTOM,
    UID_EDIT_DISTRIBUTE_H, UID_EDIT_DISTRIBUTE_V, UID_EDIT_BRING_FORWARD, UID_EDIT_SEND_BACKWARD
};
int uidEditorCreate(uid_context *, uid_document *, const uid_editor_desc *, uid_editor **out);
/* The host owns the shared slot and clears it with uidClipboardDestroy after closing its editors. */
void uidEditorSetClipboard(uid_editor *, uid_clipboard **shared, const char *(*source_path)(void *),
                          int (*prepare_paste)(uid_document *, const char *, int *keep_bindings, void *));
void uidClipboardDestroy(uid_clipboard *);
void uidEditorDestroy(uid_editor *);
int uidEditorUpdate(uid_editor *); /* host calls before its ONE XUI layout/render */
/* Reveal a control selected from the outline once its preview has been arranged. */
void uidEditorAfterLayout(uid_editor *);
/* Reapply authored stacking after the host has laid out its dock windows. */
int uidEditorRestoreStacking(uid_editor *);
int uidEditorFlushPendingEdits(uid_editor *);
xui_widget uidEditorRoot(const uid_editor *);
xui_widget uidEditorCanvas(const uid_editor *);
xui_widget uidEditorPropertyGrid(const uid_editor *);
xui_widget uidEditorTree(const uid_editor *);
xui_widget uidEditorToolbox(const uid_editor *);
xui_widget uidEditorInspector(const uid_editor *);
xui_widget uidEditorScrollView(const uid_editor *);
int uidEditorCommandEnabled(const uid_editor *, int command);
int uidEditorCommandChecked(const uid_editor *, int command);
int uidEditorRunCommand(uid_editor *, int command);
xui_widget uidEditorNodeWidget(const uid_editor *, uid_id);
/* The caller owns the preview and destroys it before destroying its parent. */
int uidEditorCreateBranchPreview(const uid_editor *, uid_id, xui_widget parent, uid_preview **out);
xui_widget uidEditorNodeCacheWidget(const uid_editor *, uid_id);
int uidEditorSelect(uid_editor *, uid_id, int extend);
int uidEditorSelection(const uid_editor *, uid_id *out, int capacity);
int uidEditorSetTool(uid_editor *, const char *type); /* NULL = pointer */
int uidEditorEditDefaultEvent(uid_editor *, uid_id);
int uidEditorShowEvents(uid_editor *, int events);
int uidEditorSetZoom(uid_editor *, float zoom);
float uidEditorZoom(const uid_editor *);
void uidEditorFormatStatus(const uid_editor *, char *text, size_t capacity);
int uidEditorAlign(uid_editor *, int vertical); /* left/top; one transaction */
int uidEditorSetSelectionProperty(uid_editor *, const char *, uid_value);
int uidEditorEditProperty(uid_editor *, const char *property);
/* Stable pane id while edit_property is opening from a canvas pane label. */
int uidEditorSplitPaneHint(const uid_editor *);
int uidEditorSectionHint(const uid_editor *, int kind);
/* Stable column id while edit_property is opening from a canvas table header. */
int uidEditorTableColumnHint(const uid_editor *);
int uidEditorTableCellHint(const uid_editor *, int *columnId); /* Row index, or -1. */
const char *uidEditorGraphItemHint(const uid_editor *, const char **owner); /* Borrowed during the property callback. */
const xui_chart_hit_t *uidEditorChartHint(const uid_editor *); /* Borrowed during the property callback. */
struct uid_timeline_target;
const struct uid_timeline_target *uidEditorTimelineHint(const uid_editor *); /* Borrowed during the property callback. */
int uidEditorInventorySlotHint(const uid_editor *); /* Slot index, or -1. */
int uidEditorBarItemHint(const uid_editor *); /* Item index, or -1. */
int uidEditorBreadcrumbItemHint(const uid_editor *); /* Path row index, or -1. */
int uidEditorTagHint(const uid_editor *); /* Authored row index, or -1. */
int uidEditorMsgBoxHint(const uid_editor *); /* Native button index or UID_MSGBOX_HIT_*. */
int uidEditorFileDialogHint(const uid_editor *); /* Authored row or caption index, or -1. */
int uidEditorPropertyGridHint(const uid_editor *); /* Authored property index, or -1. */
int uidEditorLayoutTrackHint(const uid_editor *); /* Row or column index, or -1. */
int uidEditorToastHint(const uid_editor *); /* Authored queue index, or -1. */
int uidEditorPopupLabelHint(const uid_editor *); /* Authored label index, or -1. */
int uidEditorStepHint(const uid_editor *); /* Authored step index, or -1. */
typedef struct uid_canvas_target uid_canvas_target;
const uid_canvas_target *uidEditorCanvasHint(const uid_editor *);
struct uid_message_target;
const struct uid_message_target *uidEditorMessageHint(const uid_editor *); /* Borrowed during the property callback. */
/* Canvas member hints are valid during the host property editor callback. */
int uidEditorListRowHint(const uid_editor *); /* -1 when opened from the inspector */
int uidEditorTreeNodeHint(const uid_editor *); /* Stable node ID, or -1. */
int uidEditorMenuItemHint(const uid_editor *); /* Stable menu row ID, or zero. */
int uidEditorDockWindowHint(const uid_editor *); /* stable window ID, or 0 */
int uidPreviewCreate(uid_context *, const uid_snapshot *, xui_context, xui_widget parent, xui_font,
                     const uid_runtime_host *, uid_preview **out);
void uidPreviewDestroy(uid_preview *);
xui_widget uidPreviewRoot(const uid_preview *);
xui_widget uidPreviewNodeWidget(const uid_preview *, uid_id);
#ifdef __cplusplus
}
#endif
#endif
