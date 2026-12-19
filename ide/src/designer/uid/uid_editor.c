#include "uid_selection.h"
#include "uid_message.h"
#include "uid_msgbox.h"
#include "uid_popup.h"
#include "uid_display_fields.h"
#include "uid_canvas.h"
#include "uid_chart.h"
#include "uid_timeline.h"
#include "uid_property_grid.h"
#include "uid_terminal.h"
#include "uid_markdown.h"
#include "uid_code_edit.h"
#include "uid_game.h"
#include "uid_graph.h"
#include "uid_layout.h"
#include "uid_common.h"
#include "uid_xui_internal.h"
#include "uid_bar.h"
#include "uid_menu.h"
#include "uid_dock_layout.h"
#include "uid_input_fields.h"
#include "uid_navigation.h"
#include "uid_cascader.h"
#include "uid_combo.h"
#include "uid_picker.h"
#include "uid_table_edit_xui.h"
#include "uid_table_fields.h"
#include "uid_toolbox_icons.h"
#include <ctype.h>

typedef struct ui_action {
    struct uid_editor *editor;
    int command;
    const char *type;
    xui_widget widget;
} ui_action;
enum {
    SPACING_LEFT, SPACING_TOP, SPACING_RIGHT, SPACING_BOTTOM, SPACING_GAP,
    SPACING_MARGIN_LEFT, SPACING_MARGIN_TOP, SPACING_MARGIN_RIGHT, SPACING_MARGIN_BOTTOM
};
static const struct {
    const char *key, *label;
} spacing_properties[]={
    {"layout.paddingLeft","左内边距"}, {"layout.paddingTop","上内边距"},
    {"layout.paddingRight","右内边距"}, {"layout.paddingBottom","下内边距"},
    {"layout.gap","子控件间距"},
    {"layout.marginLeft","左外边距"}, {"layout.marginTop","上外边距"},
    {"layout.marginRight","右外边距"}, {"layout.marginBottom","下外边距"},
};
static int padding_side(const char *key) {
    for (int side=SPACING_LEFT;side<=SPACING_BOTTOM;++side)
        if (!strcmp(key,spacing_properties[side].key)) return side;
    return -1;
}
static int margin_side(const char *key) {
    for (int metric=SPACING_MARGIN_LEFT;metric<=SPACING_MARGIN_BOTTOM;++metric)
        if (!strcmp(key,spacing_properties[metric].key)) return metric-SPACING_MARGIN_LEFT;
    return -1;
}
typedef struct spacing_guide {
    xui_rect_t rect;
    int metric, vertical;
    xui_rect_t band;
} spacing_guide;
typedef struct spacing_drag {
    xui_widget host;
    uid_layout_hosts hosts;
    uid_id node;
    uint64_t revision, pointer_id;
    int pointer_type, metric, vertical;
    float zoom;
    double initial, value, minimum, maximum;
} spacing_drag;
typedef struct table_layout_tracks {
    xui_widget host;
    xui_rect_t bounds;
    xui_rect_t *rects;
    int rows, columns;
} table_layout_tracks;
typedef struct table_track_guide {
    xui_rect_t line, handle;
    int column, index;
    float extent;
} table_track_guide;
typedef struct table_track_drag {
    uid_layout_hosts hosts;
    uid_layout_axis axis;
    uid_layout_track track;
    xui_table_track_t native;
    table_track_guide guide;
    uid_id node;
    uint64_t revision, pointer_id;
    int pointer_type, count, item, changed;
    float zoom;
    double initial, size;
} table_track_drag;
typedef struct layout_placement {
    int kind, row, column, row_span, column_span, dock, after;
    uid_id sibling;
    xui_rect_t guide;
} layout_placement;
enum { LAYOUT_CHILD_MOVE, LAYOUT_CHILD_SPAN, LAYOUT_CHILD_DOCK_SIZE, LAYOUT_CHILD_WIDTH, LAYOUT_CHILD_HEIGHT };
typedef struct layout_child_drag {
    xui_widget host;
    uid_id node, drop_parent;
    uint64_t revision, pointer_id;
    int pointer_type, kind, span;
    int start_row, start_column, start_row_span, start_column_span;
    int row, column, row_span, column_span;
    int start_dock, dock_size;
    const char *dock_size_property;
    int size_axis;
    double size_value, size_minimum, size_maximum;
    xui_vec2_t initial_preferred;
    float zoom;
    xui_rect_t original, guide;
    table_layout_tracks tracks;
    layout_placement placement;
    char slot[UID_ID_CAPACITY];
} layout_child_drag;
typedef struct tab_order_edit {
    uid_id nodes[UID_MAX_NODES], initial[UID_MAX_NODES];
    uint64_t revision;
    int count, assigned, cursor;
} tab_order_edit;
typedef struct clipboard_root {
    uid_id node;
    double x, y;
} clipboard_root;
typedef struct preview_stacking {
    xui_widget widget;
    int layer, z;
} preview_stacking;
typedef struct outline_part {
    uid_id owner;
    int part_id, tree_id;
    char *title;
} outline_part;
enum { OUTLINE_SPLIT_PANE = -1, OUTLINE_DOCK_WINDOW = -2, OUTLINE_TABLE_COLUMN = -3 };
enum { TABLE_REVEAL_NONE, TABLE_REVEAL_PENDING, TABLE_REVEAL_HOLD_SCROLL };

typedef struct dock_preview {
    uid_id owner;
    xvalue *authored;
} dock_preview;
typedef struct section_drop_preview {
    uid_id owner;
    int kind, count;
    int members[UID_MAX_ACCORDION_SECTIONS];
    float tab_scroll;
} section_drop_preview;
typedef struct picker_value {
    xtime first, last;
    int has_value;
} picker_value;
typedef struct chart_point_drag {
    uid_chart_data data;
    xui_chart_point_t native[UID_CHART_POINT_LIMIT];
    int series, row, point, count, move_x, move_y, horizontal, frozen;
    uint32_t series_color;
    double initial_x, initial_y, range[4];
    xui_rect_t plot;
} chart_point_drag;
struct uid_clipboard {
    char *json, *source_path;
    int count;
    clipboard_root roots[UID_MAX_NODES];
};
struct uid_editor {
    uid_context *context;
    uid_document *document;
    uid_editor_desc host;
    xui_widget root, canvas, overlay, tree, grid, heading, toolbox, palette, inspector, scroll, edit_text;
    xui_surface tool_icons;
    uid_preview *scene;
    preview_stacking stacking[UID_MAX_NODES];
    int stacking_count;
    uid_runtime_host runtime;
    uint64_t subscription;
    ui_action actions[80];
    int action_count, tool_count;
    outline_part *outline_parts;
    int outline_part_count, next_outline_id, selected_part;
    uid_id selected[UID_MAX_NODES];
    uid_id reveal_node;
    dock_preview dock_previews[UID_MAX_NODES];
    int dock_preview_count;
    section_drop_preview drop_previews[UID_MAX_NODES];
    int drop_preview_count;
    int selection_count;
    uid_id reported_selection[UID_MAX_NODES];
    int reported_count;
    char tool[UID_ID_CAPACITY], property[UID_ID_CAPACITY];
    uid_id padding_owner, margin_owner;
    int refresh, events, syncing, drag, snap, drag_changed, committing_bounds;
    uint64_t move_revision;
    uid_id move_node;
    uint32_t resize_edges;
    int scene_options;
    float zoom, start_x, start_y, current_x, current_y;
    xui_rect_t starts[UID_MAX_NODES];
    xui_rect_t drag_source_slot;
    /* Top-level members in document order, captured before tab hover can hide the source. */
    struct { uid_id id; int index,manual; xui_rect_t world,source; } move_roots[UID_MAX_NODES];
    int move_root_count;
    uid_id drag_parent;
    const char *drag_slot;
    char drag_slot_text[UID_ID_CAPACITY];
    int drag_row, window_action, list_row_hint, tree_node_hint, dock_window_hint, menu_item_hint, inventory_slot_hint;
    int bar_item_hint, breadcrumb_item_hint, tag_hint, msgbox_hint, file_dialog_hint, toast_hint;
    int property_grid_hint;
    int layout_track_hint;
    int popup_label_hint, step_hint;
    xui_widget popup_drag_label;
    xui_rect_t popup_drag_rect;
    double popup_drag_x, popup_drag_y;
    float display_drag_zoom, progress_drag_start;
    double image_drag_rect[4];
    uint32_t image_drag_edges;
    int image_drag_mode;
    const char *graph_item_hint, *graph_owner_hint;
    const xui_chart_hit_t *chart_hint;
    chart_point_drag *chart_drag;
    const uid_timeline_target *timeline_hint;
    const uid_message_target *message_hint;
    const uid_canvas_target *canvas_hint;
    uint64_t collection_revision, collection_pointer;
    int collection_pointer_type, collection_column, tree_decoration;
    uint32_t collection_modifiers;
    uid_id list_anchor_owner;
    uint64_t list_anchor_revision;
    int list_anchor;
    uint64_t picker_revision, picker_pointer;
    int picker_pointer_type, picker_released;
    uid_id picker_node;
    picker_value picker_original;
    float picker_zoom;
    int native_change_count, split_divider;
    xui_widget native_event_target;
    int table_drag_column_id, table_column_index, table_reveal, table_released, table_pointer_type;
    float table_start_width, table_drag_zoom;
    uint64_t table_drag_revision, table_pointer_id;
    int terminal_points[4],code_anchor,inventory_anchor;
    struct {
        uint64_t revision, pointer;
        int kind, pointer_type, released;
        float zoom, original[2];
    } scalar_drag;
    struct {
        uid_id id;
        float x, y;
        int current;
    } inventory_scroll[UID_MAX_NODES];
    int inventory_scroll_count;
    float joystick_x,joystick_y;
    xui_flow_hit_t graph_hit;
    xui_flow_hit_t menu_graph_hit;
    xui_chart_hit_t menu_chart_hit;
    uid_timeline_target menu_timeline_target;
    xui_flow_viewport_t graph_viewport;
    float graph_node_x,graph_node_y;
    xui_timeline_hit_t timeline_anchor,timeline_end;
    uint32_t window_edges;
    int spacing_guides_visible;
    spacing_drag spacing;
    table_layout_tracks track_guides;
    table_track_drag track_drag;
    float track_hover_x, track_hover_y;
    layout_child_drag arranged_child;
    tab_order_edit tab_order;
    layout_placement drop_placement;
    table_layout_tracks drop_tracks;
    uid_clipboard *local_clipboard, **clipboard;
    const char *(*clipboard_source)(void *);
    int (*prepare_paste)(uid_document *, const char *, int *, void *);
    xui_widget context_menu, context_events, refresh_focus;
    uint64_t menu_revision;
    int menu_inventory_slot, menu_bar_item, menu_message_index, menu_breadcrumb_item, menu_tag_index, menu_msgbox_hit;
    int menu_file_part, menu_file_index;
    int menu_property_grid_item;
    int menu_toast_row, menu_toast_fallback;
    int menu_popup, menu_popup_label, menu_step;
    uid_canvas_target menu_canvas;
    char *menu_message_id;
    uid_id menu_member_owner;
    int menu_member_part;
    int menu_table_row, menu_table_column;
    int table_cell_row, table_cell_column;
    float menu_x, menu_y;
    xui_proxy_t proxy;
};
enum { DRAG_TREE_ROW = 6, DRAG_WINDOW_FRAME, DRAG_WINDOW_BUTTON, DRAG_LIST_ROW,
       DRAG_DOCK_NATIVE, DRAG_TIMELINE_PLAYHEAD, DRAG_TIMELINE_SELECTION,
       DRAG_TERMINAL_SELECTION, DRAG_CODE_SELECTION, DRAG_JOYSTICK, DRAG_INVENTORY, DRAG_GRAPH,
       DRAG_SPLIT_NATIVE, DRAG_TABLE_NATIVE, DRAG_LAYOUT_SPACING, DRAG_LAYOUT_CHILD,
       DRAG_TREE_REPARENT, DRAG_TREE_DECORATION, DRAG_PICKER_NATIVE, DRAG_LIST_SELECTION, DRAG_TABLE_SELECTION,
       DRAG_SECTION_ROW, DRAG_POPUP_LABEL, DRAG_PROGRESS, DRAG_IMAGE_DESTINATION, DRAG_SCALAR_NATIVE, DRAG_CHART_POINT,
       DRAG_TABLE_TRACK, DRAG_PENDING_MOVE };
enum { DROP_BEFORE, DROP_AFTER, DROP_INSIDE };
enum { TREE_DECORATION_EXPANDER=1, TREE_DECORATION_CHECKBOX };
enum { WINDOW_COLLAPSE = 1, WINDOW_MAXIMIZE, WINDOW_CLOSE };
enum { SCALAR_SCROLLBAR=1, SCALAR_SLIDER, SCALAR_RANGE };
enum {
    ACT_UNDO = 1,
    ACT_REDO,
    ACT_LEFT,
    ACT_TOP,
    ACT_ZOOM_IN,
    ACT_ZOOM_OUT,
    ACT_PROPERTIES,
    ACT_EVENTS,
    ACT_RESET,
    ACT_EDIT_TEXT,
    ACT_POINTER,
    ACT_TOOL,
    ACT_SNAP
};
static void invalidate_overlay(uid_editor *e) {
    if (e->overlay)
        xuiWidgetInvalidate(e->overlay, XUI_WIDGET_DIRTY_CACHE | XUI_WIDGET_DIRTY_RENDER);
    if (e->host.invalidate)
        e->host.invalidate(e->host.user);
}
static void invalidate(uid_editor *e) {
    if (e->root)
        xuiWidgetInvalidate(e->root, XUI_WIDGET_DIRTY_LAYOUT | XUI_WIDGET_DIRTY_CACHE |
                                         XUI_WIDGET_DIRTY_RENDER);
    /* Parent cache invalidation does not invalidate independent SELF caches.
       Selection/drag/zoom must repaint the overlay even if its size is stable. */
    if (e->canvas)
        xuiWidgetInvalidate(e->canvas, XUI_WIDGET_DIRTY_CACHE | XUI_WIDGET_DIRTY_RENDER);
    invalidate_overlay(e);
}
static int report(uid_editor *e, int r) {
    if (r && e->host.status)
        e->host.status(uidLastError(e->context), e->host.user);
    return r;
}
static xui_font host_font(const uid_editor *e) {
    return e->host.font ? e->host.font : xuiGetDefaultFont(e->host.xui);
}
static int selected(const uid_editor *e, uid_id id) {
    int i;
    for (i = 0; i < e->selection_count; ++i)
        if (e->selected[i] == id)
            return 1;
    return 0;
}
static int selected_ancestor(const uid_editor *e, uid_id id) {
    uid_node_i *n = uid_node(e->document, id);
    for (n = n ? uid_node(e->document, n->parent) : NULL; n; n = uid_node(e->document, n->parent))
        if (selected(e, n->id))
            return 1;
    return 0;
}
static xui_rect_t node_rect(const uid_document *d, uid_id id) {
    return (xui_rect_t){(int)uid_num(d, id, "x", 0), (int)uid_num(d, id, "y", 0),
                        (int)uid_num(d, id, "width", 100), (int)uid_num(d, id, "height", 36)};
}
static int contains(xui_rect_t r, float x, float y) {
    return x >= r.fX && y >= r.fY && x <= r.fX + r.fW && y <= r.fY + r.fH;
}
static int contains_positive(xui_rect_t r, float x, float y) {
    return r.fW>0 && r.fH>0 && contains(r,x,y);
}
static xui_rect_t intersect_rect(xui_rect_t a, xui_rect_t b) {
    float x = fmaxf(a.fX,b.fX), y = fmaxf(a.fY,b.fY);
    float right = fminf(a.fX+a.fW,b.fX+b.fW);
    float bottom = fminf(a.fY+a.fH,b.fY+b.fH);
    return right > x && bottom > y ? (xui_rect_t){x,y,right-x,bottom-y} : (xui_rect_t){0};
}
static xui_rect_t visible_rect(xui_widget widget) {
    if (!widget || !xuiWidgetGetEffectiveVisible(widget)) return (xui_rect_t){0};
    xui_rect_t rect = xuiWidgetGetWorldRect(widget);
    for (xui_widget parent = xuiWidgetGetParent(widget); parent; parent = xuiWidgetGetParent(parent)) {
        int overflow = xuiWidgetGetOverflow(parent);
        if (overflow != XUI_OVERFLOW_HIDDEN && overflow != XUI_OVERFLOW_CLIP) continue;
        rect = intersect_rect(rect,xuiWidgetGetWorldRect(parent));
        if (rect.fW <= 0 || rect.fH <= 0) break;
    }
    return rect;
}
static int visible_at(xui_widget widget, float x, float y) {
    xui_rect_t rect = visible_rect(widget);
    return rect.fW > 0 && rect.fH > 0 && contains(rect,x,y);
}
static xui_widget table_view_for(uid_editor *e, uid_id id) {
    const uid_node_i *node=uid_node(e->document,id);
    if (!node) return NULL;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (widget && !strcmp(node->type,"xui.tableGrid")) return xuiTableGridGetTableView(widget);
    return !strcmp(node->type,"xui.tableView") ? widget : NULL;
}
static int table_cell_at(uid_editor *e,uid_id id,float x,float y,int *row,int *column) {
    xui_widget table=table_view_for(e,id);
    if (!table || !visible_at(xuiTableViewGetViewportWidget(table),x,y)) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(table);
    return xuiTableViewGetItemAt(table,x-bounds.fX,y-bounds.fY,row,column)==XUI_OK && *row>=0 && *column>=0;
}

static int edit_table_selection(uid_editor *e,uid_id id,int row,int column,int toggle) {
    xui_widget table=table_view_for(e,id);
    if (!table || !xuiWidgetGetEffectiveEnabled(table)) return UID_OK;
    int row_mode=xuiTableViewGetSelectionMode(table)==XUI_TABLE_VIEW_SELECTION_ROW;
    if (row_mode) column=-1;
    int selected_row=-1,selected_column=-1;
    int result=xuiTableViewGetSelectedCell(table,&selected_row,&selected_column);
    if (!result && toggle && selected_row==row && selected_column==column) row=column=-1;
    if (!result)
        result=row_mode ? xuiTableViewSetSelectedRow(table,row) : xuiTableViewSetSelectedCell(table,row,column);
    if (!result) result=xuiTableViewGetSelectedCell(table,&selected_row,&selected_column);
    if (result) {
        e->refresh=1;
        return uid_fail(e->context,UID_ERROR,"无法设置表格的初始选区。");
    }
    /* The native selection API enforces disabled rows and cells. */
    if (selected_row!=row || selected_column!=column) {
        if (e->host.status) e->host.status("此行或单元格不可选。",e->host.user);
        return UID_OK;
    }
    uid_change changes[2];
    int count=0;
    if (uid_num(e->document,id,"data.selectedRow",0)!=row)
        changes[count++]=(uid_change){id,"data.selectedRow",uidNumber(row)};
    if ((!row_mode || row<0) && uid_num(e->document,id,"data.selectedColumn",-1)!=column)
        changes[count++]=(uid_change){id,"data.selectedColumn",uidNumber(column)};
    if (count) result=uidSetProperties(e->document,changes,count);
    if (result) e->refresh=1;
    return result;
}

static xui_rect_t table_header_rect(xui_widget table, float *first_x) {
    xui_rect_t world=xuiWidgetGetWorldRect(table);
    xui_rect_t viewport=xuiTableViewGetViewportRect(table);
    float offset=0, header_height=0;
    (void)xuiTableViewGetDefaultMetrics(table,NULL,NULL,&header_height);
    (void)xuiTableViewGetOffset(table,&offset,NULL);
    float height=roundf(header_height);
    xui_rect_t header={world.fX+viewport.fX,world.fY+viewport.fY-height,viewport.fW,height};
    *first_x=header.fX-offset;
    return intersect_rect(header,visible_rect(table));
}
static int table_header_hit(xui_widget table, float x, float y, int *edge) {
    float left=0;
    xui_rect_t header=table_header_rect(table,&left);
    *edge=0;
    if (!contains_positive(header,x,y) || x>=header.fX+header.fW || y>=header.fY+header.fH) return -1;
    int body=-1;
    for (int i=0;i<xuiTableViewGetColumnCount(table);++i) {
        const xui_table_view_column_t *col=xuiTableViewGetColumn(table,i);
        if (!col || !col->bVisible) continue;
        float right=left+xuiTableViewGetColumnWidth(table,i);
        if (col->bResizable && right>=header.fX && right<=header.fX+header.fW && fabsf(x-right)<=4) {
            *edge=1;
            return i;
        }
        if (x>=left && x<right) body=i;
        left=right;
    }
    return body;
}
static void paint_table_column(uid_editor *e, xui_widget table, xui_rect_t origin, xui_draw_context draw) {
    float left=0;
    xui_rect_t header=table_header_rect(table,&left);
    if (header.fW<=0 || header.fH<=0) return;
    for (int i=0;i<xuiTableViewGetColumnCount(table);++i) {
        const xui_table_view_column_t *col=xuiTableViewGetColumn(table,i);
        if (!col || !col->bVisible) continue;
        float width=xuiTableViewGetColumnWidth(table,i);
        if (col->iId==e->selected_part) {
            xui_rect_t selected=intersect_rect(header,(xui_rect_t){left,header.fY,width,header.fH});
            if (selected.fW>1 && selected.fH>1) {
                selected.fX-=origin.fX;
                selected.fY-=origin.fY;
                e->proxy.drawRectStroke(&e->proxy,draw,selected,2,0x1974D2FFu);
            }
            return;
        }
        left+=width;
    }
}
static xui_widget slot_widget(uid_editor *e, uid_id id, const char *slot) {
    uid_node_info node;
    if (!slot || uidNodeGet(e->document, id, &node) != UID_OK)
        return NULL;
    const uid_xui_adapter *adapter = uid_adapter(e->context, node.type);
    xui_widget widget = uidEditorNodeWidget(e, id);
    return widget && adapter && adapter->child_host ? adapter->child_host(widget, slot, adapter->user) : widget;
}
static int participates_in_flow(int mode) {
    return mode!=XUI_FLOW_NONE && mode!=XUI_FLOW_ABSOLUTE;
}

static xui_widget layout_child_host(uid_editor *e,uid_id id) {
    const uid_node_i *node=uid_node(e->document,id);
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!node || !node->parent || !widget) return NULL;
    xui_widget parent=xuiWidgetGetParent(widget);
    return parent && parent==slot_widget(e,node->parent,node->slot) ? parent : NULL;
}

static int layout_child_kind(uid_editor *e,uid_id id,xui_widget *host) {
    xui_widget parent=layout_child_host(e,id);
    if (!parent) return XUI_LAYOUT_MANUAL;
    int kind=xuiWidgetGetLayoutType(parent);
    if (kind==XUI_LAYOUT_DOCK || kind==XUI_LAYOUT_FLOW) {
        const uid_node_i *node=uid_node(e->document,id);
        xui_widget widget=uidEditorNodeWidget(e,id);
        if (!uidLayoutCanPlace(node->type) ||
            (kind==XUI_LAYOUT_FLOW && !participates_in_flow(xuiWidgetGetFlowMode(widget))))
            return XUI_LAYOUT_MANUAL;
    } else if (kind!=XUI_LAYOUT_ROW && kind!=XUI_LAYOUT_COLUMN && kind!=XUI_LAYOUT_GRID && kind!=XUI_LAYOUT_TABLE)
        return XUI_LAYOUT_MANUAL;
    if (host) *host=parent;
    return kind;
}

static uid_id span_handle_at(uid_editor *e,float x,float y) {
    if (*e->tool || e->selection_count!=1) return 0;
    uid_id id=e->selected[0];
    if (layout_child_kind(e,id,NULL)!=XUI_LAYOUT_TABLE) return 0;
    xui_widget widget=uidEditorNodeWidget(e,id);
    xui_rect_t full=xuiWidgetGetWorldRect(widget), visible=visible_rect(widget);
    int right=full.fX+full.fW, bottom=full.fY+full.fH;
    if (visible.fW<=0 || visible.fH<=0 || visible.fX+visible.fW!=right || visible.fY+visible.fH!=bottom) return 0;
    return fabsf(x-right)<=6 && fabsf(y-bottom)<=6 ? id : 0;
}
typedef struct dock_size_handle {
    int dock;
    xui_rect_t rect;
} dock_size_handle;

static int dock_uses_height(int dock) {
    return dock==XUI_DOCK_TOP || dock==XUI_DOCK_BOTTOM;
}

static dock_size_handle dock_handle(uid_editor *e,uid_id id,xui_widget widget) {
    int dock=xuiWidgetGetDock(widget);
    if (dock<XUI_DOCK_LEFT || dock>XUI_DOCK_BOTTOM) return (dock_size_handle){0};
    int vertical=dock_uses_height(dock);
    xui_layout_t layout=xuiWidgetGetLayout(widget);
    if ((vertical ? layout.iHeightMode : layout.iWidthMode)!=XUI_SIZE_FIXED) return (dock_size_handle){0};
    const uid_node_i *node=uid_node(e->document,id);
    if (node && !strcmp(node->type,"xui.window")) {
        const uint32_t edges[]={XUI_WINDOW_EDGE_RIGHT,XUI_WINDOW_EDGE_BOTTOM,XUI_WINDOW_EDGE_LEFT,XUI_WINDOW_EDGE_TOP};
        if (!xuiWindowIsResizable(widget) || xuiWindowIsMaximized(widget) || xuiWindowIsCollapsed(widget) ||
            !(xuiWindowGetResizeEdges(widget)&edges[dock-XUI_DOCK_LEFT])) return (dock_size_handle){0};
    }
    xui_rect_t full=xuiWidgetGetWorldRect(widget), visible=visible_rect(widget);
    if (visible.fW<=0 || visible.fH<=0) return (dock_size_handle){0};
    int x=visible.fX+visible.fW/2, y=visible.fY+visible.fH/2;
    if (vertical) {
        y=dock==XUI_DOCK_TOP ? full.fY+full.fH : full.fY;
        if (y<visible.fY || y>visible.fY+visible.fH) return (dock_size_handle){0};
    } else {
        x=dock==XUI_DOCK_LEFT ? full.fX+full.fW : full.fX;
        if (x<visible.fX || x>visible.fX+visible.fW) return (dock_size_handle){0};
    }
    return (dock_size_handle){dock,{x-4,y-4,8,8}};
}

static int dock_handle_at(uid_editor *e,float x,float y) {
    if (*e->tool || e->selected_part || e->selection_count!=1) return 0;
    uid_id id=e->selected[0];
    if (layout_child_kind(e,id,NULL)!=XUI_LAYOUT_DOCK) return 0;
    dock_size_handle handle=dock_handle(e,id,uidEditorNodeWidget(e,id));
    return handle.dock && contains(handle.rect,x,y) ? handle.dock : 0;
}

static int size_layout_kind(uid_editor *e,uid_id id,xui_widget *host) {
    int kind=layout_child_kind(e,id,host);
    if (kind!=XUI_LAYOUT_MANUAL) return kind;
    xui_widget parent=layout_child_host(e,id);
    if (parent && xuiWidgetGetLayoutType(parent)==XUI_LAYOUT_OVERLAY &&
        xuiWidgetGetFlowMode(uidEditorNodeWidget(e,id))!=XUI_FLOW_ABSOLUTE) {
        if (host) *host=parent;
        return XUI_LAYOUT_OVERLAY;
    }
    return XUI_LAYOUT_MANUAL;
}

enum { RESIZE_WIDTH = 1, RESIZE_HEIGHT = 2 };

static int manual_resize_axes(xui_widget widget) {
    int axes=RESIZE_WIDTH|RESIZE_HEIGHT;
    xui_widget parent=widget ? xuiWidgetGetParent(widget) : NULL;
    int width,height;
    if (parent && xuiWidgetGetLayoutType(parent)==XUI_LAYOUT_MANUAL_FILL &&
        xuiWidgetGetSizeMode(widget,&width,&height)==XUI_OK) {
        if (width==XUI_SIZE_FILL) axes&=~RESIZE_WIDTH;
        if (height==XUI_SIZE_FILL) axes&=~RESIZE_HEIGHT;
    }
    return axes;
}

static uint32_t manual_edges(uid_editor *e,uid_id id,xui_widget widget) {
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || !widget) return 0;
    if (e->scroll && id==uidDocumentRoot(e->document)) return 0;
    uint32_t edges=XUI_WINDOW_EDGE_ALL;
    /* The artboard origin and the popup's anchor are independent of its size. */
    if (id==uidDocumentRoot(e->document) || !strcmp(node->type,"xui.popup"))
        edges=XUI_WINDOW_EDGE_RIGHT|XUI_WINDOW_EDGE_BOTTOM;
    else if (!strcmp(node->type,"xui.window")) {
        if (!xuiWindowIsResizable(widget) || xuiWindowIsMaximized(widget)) return 0;
        edges=xuiWindowGetResizeEdges(widget);
        if (xuiWindowIsCollapsed(widget)) edges&=XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_RIGHT;
    }
    int axes=manual_resize_axes(widget);
    if (!(axes&RESIZE_WIDTH)) edges&=~(XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_RIGHT);
    if (!(axes&RESIZE_HEIGHT)) edges&=~(XUI_WINDOW_EDGE_TOP|XUI_WINDOW_EDGE_BOTTOM);
    return edges;
}

typedef struct selection_handle {
    xui_rect_t rect;
    uint32_t edges;
} selection_handle;

/* Use the actual edges, never the boundary created by a scrolling ancestor.
   Keep the handles in screen pixels and spread them out on very thin controls. */
static int selection_handles(uid_editor *e,uid_id id,xui_widget widget,selection_handle out[8]) {
    uint32_t allowed=manual_edges(e,id,widget);
    if (!allowed) return 0;
    xui_rect_t r=xuiWidgetGetWorldRect(widget),visible=visible_rect(widget);
    if (visible.fW<=0 || visible.fH<=0) return 0;
    const uint32_t horizontal[]={XUI_WINDOW_EDGE_LEFT,0,XUI_WINDOW_EDGE_RIGHT};
    const uint32_t vertical[]={XUI_WINDOW_EDGE_TOP,0,XUI_WINDOW_EDGE_BOTTOM};
    int count=0;
    for (int j=0;j<3;++j) for (int i=0;i<3;++i) {
        uint32_t edges=horizontal[i]|vertical[j];
        if (!edges || (edges&allowed)!=edges) continue;
        int x=r.fX+r.fW*i/2, y=r.fY+r.fH*j/2;
        if (!contains(visible,x,y)) continue;
        if (r.fW<20) x=r.fX+r.fW/2+(i-1)*10;
        if (r.fH<20) y=r.fY+r.fH/2+(j-1)*10;
        out[count++]=(selection_handle){{x-4,y-4,8,8},edges};
    }
    return count;
}

static uint32_t selection_handle_at(uid_editor *e,float x,float y) {
    if (*e->tool || e->selected_part || e->tab_order.count) return 0;
    for (int i=e->selection_count-1;i>=0;--i) {
        uid_id id=e->selected[i];
        if (size_layout_kind(e,id,NULL)!=XUI_LAYOUT_MANUAL) continue;
        selection_handle handles[8];
        int count=selection_handles(e,id,uidEditorNodeWidget(e,id),handles);
        for (int h=0;h<count;++h)
            if (contains(handles[h].rect,x,y)) return handles[h].edges;
    }
    return 0;
}

static int resize_cursor(uint32_t edges) {
    if (!(edges&(XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_RIGHT))) return XUI_CURSOR_RESIZE_NS;
    if (!(edges&(XUI_WINDOW_EDGE_TOP|XUI_WINDOW_EDGE_BOTTOM))) return XUI_CURSOR_RESIZE_EW;
    return edges==(XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_TOP) ||
           edges==(XUI_WINDOW_EDGE_RIGHT|XUI_WINDOW_EDGE_BOTTOM) ? XUI_CURSOR_RESIZE_NWSE : XUI_CURSOR_RESIZE_NESW;
}

static xui_rect_t child_size_handle(uid_editor *e,uid_id id,xui_widget widget,int vertical) {
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || !uidLayoutCanPlace(node->type)) return (xui_rect_t){0};
    if (!strcmp(node->type,"xui.window")) {
        uint32_t edge=vertical ? XUI_WINDOW_EDGE_BOTTOM : XUI_WINDOW_EDGE_RIGHT;
        if (!xuiWindowIsResizable(widget) || xuiWindowIsMaximized(widget) || xuiWindowIsCollapsed(widget) ||
            !(xuiWindowGetResizeEdges(widget)&edge)) return (xui_rect_t){0};
    }
    xui_layout_t layout=xuiWidgetGetLayout(widget);
    if ((vertical ? layout.iHeightMode : layout.iWidthMode)!=XUI_SIZE_FIXED) return (xui_rect_t){0};
    xui_rect_t full=xuiWidgetGetWorldRect(widget),visible=visible_rect(widget);
    if (visible.fW<=0 || visible.fH<=0) return (xui_rect_t){0};
    int right=full.fX+full.fW,bottom=full.fY+full.fH;
    if (vertical) {
        if (visible.fW<18 || visible.fY+visible.fH!=bottom) return (xui_rect_t){0};
        return (xui_rect_t){visible.fX+visible.fW/2-5,bottom-3,10,6};
    }
    if (visible.fH<18 || visible.fX+visible.fW!=right) return (xui_rect_t){0};
    return (xui_rect_t){right-3,visible.fY+visible.fH/2-5,6,10};
}

static int child_size_action_at(uid_editor *e,float x,float y) {
    if (*e->tool || e->selected_part || e->selection_count!=1) return 0;
    uid_id id=e->selected[0];
    int kind=size_layout_kind(e,id,NULL);
    if (kind==XUI_LAYOUT_MANUAL || kind==XUI_LAYOUT_DOCK) return 0;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (contains_positive(child_size_handle(e,id,widget,0),x,y)) return LAYOUT_CHILD_WIDTH;
    if (contains_positive(child_size_handle(e,id,widget,1),x,y)) return LAYOUT_CHILD_HEIGHT;
    return 0;
}

static int editing_margins(const uid_editor *e) {
    return e->drag==DRAG_LAYOUT_SPACING ? e->spacing.metric>=SPACING_MARGIN_LEFT :
        e->selection_count==1 && e->selected[0]==e->margin_owner;
}

static uid_layout_hosts spacing_hosts(uid_editor *e) {
    if (e->selection_count!=1 || *e->tool) return (uid_layout_hosts){0};
    const uid_node_i *node=uid_node(e->document,e->selected[0]);
    if (editing_margins(e)) {
        xui_widget child=node && node->parent && !e->selected_part ? uidEditorNodeWidget(e,node->id) : NULL;
        return (uid_layout_hosts){.content=child,.count=child && xuiWidgetGetParent(child) ? 1 : 0};
    }
    const uid_control_desc *control=node ? uidFindControl(e->context,node->type) : NULL;
    if (!control || !uidLayoutCanHost(node->type) ||
        (!(control->flags&UID_CONTAINER) && e->padding_owner!=node->id))
        return (uid_layout_hosts){0};
    return uidXuiLayoutHosts(uidEditorNodeWidget(e,node->id),node->type);
}

static int margin_guides(xui_widget child,spacing_guide guides[UID_MAX_NODES+4]) {
    xui_rect_t visible=visible_rect(child);
    if (visible.fW<=0 || visible.fH<=0) return 0;
    xui_rect_t r=xuiWidgetGetWorldRect(child), clip=visible_rect(xuiWidgetGetParent(child));
    xui_thickness_t m=xuiWidgetGetLayout(child).tMargin;
    int right=r.fX+r.fW,bottom=r.fY+r.fH;
    guides[0]=(spacing_guide){{r.fX-1,r.fY,2,r.fH},SPACING_MARGIN_LEFT,1,
        {r.fX-m.fLeft,r.fY,m.fLeft,r.fH}};
    guides[1]=(spacing_guide){{r.fX,r.fY-1,r.fW,2},SPACING_MARGIN_TOP,0,
        {r.fX,r.fY-m.fTop,r.fW,m.fTop}};
    guides[2]=(spacing_guide){{right-1,r.fY,2,r.fH},SPACING_MARGIN_RIGHT,1,
        {right,r.fY,m.fRight,r.fH}};
    guides[3]=(spacing_guide){{r.fX,bottom-1,r.fW,2},SPACING_MARGIN_BOTTOM,0,
        {r.fX,bottom,r.fW,m.fBottom}};
    for (int i=0;i<4;++i) {
        guides[i].rect=intersect_rect(guides[i].rect,clip);
        guides[i].band=intersect_rect(guides[i].band,clip);
    }
    return 4;
}

static int spacing_guides(xui_widget host,int margin,spacing_guide guides[UID_MAX_NODES+4]) {
    if (margin) return margin_guides(host,guides);
    xui_rect_t visible=visible_rect(host);
    if (visible.fW<=0 || visible.fH<=0) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(host);
    xui_layout_t layout=xuiWidgetGetLayout(host);
    xui_thickness_t pad=layout.tPadding;
    guides[SPACING_LEFT]=(spacing_guide){{bounds.fX+pad.fLeft-1,bounds.fY,2,bounds.fH},SPACING_LEFT,1,{0}};
    guides[SPACING_TOP]=(spacing_guide){{bounds.fX,bounds.fY+pad.fTop-1,bounds.fW,2},SPACING_TOP,0,{0}};
    guides[SPACING_RIGHT]=(spacing_guide){{bounds.fX+bounds.fW-pad.fRight-1,bounds.fY,2,bounds.fH},SPACING_RIGHT,1,{0}};
    guides[SPACING_BOTTOM]=(spacing_guide){{bounds.fX,bounds.fY+bounds.fH-pad.fBottom-1,bounds.fW,2},SPACING_BOTTOM,0,{0}};
    int count=4;
    int row=layout.iLayoutType==XUI_LAYOUT_ROW;
    if (row || layout.iLayoutType==XUI_LAYOUT_COLUMN) {
        xui_widget previous=NULL;
        for (xui_widget child=xuiWidgetGetFirstChild(host);child && count<UID_MAX_NODES+4;child=xuiWidgetGetNextSibling(child)) {
            if (!xuiWidgetGetEffectiveVisible(child)) continue;
            if (previous) {
                xui_rect_t a=xuiWidgetGetWorldRect(previous), b=xuiWidgetGetWorldRect(child);
                xui_rect_t rect=row ? (xui_rect_t){(a.fX+a.fW+b.fX)/2-1,bounds.fY,2,bounds.fH} :
                                       (xui_rect_t){bounds.fX,(a.fY+a.fH+b.fY)/2-1,bounds.fW,2};
                guides[count++]=(spacing_guide){rect,SPACING_GAP,row,{0}};
            }
            previous=child;
        }
    }
    for (int i=0;i<count;++i) guides[i].rect=intersect_rect(guides[i].rect,visible);
    return count;
}

static xui_widget spacing_hit(uid_editor *e,float x,float y,spacing_guide *result) {
    uid_layout_hosts hosts=spacing_hosts(e);
    int margin=editing_margins(e);
    spacing_guide guides[UID_MAX_NODES+4];
    xui_widget selected=NULL;
    float closest=7;
    for (int i=0;i<hosts.count;++i) {
        xui_widget host=uidXuiLayoutHostAt(&hosts,i);
        if (!visible_at(margin ? xuiWidgetGetParent(host) : host,x,y)) continue;
        int count=spacing_guides(host,margin,guides);
        for (int j=0;j<count;++j) {
            spacing_guide guide=guides[j];
            xui_rect_t r=guide.rect;
            if (r.fW<=0 || r.fH<=0) continue;
            if (guide.vertical ? (y<r.fY || y>r.fY+r.fH) : (x<r.fX || x>r.fX+r.fW)) continue;
            float distance=guide.vertical ? fabsf(x-(r.fX+r.fW*0.5f)) : fabsf(y-(r.fY+r.fH*0.5f));
            if (distance<closest) {
                closest=distance;
                *result=guide;
                selected=host;
            }
        }
    }
    return selected;
}

static void sync_spacing_guides(uid_editor *e,uint32_t modifiers) {
    int show=(modifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT))==XUI_MOD_ALT;
    if (e->spacing_guides_visible!=show) {
        e->spacing_guides_visible=show;
        invalidate(e);
    }
}

static void paint_measurement(uid_editor *e,xui_rect_t origin,xui_draw_context draw,const char *label) {
    if (!e->proxy.drawText) return;
    xui_text_item_t text={.iSize=sizeof(text),.pFont=host_font(e),.sText=label,.iTextSize=-1,
        .iFlags=XUI_TEXT_SHAPE_DEFAULT};
    xui_vec2_t measured={0};
    int measured_ok=e->proxy.textMeasure && e->proxy.textMeasure(&e->proxy,&text,&measured)==XUI_OK;
    xui_rect_t clip=visible_rect(e->overlay);
    xui_rect_t card={e->current_x-origin.fX+12,e->current_y-origin.fY+12,
        fminf(clip.fW,measured_ok ? ceilf(measured.fX)+16 : 184),
        fminf(clip.fH,measured_ok ? fmaxf(23,ceilf(measured.fY)+6) : 23)};
    if (card.fW<=12 || card.fH<=0) return;
    int left=clip.fX-origin.fX, top=clip.fY-origin.fY;
    card.fX=fmaxf(left,fminf(card.fX,left+clip.fW-card.fW));
    card.fY=fmaxf(top,fminf(card.fY,top+clip.fH-card.fH));
    e->proxy.drawRectFill(&e->proxy,draw,card,0xE9F3FFFFu);
    e->proxy.drawRectStroke(&e->proxy,draw,card,1,0x2681C7FFu);
    card.fX+=6;
    card.fW-=12;
    e->proxy.drawText(&e->proxy,draw,&text,card,0x234B76FFu,
                      XUI_TEXT_ALIGN_LEFT | XUI_TEXT_ALIGN_MIDDLE | XUI_TEXT_CLIP);
}

static void paint_track_guides(uid_editor *,xui_rect_t origin,xui_draw_context);
static int track_guide_at(const uid_editor *,float x,float y,table_track_guide *);

static void paint_spacing(uid_editor *e,xui_rect_t origin,xui_draw_context draw) {
    int editing=e->drag==DRAG_LAYOUT_SPACING;
    if (!editing && (!e->spacing_guides_visible || e->drag)) return;
    uid_layout_hosts hosts=spacing_hosts(e);
    int margin=editing_margins(e);
    spacing_guide guides[UID_MAX_NODES+4];
    for (int i=0;i<hosts.count;++i) {
        xui_widget host=uidXuiLayoutHostAt(&hosts,i);
        if (editing && host!=e->spacing.host) continue;
        int count=spacing_guides(host,margin,guides);
        for (int j=0;j<count;++j) {
            spacing_guide g=guides[j];
            if (g.rect.fW<=0 || g.rect.fH<=0) continue;
            if (editing && g.metric!=e->spacing.metric) continue;
            xui_rect_t r=g.rect;
            r.fX-=origin.fX;
            r.fY-=origin.fY;
            uint32_t color=margin ? 0x7653ADFFu : g.metric==SPACING_GAP ? 0xC87929FFu : 0x2681C7FFu;
            if (g.band.fW>0 && g.band.fH>0) {
                g.band.fX-=origin.fX;
                g.band.fY-=origin.fY;
                e->proxy.drawRectFill(&e->proxy,draw,g.band,0xB89ADD70u);
            }
            e->proxy.drawRectFill(&e->proxy,draw,r,color);
            xui_rect_t handle=g.vertical ? (xui_rect_t){r.fX-3,r.fY+r.fH/2-7,8,14} :
                                          (xui_rect_t){r.fX+r.fW/2-7,r.fY-3,14,8};
            e->proxy.drawRectFill(&e->proxy,draw,handle,color);
        }
    }
    if (editing) {
        char label[80];
        snprintf(label,sizeof(label),"%s  %.5g px",spacing_properties[e->spacing.metric].label,e->spacing.value);
        paint_measurement(e,origin,draw,label);
    }
}
static void on_notice(const uid_notice *n, void *u) {
    uid_editor *e = u;
    if (n->document == e->document && !e->committing_bounds) {
        e->refresh = 1;
        invalidate(e);
    }
}
enum {
    TOOL_ICON = 16, TOOL_INSET = 8, TOOL_PAD = 2, TOOL_CELL = TOOL_ICON + 2 * TOOL_PAD,
    TOOL_COLUMNS = 8, TOOL_SCALE = 2, TOOL_ROW = 26, TOOL_STEP = TOOL_ROW + 1,
    TOOL_ICON_COUNT = sizeof(uid_tool_icons) / sizeof(uid_tool_icons[0])
};

/* One SVG upload per editor. A transparent gutter isolates filtered cells.
 * Proxies without an SVG loader can still use the text-only toolbox. */
static xui_surface toolbox_icons(xui_proxy proxy) {
    if (!proxy->surfaceLoadSvgMemory || !proxy->surfaceDestroy) return NULL;
    int width = TOOL_COLUMNS * TOOL_CELL;
    int height = ((TOOL_ICON_COUNT + TOOL_COLUMNS - 1) / TOOL_COLUMNS) * TOOL_CELL;
    size_t size = 256;
    for (int i = 0; i < TOOL_ICON_COUNT; ++i) size += strlen(uid_tool_icons[i].svg) + 48;
    char *svg = malloc(size);
    if (!svg) return NULL;
    int used = snprintf(svg, size, "<svg xmlns='http://www.w3.org/2000/svg' width='%d' height='%d' "
        "viewBox='0 0 %d %d' fill='none' stroke-linejoin='round' stroke-linecap='round'>",
        width, height, width, height);
    xui_surface surface = NULL;
    for (int i = 0; i < TOOL_ICON_COUNT; ++i) {
        if (used < 0 || (size_t)used >= size) goto done;
        int n = snprintf(svg + used, size - used, "<g transform='translate(%d %d)'>%s</g>",
            i % TOOL_COLUMNS * TOOL_CELL + TOOL_PAD, i / TOOL_COLUMNS * TOOL_CELL + TOOL_PAD,
            uid_tool_icons[i].svg);
        if (n < 0) goto done;
        used += n;
    }
    if ((size_t)used + sizeof("</svg>") <= size) {
        memcpy(svg + used, "</svg>", sizeof("</svg>"));
        if (proxy->surfaceLoadSvgMemory(proxy, &surface, svg, used + 6,
                width * TOOL_SCALE, height * TOOL_SCALE, 0) != XUI_OK) surface = NULL;
    }
done:
    free(svg);
    return surface;
}

static int select_tool_button(xui_widget button, int selected) {
    /* Hover has priority over checked in XUI. Keep the selection visible
     * under the pointer as well as after the pointer leaves the row. */
    const xui_style_property_t flat[] = {
        {.iSize=sizeof(xui_style_property_t), .sName="button.normal_color",
         .tValue={.iSize=sizeof(xui_style_value_t), .iType=XUI_STYLE_VALUE_COLOR, .iColor=0}},
        {.iSize=sizeof(xui_style_property_t), .sName="button.border_color",
         .tValue={.iSize=sizeof(xui_style_value_t), .iType=XUI_STYLE_VALUE_COLOR, .iColor=0}},
        {.iSize=sizeof(xui_style_property_t), .sName="button.hover_color",
         .tValue={.iSize=sizeof(xui_style_value_t), .iType=XUI_STYLE_VALUE_TOKEN,
                  .sText=selected ? "ide.selection" : "ide.hover"}}
    };
    int r = xuiButtonSetSelected(button, selected);
    return r ? r : xuiWidgetSetInlineStyle(button, flat, 3);
}

static int toolbox_button(uid_editor *e, xui_widget button, const char *type) {
    /* Button's regular icon centers the icon and text together. Use its
     * independent image layer to keep a fixed leading column instead. */
    int r = select_tool_button(button, !type);
    if (!r) r = xuiButtonSetTextFlags(button, XUI_TEXT_ALIGN_LEFT | XUI_TEXT_ALIGN_MIDDLE | XUI_TEXT_CLIP);
    int left = e->tool_icons ? TOOL_INSET + TOOL_ICON + TOOL_INSET : TOOL_INSET;
    if (!r) r = xuiWidgetSetPadding(button, (xui_thickness_t){left, 0, TOOL_INSET, 0});
    if (r || !e->tool_icons) return r;
    int i = 0;
    while (uid_tool_icons[i].type && strcmp(uid_tool_icons[i].type, type ? type : "")) ++i;
    xui_rect_t src = {(i % TOOL_COLUMNS * TOOL_CELL + TOOL_PAD) * TOOL_SCALE,
                      (i / TOOL_COLUMNS * TOOL_CELL + TOOL_PAD) * TOOL_SCALE,
                      TOOL_ICON * TOOL_SCALE, TOOL_ICON * TOOL_SCALE};
    r = xuiButtonSetBadgeSurface(button, e->tool_icons, src);
    if (!r) r = xuiButtonSetBadgeAnchor(button, XUI_BUTTON_BADGE_WIDGET_TOP_RIGHT);
    if (!r) r = xuiButtonSetBadgeSize(button, TOOL_ICON);
    if (!r) r = xuiButtonSetBadgeVisible(button, 1);
    return r;
}

static void sync_tool_buttons(uid_editor *e) {
    if (!e->palette) return;
    for (int i = 0; i < e->action_count; ++i) {
        ui_action *a = &e->actions[i];
        if (a->command != ACT_POINTER && a->command != ACT_TOOL) continue;
        int selected = a->type ? !strcmp(a->type, e->tool) : !*e->tool;
        if (selected || xuiButtonIsSelected(a->widget))
            (void)select_tool_button(a->widget, selected);
    }
}

static int toolbox_key(xui_widget widget, const xui_event_t *event, void *user) {
    uid_editor *e = user;
    (void)widget;
    if (event->iKey != XUI_KEY_ESCAPE || !*e->tool) return XUI_OK;
    uidEditorSetTool(e, NULL);
    return XUI_EVENT_DISPATCH_STOP;
}

static int make_button(uid_editor *e, const char *label, int command, const char *type,
                       void (*fn)(xui_widget, void *)) {
    xui_button_desc_t d = {0};
    ui_action *a;
    int r;
    if (e->action_count >= 80)
        return UID_LIMIT;
    a = &e->actions[e->action_count++];
    *a = (ui_action){e, command, type, NULL};
    d.iSize = sizeof(d);
    d.pFont = e->host.font;
    d.sText = label;
    d.iTextColor = 0x233246FFu;
    r = xuiButtonCreate(e->host.xui, &a->widget, &d);
    if (!r && command == ACT_EDIT_TEXT) e->edit_text = a->widget;
    xui_widget parent = e->root;
    if (e->host.separate_panels)
        parent = command == ACT_POINTER || command == ACT_TOOL ? e->palette : e->inspector;
    if (!r)
        r = xuiWidgetAddChild(parent, a->widget);
    if (!r && parent == e->palette)
        r = toolbox_button(e, a->widget, type);
    if (!r)
        r = xuiButtonSetClick(a->widget, fn, a);
    return r;
}
static int root_layout(xui_widget w, xui_rect_t r, void *u) {
    uid_editor *e = u;
    if (e->host.separate_panels) return xuiLayoutArrangeChild(w, e->scroll, r);
    int i;
    float left = 174, right = 306, top = 42, tool_y = r.fY + top + 6, toolbar_x = r.fX + 4;
    float cw = r.fW - left - right - 16;
    if (cw < 160)
        cw = 160;
    xuiLayoutArrangeChild(w, e->canvas, (xui_rect_t){r.fX + left + 6, r.fY + top, cw, r.fH - top});
    xuiLayoutArrangeChild(w, e->heading, (xui_rect_t){r.fX + r.fW - right, r.fY + top, right, 30});
    xuiLayoutArrangeChild(
        w, e->grid, (xui_rect_t){r.fX + r.fW - right, r.fY + top + 72, right, r.fH - top - 72});
    for (i = 0; i < e->action_count; ++i) {
        ui_action *a = &e->actions[i];
        xui_rect_t b;
        if (a->command == ACT_TOOL || a->command == ACT_POINTER) {
            b = (xui_rect_t){r.fX + 4, tool_y, left - 4, 30};
            tool_y += 34;
        } else if (a->command == ACT_PROPERTIES)
            b = (xui_rect_t){r.fX + r.fW - right, r.fY + top + 34, 98, 32};
        else if (a->command == ACT_EVENTS)
            b = (xui_rect_t){r.fX + r.fW - right + 102, r.fY + top + 34, 90, 32};
        else if (a->command == ACT_RESET)
            b = (xui_rect_t){r.fX + r.fW - right + 196, r.fY + top + 34, 106, 32};
        else {
            b = (xui_rect_t){toolbar_x, r.fY + 3, 86, 32};
            toolbar_x += 90;
        }
        xuiLayoutArrangeChild(w, a->widget, b);
    }
    xuiLayoutArrangeChild(
        w, e->tree, (xui_rect_t){r.fX + 4, tool_y + 10, left - 4, r.fH - (tool_y - r.fY) - 14});
    return XUI_OK;
}
static int panel_layout(xui_widget w, xui_rect_t r, void *u) {
    uid_editor *e = u;
    int width = r.fW > 8 ? r.fW - 8 : 0;
    if (w == e->palette) {
        int y = r.fY + 4;
        for (int i = 0; i < e->action_count; ++i) {
            ui_action *a = &e->actions[i];
            if (a->command != ACT_POINTER && a->command != ACT_TOOL) continue;
            int result = xuiLayoutArrangeChild(w, a->widget, (xui_rect_t){r.fX + 4, y, width, TOOL_ROW});
            /* Widget badges are anchored at the top right. Subtract the
             * arranged width so the icon stays at the left when docked or resized. */
            if (!result && e->tool_icons) {
                xui_rect_t row = xuiWidgetGetRect(a->widget);
                result = xuiButtonSetBadgeOffset(a->widget,
                    TOOL_INSET + TOOL_ICON - row.fW, (row.fH - TOOL_ICON) / 2);
            }
            if (result != XUI_OK) return result;
            y += TOOL_STEP;
        }
        return XUI_OK;
    }
    int result = xuiLayoutArrangeChild(w, e->heading, (xui_rect_t){r.fX + 4, r.fY, width, 26});
    int button_width = width / (e->edit_text ? 4 : 3);
    int x = r.fX + 4;
    for (int i = 0; result == XUI_OK && i < e->action_count; ++i) {
        ui_action *a = &e->actions[i];
        if (a->command == ACT_POINTER || a->command == ACT_TOOL) continue;
        result = xuiLayoutArrangeChild(w, a->widget, (xui_rect_t){x, r.fY + 27, button_width, 28});
        x += button_width;
    }
    return result == XUI_OK ? xuiLayoutArrangeChild(w, e->grid,
        (xui_rect_t){r.fX, r.fY + 60, r.fW, r.fH > 60 ? r.fH - 60 : 0}) : result;
}
static int fill_children(xui_widget w, xui_rect_t r, void *user) {
    (void)user;
    xui_widget child = xuiWidgetGetFirstChild(w);
    return child ? xuiLayoutArrangeChild(w, child, r) : XUI_OK;
}
static xui_rect_t form_extent(const uid_editor *e) {
    uid_id root=uidDocumentRoot(e->document);
    return (xui_rect_t){0,0,
        (int)lround(uid_num(e->document,root,"width",800)*e->zoom),
        (int)lround(uid_num(e->document,root,"height",480)*e->zoom)};
}

static int setup_canvas_scroll(uid_editor *e) {
    xui_widget root=e->scene->root;
    /* The canvas paints the form without a frame. Clip authored children
       at the same edge, including controls that extend beyond the form. */
    xui_cache_policy_t policy={.iSize=sizeof(policy),.iPolicy=XUI_CACHE_POLICY_NONE};
    int result=xuiWidgetSetCachePolicy(root,&policy);
    if (result==XUI_OK) result=xuiWidgetSetOverflow(root,XUI_OVERFLOW_CLIP);
    if (result!=XUI_OK) return result;
    xui_rect_t size=form_extent(e);
    float width=0,height=0;
    result=xuiScrollViewGetContentSize(e->scroll,&width,&height);
    if (result!=XUI_OK || (width==size.fW && height==size.fH)) return result;
    return xuiScrollViewSetContentSize(e->scroll,size.fW,size.fH);
}

static int canvas_layout(xui_widget w, xui_rect_t r, void *u) {
    uid_editor *e = u;
    xui_rect_t bounds=form_extent(e);
    bounds.fX=r.fX+(e->scroll ? 0 : 24);
    bounds.fY=r.fY+(e->scroll ? 0 : 46);
    if (e->scene && e->scene->root) {
        int result=xuiLayoutArrangeChild(w,e->scene->root,bounds);
        if (result!=XUI_OK) return result;
    }
    return xuiLayoutArrangeChild(w, e->overlay, e->scroll ? bounds : r);
}

int uidEditorRestoreStacking(uid_editor *e) {
    if (!e) return XUI_OK;
    /* DockPanel assigns its host layer to the whole client tree during
       layout. Restore the preview's stacking after all hosts are laid out. */
    for (int i = 0; i < e->stacking_count; ++i) {
        preview_stacking entry = e->stacking[i];
        int layer, z;
        int result = xuiWidgetGetLayer(entry.widget, &layer, &z);
        if (result) return result;
        if (layer != entry.layer || z != entry.z) {
            result = xuiWidgetSetLayer(entry.widget, entry.layer, entry.z);
            if (result) return result;
        }
    }
    /* Floating and activated DockPanel clients can request focus during
       native layout. Keep the editor's input target across a preview rebuild. */
    xui_widget restore=e->refresh_focus;
    e->refresh_focus=NULL;
    if (restore && e->scene && (restore==e->overlay || xuiMenuIsOpen(restore))) {
        for (xui_widget focus=xuiGetFocusWidget(e->host.xui);focus;focus=xuiWidgetGetParent(focus)) {
            if (focus==e->scene->root) return xuiSetFocusWidget(e->host.xui,restore);
        }
    }
    return XUI_OK;
}

static int prepare_preview_stacking(uid_editor *e) {
    int layer, z;
    int result = xuiWidgetGetLayer(e->overlay, &layer, &z);
    if (result) return result;
    /* The form surface and editor overlay are siblings. The overlay keeps
       the form's pointer input and selection handles above the preview. */
    result = xuiWidgetSetLayer(e->scene->root, layer, z);
    if (result) return result;
    for (int i = 0; i < e->scene->count; ++i) {
        const uid_instance *instance = &e->scene->items[i];
        if (instance->widget == e->scene->root) continue;
        result = xuiWidgetGetLayer(instance->widget, &layer, &z);
        if (result) return result;
        e->stacking[e->stacking_count++] = (preview_stacking){instance->widget, layer, z};
    }
    return XUI_OK;
}

static int scalar_kind(const uid_node_i *node) {
    if (!node) return 0;
    if (!strcmp(node->type,"xui.scrollBar")) return SCALAR_SCROLLBAR;
    if (!strcmp(node->type,"xui.slider")) return SCALAR_SLIDER;
    if (!strcmp(node->type,"xui.rangeSlider")) return SCALAR_RANGE;
    return 0;
}

void uidEditorFormatStatus(const uid_editor *e, char *title, size_t capacity) {
    uid_node_info n;
    if (!title || !capacity) return;
    title[0]=0;
    if (!e || uidNodeGet(e->document,uidDocumentRoot(e->document),&n)!=UID_OK) return;
    const char *hint="";
    if (e->tab_order.count)
        hint="   |   依次选择控件，Enter 应用，Esc 取消";
    else if (e->selection_count==1 && !e->selected_part && !*e->tool) {
        const uid_node_i *node=uid_node(e->document,e->selected[0]);
        int kind=scalar_kind(node);
        if (kind && xuiWidgetGetEffectiveEnabled(uidEditorNodeWidget(e,node->id)))
            hint=kind==SCALAR_RANGE ? "   |   Alt+拖动设置初始范围" : "   |   Alt+拖动设置初始值";
        else if (node && !strcmp(node->type,"xui.chart") && xuiWidgetGetEffectiveEnabled(uidEditorNodeWidget(e,node->id)))
            hint="   |   Alt+拖动移动坐标图数据点";
    }
    snprintf(title, capacity, "%s  /  %.0f x %.0f   |   %.0f%%%s", n.name,
             uid_num(e->document, n.id, "width", 800), uid_num(e->document, n.id, "height", 480),
             e->zoom * 100,hint);
}

static int canvas_paint(xui_widget w, xui_draw_context draw, uint32_t state, void *u) {
    uid_editor *e = u;
    xui_rect_t r = xuiWidgetGetContentRect(w);
    char title[256];
    (void)state;
    if (e->scroll) {
        xui_rect_t form=form_extent(e);
        form.fX=r.fX;
        form.fY=r.fY;
        if (r.fW>form.fW || r.fH>form.fH) {
            int result=e->proxy.drawRectFill(&e->proxy,draw,r,0xE9ECEFFFu);
            if (result!=XUI_OK) return result;
        }
        return e->proxy.drawRectFill(&e->proxy,draw,form,0xFFFFFFFFu);
    }
    e->proxy.drawRectFill(&e->proxy, draw, r, 0xE7EDF5FFu);
    uidEditorFormatStatus(e,title,sizeof(title));
    return e->proxy.drawText(&e->proxy, draw, &(xui_text_item_t){.iSize=sizeof(xui_text_item_t), .pFont=host_font(e), .sText=title, .iTextSize=-1, .iFlags=XUI_TEXT_SHAPE_DEFAULT | ((XUI_TEXT_ALIGN_LEFT | XUI_TEXT_ALIGN_MIDDLE | XUI_TEXT_CLIP) & XUI_TEXT_RTL ? XUI_TEXT_SHAPE_RTL : 0)}, (xui_rect_t){r.fX + 24, r.fY + 8, r.fW - 30, 30}, 0x41536AFFu, XUI_TEXT_ALIGN_LEFT | XUI_TEXT_ALIGN_MIDDLE | XUI_TEXT_CLIP);
}
static int collection_row_at(uid_editor *e, uid_id id, float x, float y, xui_rect_t *row, int *is_tree) {
    const uid_node_i *node=uid_node(e->document,id);
    if (!node) return -1;
    int tree=!strcmp(node->type,"xui.treeView");
    if (!tree && strcmp(node->type,"xui.listView")) return -1;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!widget || !visible_at(widget,x,y)) return -1;
    xui_rect_t world=xuiWidgetGetWorldRect(widget);
    int visible=tree ? xuiTreeViewGetItemAt(widget,x-world.fX,y-world.fY)
                     : xuiListViewGetItemAt(widget,x-world.fX,y-world.fY);
    if (visible < 0) return -1;
    *is_tree=tree;
    if (row) {
        *row=tree ? xuiTreeViewGetItemRect(widget,visible) : xuiListViewGetItemRect(widget,visible);
        xui_widget viewport=tree ? xuiTreeViewGetViewportWidget(widget) : xuiListViewGetViewportWidget(widget);
        row->fX += world.fX;
        row->fY += world.fY;
        *row=intersect_rect(*row,visible_rect(viewport));
    }
    return tree ? xuiTreeViewGetVisibleNodeId(widget,visible) : visible;
}

static int tree_row_at(uid_editor *e,uid_id id,float x,float y) {
    int tree=0;
    int row=collection_row_at(e,id,x,y,NULL,&tree);
    return tree ? row : -1;
}

static int edit_tree_selection(uid_editor *e,uid_id id,int node,int toggle) {
    xui_widget tree=uidEditorNodeWidget(e,id);
    if (!tree || !xuiWidgetGetEffectiveEnabled(tree)) return UID_OK;
    if (node>=0 && (!xuiTreeViewGetNodeEnabled(tree,node) || xuiTreeViewGetVisibleIndexOfId(tree,node)<0))
        return UID_OK;
    int selected=(int)uid_num(e->document,id,"data.selected",1);
    if (toggle && selected==node) node=-1;
    return node==selected ? UID_OK : uidSetProperty(e->document,id,"data.selected",uidNumber(node));
}

static int tree_decoration_at(xui_widget tree,float x,float y,int *node_id) {
#ifdef XUI_TREE_VIEW_HIT_CHECKBOX
    if (!tree) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(tree);
    int part=xuiTreeViewHitTest(tree,x-bounds.fX,y-bounds.fY,node_id);
    if (part==XUI_TREE_VIEW_HIT_EXPANDER) return TREE_DECORATION_EXPANDER;
    if (part==XUI_TREE_VIEW_HIT_CHECKBOX) return TREE_DECORATION_CHECKBOX;
#else
    (void)tree; (void)x; (void)y; (void)node_id;
#endif
    return 0;
}

static int toggle_tree_decoration(uid_editor *e,float x,float y) {
    uid_id id=e->drag_parent;
    xui_widget tree=uidEditorNodeWidget(e,id);
    int node_id=-1;
    if (tree_decoration_at(tree,x,y,&node_id)!=e->tree_decoration || node_id!=e->drag_row ||
        !xuiWidgetGetEffectiveEnabled(tree) || !xuiTreeViewGetNodeEnabled(tree,node_id)) return UID_OK;
    uid_value value;
    int result=uidGetProperty(e->document,id,"nodes",&value);
    if (result!=UID_OK) return result;
    uid_tree_items items;
    result=uidTreeItemsRead(value.text,&items);
    if (result!=UID_OK) return result;
    int index=uidTreeFind(&items,node_id);
    int clear_selection=0;
    if (index<0) result=UID_NOT_FOUND;
    else if (e->tree_decoration==TREE_DECORATION_EXPANDER) {
        int selected=(int)uid_num(e->document,id,"data.selected",-1);
        int was_visible=uidTreeInitialVisible(&items,selected);
        items.items[index].expanded=!items.items[index].expanded;
        clear_selection=was_visible && !uidTreeInitialVisible(&items,selected);
    } else items.items[index].checked=!items.items[index].checked;
    char *json=NULL;
    if (result==UID_OK) result=uidTreeItemsWrite(&items,&json);
    if (result==UID_OK) {
        const uid_change changes[]={{id,"nodes",uidArray(json)},{id,"data.selected",uidNumber(-1)}};
        result=uidSetProperties(e->document,changes,clear_selection ? 2 : 1);
    }
    uidFree(json);
    uidTreeItemsClear(&items);
    return result;
}

static int collection_drop_at(uid_editor *e, float x, float y, int reparent,
                              xui_rect_t *guide, int *placement) {
    int tree;
    int target=collection_row_at(e,e->drag_parent,x,y,guide,&tree);
    if (target<0 || target==e->drag_row || guide->fH<=0) return -1;
    float fraction=(y-guide->fY)/guide->fH;
    *placement=fraction<.5f ? DROP_BEFORE : DROP_AFTER;
    if (tree) {
        xui_widget widget=uidEditorNodeWidget(e,e->drag_parent);
        const xui_tree_view_node_t *from=xuiTreeViewGetNodeById(widget,e->drag_row);
        const xui_tree_view_node_t *to=xuiTreeViewGetNodeById(widget,target);
        if (!from || !to) return -1;
        if (reparent) {
            if (fraction>=.25f && fraction<.75f) *placement=DROP_INSIDE;
            int parent=*placement==DROP_INSIDE ? target : to->iParent;
            for (const xui_tree_view_node_t *node=xuiTreeViewGetNodeById(widget,parent);node;
                 node=xuiTreeViewGetNodeById(widget,node->iParent)) {
                if (node->iId==from->iId) return -1;
            }
        } else if (from->iParent!=to->iParent) return -1;
    }
    if (*placement==DROP_AFTER) guide->fY+=guide->fH;
    return target;
}

static int reorder_tree_row(uid_editor *e, float x, float y, int reparent) {
    if (reparent && e->collection_revision!=uidDocumentRevision(e->document)) return UID_OK;
    xui_rect_t guide;
    int placement;
    int target = collection_drop_at(e,x,y,reparent,&guide,&placement);
    if (target < 0) return UID_OK;
    uid_value value;
    int result = uidGetProperty(e->document,e->drag_parent,"nodes",&value);
    if (result != UID_OK) return result;
    uid_tree_items tree;
    result = uidTreeItemsRead(value.text,&tree);
    if (result != UID_OK) return result;
    int index = uidTreeFind(&tree,target);
    if (index < 0) { uidTreeItemsClear(&tree); return UID_OK; }
    int parent = tree.items[index].parent;
    int before = target;
    if (placement==DROP_INSIDE) {
        tree.items[index].expanded=1;
        parent=target;
        before=-1;
    } else if (placement==DROP_AFTER) {
        before = -1;
        for (int i = index+1; i < tree.count; ++i) {
            if (tree.items[i].parent != parent) continue;
            before = tree.items[i].id;
            break;
        }
    }
    result = uidTreeMoveItem(&tree,e->drag_row,parent,before);
    char *json = NULL;
    if (result == UID_OK) result = uidTreeItemsWrite(&tree,&json);
    if (result == UID_OK) result = uidSetProperty(e->document,e->drag_parent,"nodes",uidArray(json));
    uidFree(json);
    uidTreeItemsClear(&tree);
    return result;
}

static int reorder_list_row(uid_editor *e, float x, float y) {
    xui_rect_t guide;
    int placement;
    int target=collection_drop_at(e,x,y,0,&guide,&placement);
    if (target<0) return UID_OK;
    int to=target+(placement==DROP_AFTER);
    if (to>e->drag_row) --to;
    if (to==e->drag_row) return UID_OK;
    uid_id id=e->drag_parent;
    uid_value value;
    int result=uidGetProperty(e->document,id,"items",&value);
    if (result!=UID_OK) return result;
    uid_list_rows rows;
    result=uidListRowsRead(value.text,&rows);
    if (result!=UID_OK) return result;
    int initial=(int)uid_num(e->document,id,"data.selected",-1);
    int moved=uidListMoveRow(&rows,e->drag_row,to,initial);
    char *json=NULL;
    result=uidListRowsWrite(&rows,&json);
    if (result==UID_OK) {
        uid_change changes[]={{id,"items",uidArray(json)},{id,"data.selected",uidNumber(moved)}};
        result=uidSetProperties(e->document,changes,moved==initial ? 1 : 2);
    }
    uidFree(json);
    uidListRowsClear(&rows);
    return result;
}

static int edit_list_selection(uid_editor *e,uid_id id,int row,uint32_t modifiers) {
    xui_widget list=uidEditorNodeWidget(e,id);
    if (!list || !xuiWidgetGetEffectiveEnabled(list) || !xuiListViewIsItemEnabled(list,row))
        return UID_OK;
    int mode=xuiListViewGetSelectionMode(list);
    uid_value value;
    int result=uidGetProperty(e->document,id,"items",&value);
    if (result) return result;
    uid_list_rows rows;
    result=uidListRowsRead(value.text,&rows);
    if (result) return result;
    int fallback=(int)uid_num(e->document,id,"data.selected",-1);
    int indices[UID_MAX_LIST_ROWS];
    int count=uidListInitialSelection(&rows,fallback,mode!=XUI_SELECTION_SINGLE,indices);
    int anchor=count ? indices[count-1] : row;
    if (e->list_anchor_owner==id && e->list_anchor_revision==uidDocumentRevision(e->document))
        anchor=e->list_anchor;
    int range=mode==XUI_SELECTION_RANGE && (modifiers&XUI_MOD_SHIFT);
    int toggle=!range && (modifiers&XUI_MOD_CTRL);
    int first=anchor<row ? anchor : row, last=anchor>row ? anchor : row;
    unsigned char before[UID_MAX_LIST_ROWS]={0}, after[UID_MAX_LIST_ROWS]={0};
    for (int i=0;i<count;++i) before[indices[i]]=1;
    int explicit_selection=0, changed=0, next_count=0, next_fallback=-1;
    for (int i=0;i<rows.count;++i) {
        const uid_list_row *item=&rows.items[i];
        explicit_selection|=item->selection!=UID_LIST_INHERIT;
        if (range) after[i]=item->enabled && i>=first && i<=last;
        else if (i==row) after[i]=!toggle || !before[i];
        else after[i]=toggle && mode!=XUI_SELECTION_SINGLE && before[i];
        changed|=before[i]!=after[i];
        if (after[i]) { ++next_count; next_fallback=i; }
    }
    if (changed && !explicit_selection && next_count<=1) {
        result=uidSetProperty(e->document,id,"data.selected",uidNumber(next_fallback));
    } else if (changed) {
        for (int i=0;i<rows.count;++i) {
            uid_list_row *item=&rows.items[i];
            if (!item->enabled) continue;
            if (after[i]) item->selection=UID_LIST_SELECTED;
            else if (item->selection==UID_LIST_SELECTED) item->selection=UID_LIST_UNSELECTED;
        }
        char *json=NULL;
        result=uidListRowsWrite(&rows,&json);
        if (!result) result=uidSetProperty(e->document,id,"items",uidArray(json));
        uidFree(json);
    }
    if (!result) {
        e->list_anchor_owner=id;
        e->list_anchor_revision=uidDocumentRevision(e->document);
        e->list_anchor=range ? anchor : row;
    }
    uidListRowsClear(&rows);
    return result;
}

static int list_row_at(uid_editor *e,uid_id id,float x,float y) {
    int tree=0;
    int row=collection_row_at(e,id,x,y,NULL,&tree);
    return tree ? -1 : row;
}

static xui_rect_t split_pane_label(xui_widget split, int index) {
    xui_widget pane=xuiSplitLayoutGetPaneWidget(split,index);
    if (!pane) return (xui_rect_t){0};
    xui_rect_t rect=xuiWidgetGetWorldRect(pane);
    if (rect.fW<32 || rect.fH<26) return (xui_rect_t){0};
    xui_rect_t label={rect.fX+6,rect.fY+rect.fH-24,fminf(160,rect.fW-12),18};
    return intersect_rect(label,visible_rect(pane));
}

static xui_widget split_pane_widget(xui_widget split, int part) {
    for (int i=0;split && i<xuiSplitLayoutGetPaneCount(split);++i) {
        xui_widget pane=xuiSplitLayoutGetPaneWidget(split,i);
        if ((intptr_t)xuiWidgetGetUserData(pane)==part) return pane;
    }
    return NULL;
}

static int outline_kind(const char *type) {
    if (!strcmp(type,"xui.splitLayout")) return OUTLINE_SPLIT_PANE;
    if (!strcmp(type,"xui.dockPanel")) return OUTLINE_DOCK_WINDOW;
    if (!strcmp(type,"xui.tableView") || !strcmp(type,"xui.tableGrid")) return OUTLINE_TABLE_COLUMN;
    return uidSectionKind(type);
}

static const char *outline_part_label(int kind) {
    if (kind==OUTLINE_SPLIT_PANE) return "窗格";
    if (kind==OUTLINE_DOCK_WINDOW) return "窗口";
    if (kind==OUTLINE_TABLE_COLUMN) return "列";
    return kind==UID_SECTION_ACCORDION ? "区段" : "页面";
}

static int selected_part_kind(const uid_editor *e) {
    const uid_node_i *owner=e->selected_part && e->selection_count==1 ? uid_node(e->document,e->selected[0]) : NULL;
    return owner ? outline_kind(owner->type) : UID_SECTION_NONE;
}

static int is_outline_field(const uid_editor *e, const char *key) {
    return e->selected_part && (selected_part_kind(e)!=OUTLINE_TABLE_COLUMN || !strncmp(key,"member.",7));
}

static xui_widget outline_part_widget(const uid_editor *e, xui_widget owner);
static xui_rect_t section_drop_guide(uid_editor *e);
static int section_reorder_target(uid_editor *e, float x, float y, xui_rect_t *guide);

static void paint_split_pane_labels(uid_editor *e, xui_widget split, uid_id id,
                                   xui_rect_t origin, xui_draw_context draw) {
    uid_split_panes panes;
    if (uidSplitPanesGet(e->document,id,&panes,NULL)!=UID_OK) return;
    for (int i=0;i<panes.count;++i) {
        xui_rect_t label=split_pane_label(split,i);
        int active=panes.items[i].id==e->selected_part;
        if (label.fW<18 || label.fH<12) continue;
        label.fX-=origin.fX;
        label.fY-=origin.fY;
        e->proxy.drawRectFill(&e->proxy,draw,label,active ? 0x1974D2FFu : 0xEDF4FCFFu);
        e->proxy.drawRectStroke(&e->proxy,draw,label,1,0x83AED9FFu);
        label.fX+=5;
        label.fW-=10;
        xui_text_item_t text={.iSize=sizeof(text),.pFont=host_font(e),
            .sText=*panes.items[i].title ? panes.items[i].title : "窗格",.iTextSize=-1};
        e->proxy.drawText(&e->proxy,draw,&text,label,active ? 0xFFFFFFFFu : 0x234B76FFu,
                          XUI_TEXT_ALIGN_LEFT | XUI_TEXT_ALIGN_MIDDLE | XUI_TEXT_CLIP);
    }
    uidSplitPanesClear(&panes);
}

static xui_rect_t tab_badge(const uid_editor *e,uid_id id) {
    xui_rect_t r=visible_rect(uidEditorNodeWidget(e,id));
    if (r.fW<13 || r.fH<13) return (xui_rect_t){0};
    return (xui_rect_t){r.fX+4,r.fY+4,22,18};
}

static void paint_tab_order(uid_editor *e,xui_rect_t origin,xui_draw_context draw) {
    const tab_order_edit *order=&e->tab_order;
    xui_text_item_t text={.iSize=sizeof(text),.pFont=host_font(e),.iTextSize=-1};
    uint32_t align=XUI_TEXT_ALIGN_CENTER | XUI_TEXT_ALIGN_MIDDLE | XUI_TEXT_CLIP;
    for (int i=0;i<order->count;++i) {
        xui_rect_t badge=tab_badge(e,order->nodes[i]);
        if (!badge.fW) continue;
        badge.fX-=origin.fX;
        badge.fY-=origin.fY;
        char number[16];
        snprintf(number,sizeof(number),"%d",i+1);
        text.sText=number;
        uint32_t color=i<order->assigned ? 0xC87929FFu : 0x1974D2FFu;
        e->proxy.drawRectFill(&e->proxy,draw,badge,color);
        if (i==order->cursor) e->proxy.drawRectStroke(&e->proxy,draw,badge,1,0x233246FFu);
        e->proxy.drawText(&e->proxy,draw,&text,badge,0xFFFFFFFFu,align);
    }
}

static xui_rect_t image_draw_world(xui_widget image) {
    xui_rect_t draw=xuiImageGetDrawRect(image), bounds=xuiWidgetGetWorldRect(image);
    draw.fX+=bounds.fX;
    draw.fY+=bounds.fY;
    return draw;
}

static int image_mode_override(xui_widget image) {
    xui_style_property_t style={.iSize=sizeof(style)};
    if (xuiWidgetGetResolvedStyleProperty(image,"image.mode",&style)!=XUI_OK ||
        (style.tValue.iType!=XUI_STYLE_VALUE_INT && style.tValue.iType!=XUI_STYLE_VALUE_BOOL)) return -1;
    int mode=style.tValue.iInt;
    return mode>=XUI_IMAGE_NATURAL && mode<=XUI_IMAGE_CUSTOM ? mode : -1;
}

static void paint_image_destination(uid_editor *e, xui_widget image, xui_rect_t origin, xui_draw_context draw) {
    int override=image_mode_override(image);
    if (override>=0 && override!=XUI_IMAGE_CUSTOM) return;
    xui_rect_t dest=image_draw_world(image);
    if (dest.fW<=0 || dest.fH<=0) return;
    xui_rect_t clip=intersect_rect(visible_rect(image),origin);
    xui_rect_t visible=intersect_rect(dest,clip);
    if (visible.fW<=0 || visible.fH<=0) return;
    const uint32_t color=0xA05BD2FFu;
    visible.fX-=origin.fX;
    visible.fY-=origin.fY;
    e->proxy.drawRectStroke(&e->proxy,draw,visible,1,color);
    for (int corner=0;corner<4;++corner) {
        int x=dest.fX+((corner&1) ? dest.fW : 0);
        int y=dest.fY+((corner&2) ? dest.fH : 0);
        xui_rect_t handle=intersect_rect((xui_rect_t){x-3,y-3,6,6},clip);
        if (handle.fW<=0 || handle.fH<=0) continue;
        handle.fX-=origin.fX;
        handle.fY-=origin.fY;
        e->proxy.drawRectFill(&e->proxy,draw,handle,color);
    }
}

static int overlay_paint(xui_widget w, xui_draw_context draw, uint32_t state, void *u) {
    uid_editor *e = u;
    xui_rect_t origin = xuiWidgetGetWorldRect(w), r;
    int i;
    float x, y;
    (void)state;
    if (e->tab_order.count) {
        paint_tab_order(e,origin,draw);
        return XUI_OK;
    }
    if (e->drag==DRAG_GRAPH && e->graph_hit.iType==XUI_FLOW_HIT_PORT &&
        e->proxy.drawLine && e->drag_changed)
        e->proxy.drawLine(&e->proxy,draw,e->start_x-origin.fX,e->start_y-origin.fY,
                          e->current_x-origin.fX,e->current_y-origin.fY,2,0x1974D2FFu);
    for (i = 0; i < e->selection_count; ++i) {
        if (e->scroll && e->selected[i]==uidDocumentRoot(e->document)) continue;
        xui_widget item = uidEditorNodeWidget(e, e->selected[i]);
        if (!item)
            continue;
        xui_rect_t full = xuiWidgetGetWorldRect(item);
        r = visible_rect(item);
        if (r.fW <= 0 || r.fH <= 0) continue;
        int resize_visible = r.fX+r.fW == full.fX+full.fW && r.fY+r.fH == full.fY+full.fH;
        r.fX -= origin.fX;
        r.fY -= origin.fY;
        xui_widget part=outline_part_widget(e,item);
        if (part) {
            xui_rect_t bounds=visible_rect(part);
            if (bounds.fW>0 && bounds.fH>0) {
                bounds.fX-=origin.fX;
                bounds.fY-=origin.fY;
                e->proxy.drawRectStroke(&e->proxy,draw,bounds,2,0x1974D2FFu);
            }
        } else e->proxy.drawRectStroke(&e->proxy, draw, r, 2, 0x1974D2FFu);
        const uid_node_i *node=uid_node(e->document,e->selected[i]);
        if (node && e->selection_count==1 && !e->selected_part && !*e->tool &&
            (!e->drag || e->drag==DRAG_IMAGE_DESTINATION) && !strcmp(node->type,"xui.image"))
            paint_image_destination(e,item,origin,draw);
        if (node && e->selection_count==1 && !e->drag && !*e->tool &&
            !strcmp(node->type,"xui.splitLayout"))
            paint_split_pane_labels(e,item,node->id,origin,draw);
        if (selected_part_kind(e)==OUTLINE_TABLE_COLUMN && !*e->tool) {
            xui_widget table=table_view_for(e,e->selected[i]);
            if (table) paint_table_column(e,table,origin,draw);
        }
        int managed=size_layout_kind(e,e->selected[i],NULL);
        if (!*e->tool && !e->selected_part && e->selection_count==1 && managed==XUI_LAYOUT_DOCK) {
            dock_size_handle handle=dock_handle(e,e->selected[i],item);
            if (handle.dock) {
                handle.rect.fX-=origin.fX;
                handle.rect.fY-=origin.fY;
                e->proxy.drawRectFill(&e->proxy,draw,handle.rect,0x1974D2FFu);
            }
        }
        if (!*e->tool && !e->selected_part && e->selection_count==1 && managed!=XUI_LAYOUT_MANUAL &&
            managed!=XUI_LAYOUT_DOCK && (!e->drag || (e->drag==DRAG_LAYOUT_CHILD && e->arranged_child.size_axis))) {
            for (int axis=0;axis<2;++axis) {
                xui_rect_t handle=child_size_handle(e,e->selected[i],item,axis);
                if (handle.fW<=0 || handle.fH<=0) continue;
                handle.fX-=origin.fX;
                handle.fY-=origin.fY;
                e->proxy.drawRectFill(&e->proxy,draw,handle,0x1974D2FFu);
            }
        }
        if (!*e->tool && !e->selected_part && managed==XUI_LAYOUT_MANUAL) {
            selection_handle handles[8];
            int count=selection_handles(e,e->selected[i],item,handles);
            for (int h=0;h<count;++h) {
                xui_rect_t handle=handles[h].rect;
                handle.fX-=origin.fX;
                handle.fY-=origin.fY;
                e->proxy.drawRectFill(&e->proxy,draw,handle,0x1974D2FFu);
            }
        }
        if (!*e->tool && !e->selected_part && resize_visible && managed==XUI_LAYOUT_TABLE)
            e->proxy.drawRectFill(&e->proxy, draw, (xui_rect_t){r.fX + r.fW - 4, r.fY + r.fH - 4, 8, 8},
                                  0x1974D2FFu);
    }
    r=e->drop_placement.guide;
    int has_placement_guide=(e->drag==1 || e->drag==2 || e->drag==DRAG_WINDOW_FRAME) &&
        r.fW>0 && r.fH>0;
    if (has_placement_guide) {
        r.fX-=origin.fX;
        r.fY-=origin.fY;
        if (e->drop_placement.sibling) e->proxy.drawRectFill(&e->proxy,draw,r,0xC87929FFu);
        else e->proxy.drawRectStroke(&e->proxy,draw,r,2,0xC87929FFu);
    }
    if ((e->drag == 2 && !has_placement_guide) || e->drag == 3) {
        xui_widget slot = e->drag == 2 ? slot_widget(e, e->drag_parent, e->drag_slot) : NULL;
        if (slot) {
            r = visible_rect(slot);
            r.fX -= origin.fX;
            r.fY -= origin.fY;
            e->proxy.drawRectStroke(&e->proxy, draw, r, 2, 0x4F99E1FFu);
        }
        x = fminf(e->start_x, e->current_x) - origin.fX;
        y = fminf(e->start_y, e->current_y) - origin.fY;
        r = (xui_rect_t){x, y, fabsf(e->current_x - e->start_x), fabsf(e->current_y - e->start_y)};
        e->proxy.drawRectStroke(&e->proxy, draw, r, 1, 0x1974D2FFu);
    }
    if (e->drop_preview_count && !has_placement_guide &&
        (e->drag!=DRAG_LAYOUT_CHILD || e->arranged_child.guide.fW<=0)) {
        r=section_drop_guide(e);
        if (r.fW>0 && r.fH>0) {
            r.fX-=origin.fX;
            r.fY-=origin.fY;
            e->proxy.drawRectStroke(&e->proxy,draw,r,2,0x4F99E1FFu);
        }
    }
    if ((e->drag==1 || e->drag==DRAG_PENDING_MOVE) && !has_placement_guide && e->snap && e->selection_count) {
        xui_widget item = uidEditorNodeWidget(e, e->selected[0]);
        if (item) {
            r = xuiWidgetGetWorldRect(item);
            x = r.fX - origin.fX + ((e->resize_edges&XUI_WINDOW_EDGE_RIGHT) ? r.fW : 0);
            y = r.fY - origin.fY + ((e->resize_edges&XUI_WINDOW_EDGE_BOTTOM) ? r.fH : 0);
            if (!e->resize_edges || (e->resize_edges&(XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_RIGHT)))
                e->proxy.drawLine(&e->proxy, draw, x, 0, x, origin.fH, 1, 0xDA7F2EFFu);
            if (!e->resize_edges || (e->resize_edges&(XUI_WINDOW_EDGE_TOP|XUI_WINDOW_EDGE_BOTTOM)))
                e->proxy.drawLine(&e->proxy, draw, 0, y, origin.fW, y, 1, 0xDA7F2EFFu);
        }
    }
    int reparent=e->drag==DRAG_TREE_REPARENT && !(e->collection_modifiers&XUI_MOD_CTRL);
    if ((e->drag==DRAG_TREE_ROW || e->drag==DRAG_LIST_ROW || reparent) && e->drag_changed) {
        int placement;
        if (collection_drop_at(e,e->current_x,e->current_y,reparent,&r,&placement)>=0) {
            r.fX-=origin.fX;
            r.fY-=origin.fY;
            if (placement==DROP_INSIDE) e->proxy.drawRectStroke(&e->proxy,draw,r,2,0x1974D2FFu);
            else {
                r.fH=2;
                e->proxy.drawRectFill(&e->proxy,draw,r,0x1974D2FFu);
            }
        }
    }
    if (e->drag==DRAG_SECTION_ROW && e->drag_changed && section_reorder_target(e,e->current_x,e->current_y,&r)>=0) {
        r.fX-=origin.fX;
        r.fY-=origin.fY;
        e->proxy.drawRectFill(&e->proxy,draw,r,0x1974D2FFu);
    }
    paint_spacing(e,origin,draw);
    paint_track_guides(e,origin,draw);
    if (e->drag==DRAG_LAYOUT_CHILD) {
        layout_child_drag *drag=&e->arranged_child;
        if (drag->size_axis) {
            int vertical=drag->size_axis==LAYOUT_CHILD_HEIGHT;
            xui_rect_t bounds=xuiWidgetGetWorldRect(uidEditorNodeWidget(e,drag->node));
            double actual=(vertical ? bounds.fH : bounds.fW)/drag->zoom;
            char label[104];
            const char *dimension=vertical ? "高度" : "宽度";
            if (drag->size_value>0 && fabs(actual-drag->size_value)>0.5/drag->zoom)
                snprintf(label,sizeof(label),"%s %.0f px · 首选 %.7g px",dimension,actual,drag->size_value);
            else snprintf(label,sizeof(label),"%s %.0f px",dimension,actual);
            paint_measurement(e,origin,draw,label);
        }
        r=drag->guide;
        if (r.fW>0 && r.fH>0) {
            r.fX-=origin.fX;
            r.fY-=origin.fY;
            if (drag->placement.sibling) e->proxy.drawRectFill(&e->proxy,draw,r,0xC87929FFu);
            else e->proxy.drawRectStroke(&e->proxy,draw,r,2,0xC87929FFu);
        }
    }
    return XUI_OK;
}
int uidEditorFlushPendingEdits(uid_editor *e) {
    if (!e)
        return UID_INVALID;
    if (e->drag)
        return UID_BUSY;
    if (e->grid && xuiPropertyGridIsEditing(e->grid))
        return xuiPropertyGridEndEdit(e->grid, 1) > 0
                   ? UID_OK
                   : report(e, uid_fail(e->context, UID_INVALID,
                                        "The property editor contains an invalid value; correct it "
                                        "or press Escape."));
    return UID_OK;
}
/* A full refresh (1) always wins. Only reuse visible, manually placed
   controls whose selection cannot switch a page or raise a preview window. */
enum { REFRESH_SELECTION=2, REFRESH_BOUNDS=3 };

static int local_control(uid_editor *e,uid_id id) {
    const uid_node_i *node=uid_node(e->document,id);
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!node || !widget || !uidLayoutCanHost(node->type) || !strcmp(node->type,"xui.popup") ||
        !strcmp(node->type,"xui.window") || !xuiWidgetGetEffectiveVisible(widget)) return 0;
    while (node->parent) {
        xui_widget parent=layout_child_host(e,node->id);
        if (!parent || xuiWidgetGetLayoutType(parent)!=XUI_LAYOUT_MANUAL) return 0;
        node=uid_node(e->document,node->parent);
        if (!node || (node->parent && strcmp(node->type,"xui.panel") && strcmp(node->type,"xui.widget"))) return 0;
    }
    return 1;
}

static int can_refresh_locally(uid_editor *e) {
    return e->scroll && e->scene && e->refresh!=1 && !e->picker_node && !e->selected_part &&
           !e->drop_preview_count && !e->dock_preview_count && e->selection_count==1 &&
           local_control(e,e->selected[0]);
}

int uidEditorSelect(uid_editor *e, uid_id id, int extend) {
    int i, r;
    if (!e || !uid_node(e->document, id))
        return UID_NOT_FOUND;
    if ((r = uidEditorFlushPendingEdits(e)))
        return r;
    /* A second selection can arrive before the previous drag was painted. */
    int reuse=!extend && !e->drag && e->refresh!=REFRESH_BOUNDS && can_refresh_locally(e);
    e->reveal_node = 0;
    e->selected_part = 0;
    if (id == uidDocumentRoot(e->document) ||
        (e->selection_count == 1 && e->selected[0] == uidDocumentRoot(e->document)))
        extend = 0;
    if (!extend)
        e->selection_count = 0;
    if (extend && selected(e, id)) {
        for (i = 0; i < e->selection_count; ++i)
            if (e->selected[i] == id) {
                memmove(&e->selected[i], &e->selected[i + 1],
                        (size_t)(--e->selection_count - i) * sizeof(uid_id));
                break;
            }
    } else if (e->selection_count < UID_MAX_NODES)
        e->selected[e->selection_count++] = id;
    if (!e->selection_count)
        e->selected[e->selection_count++] = uidDocumentRoot(e->document);
    e->refresh = reuse && local_control(e,id) ? REFRESH_SELECTION : 1;
    invalidate(e);
    return UID_OK;
}

static int select_outline_part(uid_editor *e, uid_id owner, int part) {
    if (e->selection_count==1 && e->selected[0]==owner && e->selected_part==part)
        return uidEditorFlushPendingEdits(e);
    int result=uidEditorSelect(e,owner,0);
    if (!result) {
        e->selected_part=part;
        e->refresh=1;
        e->property[0]=0;
    }
    return result;
}
int uidEditorSelection(const uid_editor *e, uid_id *out, int cap) {
    int n;
    if (!e)
        return 0;
    n = e->selection_count;
    if (out && cap > 0)
        memcpy(out, e->selected, (size_t)(n < cap ? n : cap) * sizeof(uid_id));
    return n;
}
int uidEditorSetTool(uid_editor *e, const char *type) {
    const uid_control_desc *d;
    if (!e)
        return UID_INVALID;
    if (type && *type) {
        d = uidFindControl(e->context, type);
        if (!d || (d->flags & UID_ROOT))
            return UID_INVALID;
        snprintf(e->tool, sizeof(e->tool), "%s", type);
    } else
        e->tool[0] = 0;
    sync_tool_buttons(e);
    invalidate(e);
    return UID_OK;
}
int uidEditorShowEvents(uid_editor *e, int b) {
    int r;
    if (!e)
        return UID_INVALID;
    if ((r = uidEditorFlushPendingEdits(e)))
        return r;
    e->events = !!b;
    e->property[0]=0;
    e->refresh = 1;
    invalidate(e);
    return UID_OK;
}
int uidEditorSetZoom(uid_editor *e, float z) {
    if (!e || !isfinite(z) || z < 0.25f || z > 2)
        return UID_INVALID;
    e->zoom = z;
    e->refresh = 1;
    invalidate(e);
    return UID_OK;
}
float uidEditorZoom(const uid_editor *e) {
    return e ? e->zoom : 1;
}
static int initial_property(const uid_node_info *node,const char *key) {
    return (!strcmp(node->type,"xui.treeView") && !strcmp(key,"data.selected")) ||
           (!strcmp(node->type,"xui.cascader") && !strcmp(key,"data.selectedPath"));
}

static int cascader_level_property(const uid_node_info *node,const char *key) {
    return !strcmp(node->type,"xui.cascader") && !strcmp(key,"behavior.selectAnyLevel");
}

static int limit_cascader_initial(const uid_document *document,uid_id id,int any_level,uid_value *value) {
    if (value->number<0) return UID_OK;
    uid_tree_items items;
    int result=uidCascaderItemsGet(document,id,&items);
    if (result!=UID_OK) return result;
    int path[XUI_CASCADER_PATH_CAPACITY];
    if (!uidCascaderPath(&items,(int)value->number,any_level,path)) *value=uidNumber(-1);
    uidTreeItemsClear(&items);
    return UID_OK;
}

int uidEditorSetSelectionProperty(uid_editor *e, const char *key, uid_value v) {
    uid_change changes[UID_MAX_NODES*2];
    uid_node_info n;
    const uid_property_desc *p;
    int count=0;
    if (!e || !key)
        return UID_INVALID;
    for (int i=0; i<e->selection_count; ++i) {
        int result=uidNodeGet(e->document,e->selected[i],&n);
        if (result!=UID_OK) return report(e,result);
        p = uidFindProperty(e->context, n.type, key);
        if (e->selection_count > 1 && (!p || !(p->flags & UID_MULTIEDIT)))
            return UID_INVALID;
        changes[count++] = (uid_change){n.id,key,v};
        if (v.kind==UID_BOOL && !v.number && cascader_level_property(&n,key)) {
            uid_value initial;
            result=uidGetProperty(e->document,n.id,"data.selectedPath",&initial);
            if (result!=UID_OK) return report(e,result);
            double previous=initial.number;
            result=limit_cascader_initial(e->document,n.id,0,&initial);
            if (result!=UID_OK) return report(e,result);
            if (initial.number!=previous)
                changes[count++] = (uid_change){n.id,"data.selectedPath",initial};
        }
    }
    return report(e,uidSetProperties(e->document,changes,count));
}
static int is_plain_text(const uid_property_desc *p) {
    return p && p->initial.kind == UID_STRING && !p->choice_count &&
        !(p->flags & (UID_CUSTOM_EDITOR | UID_READONLY | UID_HIDDEN)) && strcmp(p->id, "name");
}
static int can_edit_text(uid_editor *e, const char *key) {
    if (!e->host.edit_property || !key || !*key || !e->selection_count)
        return 0;
    for (int i = 0; i < e->selection_count; ++i) {
        uid_node_info node;
        if (uidNodeGet(e->document, e->selected[i], &node) != UID_OK)
            return 0;
        const uid_property_desc *p = uidFindProperty(e->context, node.type, key);
        if (!is_plain_text(p) || !uidLayoutVisible(e->document, node.id, key) ||
            (e->selection_count > 1 && !(p->flags & UID_MULTIEDIT)))
            return 0;
    }
    return 1;
}
static int can_open_event(uid_editor *e, const char *key) {
    uid_node_info node;
    return e->events && e->selection_count==1 && key && *key &&
        uidNodeGet(e->document,e->selected[0],&node)==UID_OK && uidFindEvent(e->context,node.type,key)!=NULL;
}
static int batch_scalar(const uid_editor *e,const uid_property_desc *p) {
    return e->host.edit_property && e->selection_count>1 && p && (p->flags&UID_MULTIEDIT) &&
        (p->initial.kind==UID_BOOL || p->initial.kind==UID_COLOR || p->initial.kind==UID_NUMBER);
}
static int edit_property(uid_editor *e, const char *key, int flush) {
    uid_node_info node;
    const uid_property_desc *p;
    uid_value value = {0};
    uid_id selection[UID_MAX_NODES];
    int count, r;
    uint64_t revision;
    if (!e || !key || !e->selection_count)
        return UID_INVALID;
    if (flush && (r = uidEditorFlushPendingEdits(e)))
        return r;
    if (uidNodeGet(e->document, e->selected[0], &node))
        return UID_NOT_FOUND;
    p = uidFindProperty(e->context, node.type, key);
    if (!p || (p->flags & (UID_READONLY | UID_HIDDEN)) ||
        (!(p->flags & UID_CUSTOM_EDITOR) && !uidLayoutIsSlot(key) && !batch_scalar(e,p) && !can_edit_text(e, key)))
        return UID_INVALID;
    if (!e->host.edit_property)
        return report(e, uid_fail(e->context, UID_UNSUPPORTED,
                                  "The host has not supplied a custom property editor"));
    count = e->selection_count;
    memcpy(selection, e->selected, (size_t)count * sizeof(uid_id));
    revision = uidDocumentRevision(e->document);
    r = e->host.edit_property(e->document, selection, count, p, xuiWidgetGetWorldRect(e->grid),
                              &value, e->host.user);
    if (r || !value.kind)
        return report(e, r);
    if (revision != uidDocumentRevision(e->document) || count != e->selection_count ||
        memcmp(selection, e->selected, (size_t)count * sizeof(uid_id)))
        return report(e, uid_fail(e->context, UID_CONFLICT, "Custom property result is stale"));
    return uidEditorSetSelectionProperty(e, key, value);
}
int uidEditorTableColumnHint(const uid_editor *e) {
    return e && selected_part_kind(e)==OUTLINE_TABLE_COLUMN ? e->selected_part : 0;
}
int uidEditorTableCellHint(const uid_editor *e, int *columnId) {
    int column=e ? e->table_cell_column : 0;
    if (columnId) *columnId=column;
    return column>0 ? e->table_cell_row : -1;
}
const char *uidEditorGraphItemHint(const uid_editor *e, const char **owner) {
    if (owner) *owner=e ? e->graph_owner_hint : NULL;
    return e ? e->graph_item_hint : NULL;
}
const xui_chart_hit_t *uidEditorChartHint(const uid_editor *e) { return e ? e->chart_hint : NULL; }
const uid_timeline_target *uidEditorTimelineHint(const uid_editor *e) { return e ? e->timeline_hint : NULL; }
int uidEditorInventorySlotHint(const uid_editor *e) { return e ? e->inventory_slot_hint-1 : -1; }
int uidEditorBarItemHint(const uid_editor *e) { return e ? e->bar_item_hint-1 : -1; }
int uidEditorBreadcrumbItemHint(const uid_editor *e) { return e ? e->breadcrumb_item_hint-1 : -1; }
int uidEditorTagHint(const uid_editor *e) { return e ? e->tag_hint-1 : -1; }
int uidEditorMsgBoxHint(const uid_editor *e) { return e ? e->msgbox_hint : UID_MSGBOX_HIT_NONE; }
int uidEditorFileDialogHint(const uid_editor *e) { return e ? e->file_dialog_hint-1 : -1; }
int uidEditorPropertyGridHint(const uid_editor *e) { return e ? e->property_grid_hint-1 : -1; }
int uidEditorLayoutTrackHint(const uid_editor *e) { return e ? e->layout_track_hint-1 : -1; }
int uidEditorToastHint(const uid_editor *e) { return e ? e->toast_hint-1 : -1; }
int uidEditorPopupLabelHint(const uid_editor *e) { return e ? e->popup_label_hint-1 : -1; }
int uidEditorStepHint(const uid_editor *e) { return e ? e->step_hint-1 : -1; }
const uid_canvas_target *uidEditorCanvasHint(const uid_editor *e) { return e ? e->canvas_hint : NULL; }
const uid_message_target *uidEditorMessageHint(const uid_editor *e) { return e ? e->message_hint : NULL; }
int uidEditorListRowHint(const uid_editor *e) { return e ? e->list_row_hint - 1 : -1; }
int uidEditorTreeNodeHint(const uid_editor *e) { return e ? e->tree_node_hint : -1; }
int uidEditorMenuItemHint(const uid_editor *e) { return e ? e->menu_item_hint : 0; }
int uidEditorDockWindowHint(const uid_editor *e) {
    if (!e) return 0;
    if (e->dock_window_hint) return e->dock_window_hint;
    return selected_part_kind(e)==OUTLINE_DOCK_WINDOW ? e->selected_part : 0;
}
int uidEditorEditProperty(uid_editor *e, const char *key) {
    return edit_property(e, key, 1);
}
static int manual_selection(const uid_editor *e, int minimum) {
    if (e->drag || e->selection_count < minimum) return 0;
    const uid_node_i *primary = uid_node(e->document, e->selected[0]);
    if (!primary || !primary->parent) return 0;
    xui_widget first = uidEditorNodeWidget(e, primary->id);
    xui_widget host = first ? xuiWidgetGetParent(first) : NULL;
    if (!host) return 0;
    int layout=xuiWidgetGetLayoutType(host);
    if (layout!=XUI_LAYOUT_MANUAL && layout!=XUI_LAYOUT_MANUAL_FILL) return 0;
    for (int i = 0; i < e->selection_count; ++i) {
        const uid_node_i *node = uid_node(e->document, e->selected[i]);
        xui_widget widget = uidEditorNodeWidget(e, e->selected[i]);
        if (!node || node->parent != primary->parent || strcmp(node->slot, primary->slot) ||
            !uidLayoutCanPlace(node->type) || !widget || xuiWidgetGetParent(widget) != host ||
            !xuiWidgetGetEffectiveVisible(widget))
            return 0;
    }
    return 1;
}

typedef struct arrange_extent {
    uid_id id;
    double start, length;
} arrange_extent;

static int arrange_geometry(uid_editor *e, int command) {
    int distribute = command == UID_EDIT_DISTRIBUTE_H || command == UID_EDIT_DISTRIBUTE_V;
    int vertical = command == UID_EDIT_ALIGN_TOP || command == UID_EDIT_ALIGN_MIDDLE ||
        command == UID_EDIT_ALIGN_BOTTOM || command == UID_EDIT_DISTRIBUTE_V;
    int count = e->selection_count;
    if (count < 2 || count > UID_MAX_NODES || !manual_selection(e, distribute ? 3 : 2))
        return UID_INVALID;
    const char *axis = vertical ? "y" : "x";
    arrange_extent items[UID_MAX_NODES];
    uid_change changes[UID_MAX_NODES];
    for (int i = 0; i < count; ++i) {
        uid_id id = e->selected[i];
        xui_rect_t rect = xuiWidgetGetWorldRect(uidEditorNodeWidget(e, id));
        arrange_extent item = {id, vertical ? rect.fY : rect.fX, vertical ? rect.fH : rect.fW};
        int position = i;
        while (distribute && position > 0 && items[position - 1].start > item.start) {
            items[position] = items[position - 1];
            --position;
        }
        items[position] = item;
    }
    double factor = 0, gap = 0, cursor = items[0].start;
    if (distribute) {
        double lengths = 0;
        for (int i = 0; i < count; ++i) lengths += items[i].length;
        gap = (items[count - 1].start + items[count - 1].length - cursor - lengths) / (count - 1);
    } else {
        if (command == UID_EDIT_ALIGN_CENTER || command == UID_EDIT_ALIGN_MIDDLE) factor = 0.5;
        if (command == UID_EDIT_ALIGN_RIGHT || command == UID_EDIT_ALIGN_BOTTOM) factor = 1;
        cursor += factor * items[0].length;
    }
    int changed = 0;
    for (int i = 0; i < count; ++i) {
        const arrange_extent *item = &items[i];
        double displacement = (cursor - factor * item->length - item->start) / e->zoom;
        long logical_delta = lround(displacement);
        if (logical_delta) {
            double position = uid_num(e->document, item->id, axis, 0);
            changes[changed++] = (uid_change){item->id, axis, uidNumber(position + logical_delta)};
        }
        if (distribute) cursor += item->length + gap;
    }
    return changed ? uidSetProperties(e->document, changes, changed) : UID_OK;
}

static xui_layout_t stacking_layout(const uid_document *document, uid_id id, xui_widget widget) {
    xui_layout_t layout = xuiWidgetGetLayout(widget);
    /* The design host may put preview widgets on its own rendering layer. */
    if (uidLayoutHas(document, id, "layout.layer"))
        layout.iLayer = (int)uid_num(document, id, "layout.layer", layout.iLayer);
    if (uidLayoutHas(document, id, "layout.zIndex"))
        layout.iZIndex = (int)uid_num(document, id, "layout.zIndex", layout.iZIndex);
    return layout;
}

typedef struct stacking_entry {
    uid_id id;
    int order, z, visible;
} stacking_entry;

static int compare_stacking_entries(const void *a,const void *b) {
    const stacking_entry *first=a,*second=b;
    if (first->z!=second->z) return first->z<second->z ? -1 : 1;
    return first->order-second->order;
}

static int stacking_target(const uid_editor *e,int forward,stacking_entry entries[UID_MAX_NODES],
                           int *selected_index,int *target_index) {
    if (e->drag || e->selected_part || e->selection_count!=1) return 0;
    const uid_node_i *node = uid_node(e->document, e->selected[0]);
    if (!node || !node->parent || !uidLayoutCanPlace(node->type)) return 0;
    xui_widget active_widget = uidEditorNodeWidget(e, node->id);
    if (!active_widget || !xuiWidgetGetEffectiveVisible(active_widget) ||
        uid_num(e->document,node->id,"visible",1)==0) return 0;
    xui_widget host = xuiWidgetGetParent(active_widget);
    if (!host) return 0;
    xui_layout_t active = stacking_layout(e->document, node->id, active_widget);
    int count=0;
    for (int i = 1; i < e->document->count; ++i) {
        const uid_node_i *other = &e->document->nodes[i];
        if (other->parent != node->parent || strcmp(other->slot, node->slot) ||
            !uidLayoutCanPlace(other->type)) continue;
        xui_widget widget = other==node ? active_widget : uidEditorNodeWidget(e, other->id);
        if (!widget || xuiWidgetGetParent(widget)!=host) continue;
        xui_layout_t layout = stacking_layout(e->document, other->id, widget);
        if (layout.iLayer!=active.iLayer) continue;
        /* The canvas can show controls authored as hidden so they can be edited. */
        int visible=xuiWidgetGetEffectiveVisible(widget) && uid_num(e->document,other->id,"visible",1)!=0;
        entries[count++]=(stacking_entry){other->id,i,layout.iZIndex,visible};
    }
    qsort(entries,(size_t)count,sizeof(*entries),compare_stacking_entries);
    int index=0;
    while (index<count && entries[index].id!=node->id) ++index;
    if (index==count) return 0;
    int step=forward ? 1 : -1;
    for (int target=index+step;target>=0 && target<count;target+=step) {
        if (!entries[target].visible) continue;
        *selected_index=index;
        *target_index=target;
        return count;
    }
    return 0;
}

static int64_t stacking_raise(const stacking_entry *entries,int64_t *z,int i) {
    int64_t lower=z[i-1]+(entries[i-1].order>entries[i].order);
    return z[i]<lower ? lower : z[i];
}

static int64_t stacking_lower(const stacking_entry *entries,int64_t *z,int i) {
    int64_t upper=z[i+1]-(entries[i].order>entries[i+1].order);
    return z[i]>upper ? upper : z[i];
}

static int move_stacking(uid_editor *e,int forward) {
    stacking_entry entries[UID_MAX_NODES];
    int source,destination;
    int count=stacking_target(e,forward,entries,&source,&destination);
    if (!count) return UID_INVALID;
    stacking_entry selected=entries[source],neighbor=entries[destination];
    if (selected.z==neighbor.z && manual_selection(e,1))
        return uid_reorder_child(e->document,selected.id,neighbor.id,forward);

    int step=forward ? 1 : -1;
    for (int i=source;i!=destination;i+=step) entries[i]=entries[i+step];
    entries[destination]=selected;

    /* Equal Z values paint in document order. Allow ties when that order
       matches the new rank and spread only the colliding run. */
    int64_t z[UID_MAX_NODES];
    for (int i=0;i<count;++i) z[i]=entries[i].z;
    if (forward)
        for (int i=1;i<count;++i) z[i]=stacking_raise(entries,z,i);
    else
        for (int i=count-2;i>=0;--i) z[i]=stacking_lower(entries,z,i);
    if (z[count-1]>INT_MAX) {
        z[count-1]=INT_MAX;
        for (int i=count-2;i>=0;--i) z[i]=stacking_lower(entries,z,i);
    }
    if (z[0]<INT_MIN) {
        z[0]=INT_MIN;
        for (int i=1;i<count;++i) z[i]=stacking_raise(entries,z,i);
    }
    uid_change changes[UID_MAX_NODES];
    int changed=0;
    for (int i=0;i<count;++i)
        if (z[i]!=entries[i].z)
            changes[changed++]=(uid_change){entries[i].id,"layout.zIndex",uidNumber((double)z[i])};
    return changed ? uidSetProperties(e->document,changes,changed) : UID_OK;
}

int uidEditorAlign(uid_editor *e, int vertical) {
    return uidEditorRunCommand(e, vertical ? UID_EDIT_ALIGN_TOP : UID_EDIT_ALIGN_LEFT);
}
static int edit_event(uid_editor *e, uid_id id, const char *event) {
    uid_binding binding = {0};
    uid_node_info n;
    const uid_event_desc *desc;
    char handler[UID_ID_CAPACITY] = {0};
    uint64_t revision;
    int r;
    if ((r = uidEditorFlushPendingEdits(e)))
        return r;
    if (uidNodeGet(e->document, id, &n))
        return UID_NOT_FOUND;
    desc = uidFindEvent(e->context, n.type, event);
    if (!desc)
        return UID_NOT_FOUND;
    uidGetBinding(e->document, id, event, &binding);
    if (*binding.handler && !e->host.ensure_handler) {
        if (e->host.show_code)
            e->host.show_code(binding.handler, e->host.user);
        return UID_OK;
    }
    if (!e->host.ensure_handler)
        return report(
            e, uid_fail(e->context, UID_UNSUPPORTED, "The host has not supplied a code service"));
    revision = uidDocumentRevision(e->document);
    r = e->host.ensure_handler(e->document, id, desc, binding.handler, handler, sizeof(handler),
                               e->host.user);
    if (r || !*handler)
        return report(e, r);
    if (!uidAcceptResult(e->document, uidDocumentId(e->document), revision))
        return report(
            e, uid_fail(e->context, UID_CONFLICT,
                        "The document changed while creating a handler; binding was not applied"));
    r = uidSetBinding(e->document, id, event, handler);
    if (!r && e->host.show_code)
        e->host.show_code(handler, e->host.user);
    return report(e, r);
}
int uidEditorEditDefaultEvent(uid_editor *e, uid_id id) {
    uid_node_info n;
    const uid_control_desc *d;
    if (!e || uidNodeGet(e->document, id, &n))
        return UID_NOT_FOUND;
    d = uidFindControl(e->context, n.type);
    return d && *d->default_event ? edit_event(e, id, d->default_event) : UID_NOT_FOUND;
}
int uidEditorCommandEnabled(const uid_editor *e, int command) {
    if (!e) return 0;
    switch (command) {
    case UID_EDIT_UNDO: return uidCanUndo(e->document);
    case UID_EDIT_REDO: return uidCanRedo(e->document);
    case UID_EDIT_ALIGN_LEFT: case UID_EDIT_ALIGN_CENTER: case UID_EDIT_ALIGN_RIGHT:
    case UID_EDIT_ALIGN_TOP: case UID_EDIT_ALIGN_MIDDLE: case UID_EDIT_ALIGN_BOTTOM:
        return manual_selection(e, 2);
    case UID_EDIT_DISTRIBUTE_H: case UID_EDIT_DISTRIBUTE_V: return manual_selection(e, 3);
    case UID_EDIT_BRING_FORWARD: case UID_EDIT_SEND_BACKWARD: {
        stacking_entry entries[UID_MAX_NODES];
        int selected,target;
        return stacking_target(e,command==UID_EDIT_BRING_FORWARD,entries,&selected,&target)>0;
    }
    case UID_EDIT_ZOOM_IN: return e->zoom < 2;
    case UID_EDIT_ZOOM_OUT: return e->zoom > 0.25f;
    case UID_EDIT_SNAP: return 1;
    default: return 0;
    }
}
int uidEditorCommandChecked(const uid_editor *e, int command) {
    return e && command == UID_EDIT_SNAP && e->snap;
}
int uidEditorRunCommand(uid_editor *e, int command) {
    if (!e) return UID_INVALID;
    int result = uidEditorFlushPendingEdits(e);
    if (result != UID_OK) return result;
    switch (command) {
    case UID_EDIT_UNDO: return report(e, uidUndo(e->document));
    case UID_EDIT_REDO: return report(e, uidRedo(e->document));
    case UID_EDIT_ALIGN_LEFT: case UID_EDIT_ALIGN_CENTER: case UID_EDIT_ALIGN_RIGHT:
    case UID_EDIT_ALIGN_TOP: case UID_EDIT_ALIGN_MIDDLE: case UID_EDIT_ALIGN_BOTTOM:
    case UID_EDIT_DISTRIBUTE_H: case UID_EDIT_DISTRIBUTE_V:
        return report(e, arrange_geometry(e, command));
    case UID_EDIT_BRING_FORWARD: case UID_EDIT_SEND_BACKWARD:
        return report(e,move_stacking(e,command==UID_EDIT_BRING_FORWARD));
    case UID_EDIT_ZOOM_IN: return uidEditorSetZoom(e, fminf(2, e->zoom + 0.1f));
    case UID_EDIT_ZOOM_OUT: return uidEditorSetZoom(e, fmaxf(0.25f, e->zoom - 0.1f));
    case UID_EDIT_SNAP: e->snap = !e->snap; invalidate(e); return UID_OK;
    default: return UID_INVALID;
    }
}
static int reset_initial(uid_editor *e,const uid_node_info *node,const uid_property_desc *property) {
    uid_value value=property->initial;
    int result;
    if (!strcmp(node->type,"xui.treeView")) {
        uid_value collection;
        uid_tree_items items;
        result=uidGetProperty(e->document,node->id,"nodes",&collection);
        if (result==UID_OK) result=uidTreeItemsRead(collection.text,&items);
        if (result!=UID_OK) return report(e,result);
        if (!uidTreeInitialVisible(&items,(int)value.number)) value=uidNumber(-1);
        uidTreeItemsClear(&items);
    } else {
        result=limit_cascader_initial(e->document,node->id,
                                      uid_num(e->document,node->id,"behavior.selectAnyLevel",0)!=0,&value);
        if (result!=UID_OK) return report(e,result);
    }
    return uidEditorSetSelectionProperty(e,property->id,value);
}

static void reset_outline_field(uid_editor *e);
static int reset_selected_padding(uid_editor *e,const char *key) {
    int result=uidBegin(e->document,"Reset padding");
    if (result) return result;
    for (int i=0;i<e->selection_count && !result;++i)
        result=uidResetProperty(e->document,e->selected[i],key);
    if (!result) result=uidCommit(e->document);
    if (result) (void)uidCancel(e->document);
    return result;
}

static void action(xui_widget w, void *u) {
    ui_action *a = u;
    uid_editor *e = a->editor;
    uid_node_info n;
    const uid_property_desc *p;
    (void)w;
    if (a->command >= ACT_UNDO && a->command <= ACT_ZOOM_OUT) {
        (void)uidEditorRunCommand(e, a->command - ACT_UNDO);
        return;
    }
    if (uidEditorFlushPendingEdits(e)) {
        /* XUI toggles selectable buttons before dispatching the click. */
        if (a->command == ACT_POINTER || a->command == ACT_TOOL) sync_tool_buttons(e);
        return;
    }
    switch (a->command) {
    case ACT_PROPERTIES:
        uidEditorShowEvents(e, 0);
        break;
    case ACT_EVENTS:
        uidEditorShowEvents(e, 1);
        break;
    case ACT_POINTER:
        uidEditorSetTool(e, NULL);
        break;
    case ACT_TOOL:
        uidEditorSetTool(e, a->type);
        break;
    case ACT_SNAP:
        e->snap = !e->snap;
        xuiButtonSetText(a->widget, e->snap ? "Snap: on" : "Snap: off");
        break;
    case ACT_EDIT_TEXT:
        if (xuiPropertyGridGetSelected(e->grid) >= 0) {
            if (can_open_event(e,e->property)) (void)edit_event(e,e->selected[0],e->property);
            else if (!e->events && can_edit_text(e,e->property)) (void)edit_property(e,e->property,0);
        }
        break;
    case ACT_RESET:
        if (e->events) {
            if (can_open_event(e,e->property))
                uidSetBinding(e->document, e->selected[0], e->property, "");
        } else if (is_outline_field(e,e->property)) {
            reset_outline_field(e);
        } else if (!uidNodeGet(e->document, e->selected[0], &n) &&
                   (p = uidFindProperty(e->context, n.type, e->property)) &&
                   strcmp(e->property, "name")) {
            if (initial_property(&n,p->id)) (void)reset_initial(e,&n,p);
            else if (padding_side(p->id)>=0) report(e,reset_selected_padding(e,p->id));
            else if (e->selection_count==1 && !cascader_level_property(&n,p->id))
                report(e,uidResetProperty(e->document,e->selected[0],e->property));
            else uidEditorSetSelectionProperty(e,e->property,p->initial);
        }
        break;
    }
}
static int outline_selection(const uid_editor *e) {
    for (int i=0;e->selected_part && i<e->outline_part_count;++i) {
        const outline_part *part=&e->outline_parts[i];
        if (part->owner==e->selected[0] && part->part_id==e->selected_part) return part->tree_id;
    }
    return (int)e->selected[0];
}

static void tree_select(xui_widget w, int id, void *u) {
    uid_editor *e = u;
    if (e->syncing || id<=0) return;
    uid_id owner=(uid_id)id;
    int part=0;
    for (int i=0;i<e->outline_part_count;++i) {
        const outline_part *entry=&e->outline_parts[i];
        if (entry->tree_id==id) {
            owner=entry->owner;
            part=entry->part_id;
            break;
        }
    }
    int result=part ? select_outline_part(e,owner,part) : uidEditorSelect(e,owner,0);
    if (result) {
        e->syncing=1;
        (void)xuiTreeViewSetSelected(w,outline_selection(e));
        e->syncing=0;
    } else if (owner!=uidDocumentRoot(e->document)) e->reveal_node=owner;
}
static void value_text(uid_value v, char *out, size_t cap) {
    if (v.kind == UID_STRING)
        snprintf(out, cap, "%s", v.text ? v.text : "");
    else if (v.kind == UID_ARRAY)
        snprintf(out, cap, "编辑…");
    else if (v.kind == UID_BOOL)
        snprintf(out, cap, "%s", v.number ? "true" : "false");
    else if (v.kind == UID_COLOR)
        snprintf(out, cap, "#%08X", (unsigned)v.number);
    else
        snprintf(out, cap, "%.10g", v.number);
}
static int parse_value(int kind, const char *s, uid_value *v) {
    char *end;
    uint32_t color;
    if (!s)
        return UID_INVALID;
    if (kind == UID_STRING) {
        *v = uidString(s);
        return UID_OK;
    }
    if (kind == UID_ARRAY)
        return UID_UNSUPPORTED;
    if (kind == UID_BOOL) {
        if (!strcmp(s, "true") || !strcmp(s, "1"))
            *v = uidBool(1);
        else if (!strcmp(s, "false") || !strcmp(s, "0"))
            *v = uidBool(0);
        else
            return UID_INVALID;
        return UID_OK;
    }
    if (kind == UID_COLOR) {
        if (!uidCommonParseColor(s,&color))
            return UID_INVALID;
        *v = uidColor(color);
        return UID_OK;
    }
    *v = uidNumber(strtod(s, &end));
    while (*end && isspace((unsigned char)*end))
        ++end;
    return end == s || *end || !isfinite(v->number) ? UID_INVALID : UID_OK;
}

enum { SPLIT_TITLE, SPLIT_MODE, SPLIT_WEIGHT, SPLIT_FIXED, SPLIT_MINIMUM, SPLIT_MAXIMUM };
static const uid_choice split_modes[]={{"按比例",UID_SPLIT_GROW},{"固定尺寸",UID_SPLIT_FIXED}};
static const uid_property_desc split_fields[]={
    {.id="pane.title",.name="窗格标题",.initial={UID_STRING,0,""}},
    {.id="pane.mode",.name="尺寸模式",.initial={UID_NUMBER,UID_SPLIT_GROW},.choices=split_modes,.choice_count=2},
    {.id="pane.weight",.name="比例权重",.initial={UID_NUMBER,1}},
    {.id="pane.fixed",.name="固定尺寸 (px)",.initial={UID_NUMBER,96}},
    {.id="pane.min",.name="最小尺寸 (px)",.initial={UID_NUMBER,32}},
    {.id="pane.max",.name="最大尺寸 (px)",.description="0 表示不限。",.initial={UID_NUMBER,0}},
};

static int split_field(const char *key) {
    for (int i=0;i<(int)(sizeof(split_fields)/sizeof(*split_fields));++i)
        if (!strcmp(key,split_fields[i].id)) return i;
    return -1;
}

static uid_value split_field_value(const uid_split_pane *pane, int field) {
    if (field==SPLIT_TITLE) return uidString(pane->title);
    const double numbers[]={pane->mode,pane->weight,pane->fixed,pane->minimum,pane->maximum};
    return uidNumber(numbers[field-SPLIT_MODE]);
}

static int edit_split_field(uid_editor *e, int field, uid_value value, int commit) {
    uid_split_panes panes;
    uid_id owner=e->selected[0];
    int result=uidSplitPanesGet(e->document,owner,&panes,NULL);
    if (result) return result;
    int index=uidSplitPaneIndex(&panes,e->selected_part);
    char *json=NULL;
    if (index<0) result=UID_NOT_FOUND;
    else {
        uid_split_pane *pane=&panes.items[index];
        uid_value previous=split_field_value(pane,field);
        int changed=field==SPLIT_TITLE ? strcmp(previous.text,value.text)!=0 : previous.number!=value.number;
        if (changed) {
            char *title=pane->title;
            switch (field) {
            case SPLIT_TITLE: pane->title=(char *)value.text; break;
            case SPLIT_MODE:
                if (value.number!=UID_SPLIT_GROW && value.number!=UID_SPLIT_FIXED) result=UID_INVALID;
                else pane->mode=(int)value.number;
                break;
            case SPLIT_WEIGHT: pane->weight=value.number; break;
            case SPLIT_FIXED: pane->fixed=value.number; break;
            case SPLIT_MINIMUM: pane->minimum=value.number; break;
            case SPLIT_MAXIMUM: pane->maximum=value.number; break;
            }
            if (!result) result=uidSplitPanesWrite(&panes,&json);
            pane->title=title;
            if (!result && commit) result=uidSetProperty(e->document,owner,"panes",uidArray(json));
        }
    }
    uidFree(json);
    uidSplitPanesClear(&panes);
    if (result==UID_INVALID) uid_fail(e->context,result,"请核对窗格标题和尺寸。最大尺寸为 0 或不小于最小尺寸，权重须大于 0。");
    return result;
}

static int edit_section_title(uid_editor *e, int kind, const char *title) {
    if (strlen(title)>UID_MAX_TEXT) return uid_fail(e->context,UID_LIMIT,"标题过长。");
    uid_sections sections;
    uid_id owner=e->selected[0];
    int result=uidSectionsGet(e->document,owner,kind,&sections);
    if (result) return result;
    int index=uidSectionIndex(&sections,e->selected_part);
    char *json=NULL;
    if (index<0) result=UID_NOT_FOUND;
    else if (strcmp(sections.items[index].title,title)) {
        char *stored=sections.items[index].title;
        sections.items[index].title=(char *)title;
        result=uidSectionsWrite(&sections,kind,&json);
        sections.items[index].title=stored;
        if (!result) result=uidSetProperty(e->document,owner,uidSectionProperty(kind),uidArray(json));
    }
    uidFree(json);
    uidSectionsClear(&sections);
    return result;
}

static int read_dock_windows(const uid_document *doc, uid_id owner, uid_dock_windows *windows) {
    uid_value definition;
    int result=uidGetProperty(doc,owner,"windows",&definition);
    return result ? result : uidDockWindowsRead(definition.text,windows);
}

static int edit_dock_window_title(uid_editor *e, const char *title) {
    uid_dock_windows windows;
    uid_id owner=e->selected[0];
    int result=read_dock_windows(e->document,owner,&windows);
    if (result) return result;
    int index=uidDockWindowIndex(&windows,e->selected_part);
    char *json=NULL;
    if (index<0) result=UID_NOT_FOUND;
    else if (strcmp(windows.items[index].title,title)) {
        char *stored=windows.items[index].title;
        windows.items[index].title=(char *)title;
        result=uidDockWindowsWrite(&windows,&json);
        windows.items[index].title=stored;
        if (!result) result=uidSetProperty(e->document,owner,"windows",uidArray(json));
    }
    uidFree(json);
    uidDockWindowsClear(&windows);
    return result;
}

static int read_table_columns(const uid_document *doc, uid_id owner, uid_table_columns *columns) {
    uid_value definition;
    int result=uidGetProperty(doc,owner,"columns",&definition);
    return result ? result : uidTableColumnsRead(definition.text,columns);
}

static int table_column_index(const uid_table_columns *columns, int id) {
    for (int i=0;i<columns->count;++i)
        if (columns->items[i].id==id) return i;
    return -1;
}

static int update_table_column(uid_editor *e, uid_id owner, uid_table_columns *columns, int index, uid_value value) {
    uid_table_column *column=&columns->items[index];
    char *stored=column->title;
    if (value.kind==UID_STRING) {
        if (!strcmp(stored,value.text)) return UID_OK;
        column->title=(char *)value.text;
    } else {
        if (column->width==value.number) return UID_OK;
        column->width=value.number;
    }
    char *json=NULL;
    int result=uidTableColumnsWrite(columns,&json);
    column->title=stored;
    if (!result) result=uidSetProperty(e->document,owner,"columns",uidArray(json));
    uidFree(json);
    return result;
}

static int edit_table_column(uid_editor *e, uid_id owner, int id, uid_value value) {
    uid_table_columns columns;
    int result=read_table_columns(e->document,owner,&columns);
    if (result) return result;
    int index=table_column_index(&columns,id);
    result=index<0 ? UID_NOT_FOUND : update_table_column(e,owner,&columns,index,value);
    uidTableColumnsClear(&columns);
    return result;
}

static int edit_named_part_title(uid_editor *e, int kind, const char *title) {
    if (kind==OUTLINE_TABLE_COLUMN) return edit_table_column(e,e->selected[0],e->selected_part,uidString(title));
    return kind==OUTLINE_DOCK_WINDOW ? edit_dock_window_title(e,title) : edit_section_title(e,kind,title);
}

static void reset_outline_field(uid_editor *e) {
    int kind=selected_part_kind(e);
    if (kind==OUTLINE_SPLIT_PANE) {
        int field=split_field(e->property);
        if (field>=0) (void)report(e,edit_split_field(e,field,split_fields[field].initial,1));
    } else if (kind==OUTLINE_TABLE_COLUMN && !strcmp(e->property,"member.width")) {
        (void)report(e,edit_table_column(e,e->selected[0],e->selected_part,uidNumber(0)));
    } else if (kind && !strcmp(e->property,"member.title")) {
        (void)report(e,edit_named_part_title(e,kind,""));
    }
}

static int parse_column_width(const char *text, uid_value *width) {
    if (!text || !text[strspn(text," \t\r\n\f\v")]) return UID_INVALID;
    int result=parse_value(UID_NUMBER,text,width);
    if (result) return result;
    return width->number>=0 && width->number<=65536 ? UID_OK : UID_INVALID;
}
static int slot_value(uid_editor *editor,uid_id node,const char *key,const char *text,int *index)
{
    char *end;
    long value=strtol(text,&end,10);
    if (editor->selection_count!=1 || text==end || *end || value<1 || value>INT32_MAX) return UID_INVALID;
    *index=uidLayoutSlotIndexForId(editor->document,node,key,(int)value);
    return *index>=0 ? UID_OK : UID_NOT_FOUND;
}

static int grid_validate_result(xui_widget w, int row, const char *key, const char *s, int type,
                                void *u) {
    uid_editor *e = u;
    uid_node_info n;
    const uid_property_desc *p;
    const uid_event_desc *ev;
    uid_value v;
    int i, r;
    (void)w;
    (void)row;
    (void)type;
    if (e->syncing)
        return XUI_OK;
    if (!e->selection_count)
        return UID_INVALID;
    if (!e->events && is_outline_field(e,key)) {
        int kind=selected_part_kind(e);
        if (kind==OUTLINE_TABLE_COLUMN && !strcmp(key,"member.width")) return parse_column_width(s,&v);
        if (kind!=OUTLINE_SPLIT_PANE) {
            if (strcmp(key,"member.title") || !s) return UID_INVALID;
            return strlen(s)<=UID_MAX_TEXT ? UID_OK : report(e,uid_fail(e->context,UID_LIMIT,"标题过长。"));
        }
        int field=split_field(key);
        if (field<0) return UID_INVALID;
        r=parse_value(split_fields[field].initial.kind,s,&v);
        return r ? r : report(e,edit_split_field(e,field,v,0));
    }
    uidNodeGet(e->document, e->selected[0], &n);
    if (e->events) {
        ev = uidFindEvent(e->context, n.type, key);
        if (!ev || (*s && !uidIdentifierValid(s)))
            return UID_INVALID;
        return *s && e->host.validate_handler ? e->host.validate_handler(ev, s, e->host.user)
                                              : UID_OK;
    }
    if (uidLayoutIsSlot(key)) {
        int index;
        return slot_value(e,n.id,key,s,&index);
    }
    p = uidFindProperty(e->context, n.type, key);
    if (!p)
        return UID_INVALID;
    if ((r = parse_value(p->initial.kind, s, &v)))
        return r;
    for (i = 0; i < e->selection_count; ++i)
        if ((r = uidValidateProperty(e->document, e->selected[i], key, &v)))
            return report(e, r);
    return UID_OK;
}
static int grid_validate(xui_widget w, int row, const char *key, const char *s, int type, void *u) {
    return grid_validate_result(w, row, key, s, type, u) == UID_OK;
}
static void grid_change(xui_widget w, int row, const char *key, const char *s, int type, void *u) {
    uid_editor *e = u;
    uid_node_info n;
    const uid_property_desc *p;
    uid_value v;
    (void)w;
    (void)row;
    (void)type;
    if (e->syncing || !e->selection_count)
        return;
    if (!e->events && is_outline_field(e,key)) {
        int kind=selected_part_kind(e);
        if (kind==OUTLINE_SPLIT_PANE) {
            int field=split_field(key);
            if (field>=0 && !parse_value(split_fields[field].initial.kind,s,&v)) (void)report(e,edit_split_field(e,field,v,1));
        } else if (kind==OUTLINE_TABLE_COLUMN && !strcmp(key,"member.width")) {
            if (!parse_column_width(s,&v)) (void)report(e,edit_table_column(e,e->selected[0],e->selected_part,v));
        } else if (kind && s && !strcmp(key,"member.title")) {
            (void)report(e,edit_named_part_title(e,kind,s));
        }
        return;
    }
    if (grid_validate_result(w, row, key, s, type, u))
        return;
    if (e->events) {
        report(e, uidSetBinding(e->document, e->selected[0], key, s));
        return;
    }
    uidNodeGet(e->document, e->selected[0], &n);
    if (uidLayoutIsSlot(key)) {
        int index, current;
        int result=slot_value(e,n.id,key,s,&index);
        if (!result && uidLayoutSlotIndex(e->document,n.id,key,&current) && index!=current)
            result=uidLayoutMoveSlot(e->document,n.id,key,index);
        (void)report(e,result);
        return;
    }
    p = uidFindProperty(e->context, n.type, key);
    if (p && !parse_value(p->initial.kind, s, &v))
        uidEditorSetSelectionProperty(e, key, v);
}
static void grid_select(xui_widget w, int row, const char *key, void *u) {
    uid_editor *e = u;
    (void)w;
    (void)row;
    if (key) {
        uid_id owner=e->selection_count==1 ? e->selected[0] : 0;
        uid_id padding=padding_side(key)>=0 ? owner : 0, margin=margin_side(key)>=0 ? owner : 0;
        int guide_change=padding!=e->padding_owner || margin!=e->margin_owner;
        e->padding_owner=padding;
        e->margin_owner=margin;
        snprintf(e->property, sizeof(e->property), "%s", key);
        if (guide_change && e->spacing_guides_visible) invalidate(e);
    }
    if (e->edit_text)
        (void)xuiWidgetSetEnabled(e->edit_text, row >= 0 &&
            (e->events ? can_open_event(e,key) : can_edit_text(e,key)));
}
static int grid_action(xui_widget w, int row, const char *key, xui_rect_t rect, void *u) {
    uid_editor *e = u;
    (void)w;
    (void)row;
    (void)rect;
    /* The PropertyGrid has already finished the previous editor when it invokes an action. */
    if (e->events) return can_open_event(e,key) && edit_event(e,e->selected[0],key)==UID_OK;
    return edit_property(e,key,0)==UID_OK;
}
static int grid_add(xui_widget grid, int category, const xui_property_grid_property_t *p) {
    xui_property_desc_t desc = {p->sId,    p->sName,         p->sDescription, p->iType,
                                p->sValue, p->sDefaultValue, p->iFlags};
    int index = xuiPropertyGridAddProperty(grid, category, &desc);
    if (index >= 0 && p->onAction)
        xuiPropertyGridSetAction(grid, index, p->onAction, p->pActionUser);
    if (index>=0 && p->iType==XUI_TABLE_CELL_TYPE_COLOR && uidCommonConfigureRgba(grid,index)!=XUI_OK)
        return UID_ERROR;
    return index;
}
static int grid_choices(xui_widget grid, int index, const uid_property_desc *schema, double value) {
    xui_combobox_item_t options[XUI_PROPERTY_GRID_OPTION_CAPACITY] = {0};
    for (int i = 0; i < schema->choice_count; ++i) {
        options[i].sText = schema->choices[i].name;
        options[i].iValue = schema->choices[i].value;
        options[i].bEnabled = 1;
    }
    xui_table_grid_editor_config_t config = {0};
    config.arrEnumItemData = options;
    config.iEnumItemCount = schema->choice_count;
    config.bEnumUseValue = 1;
    config.iEnumSelectedValue = (int)value;
    return xuiPropertyGridSetEditorConfig(grid, index, &config);
}
static int grid_container_slot(uid_editor *editor,const uid_node_info *child,const uid_property_desc *property)
{
    if (editor->selection_count!=1) return UID_OK;
    uid_layout_slot_choice slots[UID_MAX_DOCK_WINDOWS];
    int current;
    int count=uidLayoutSlotChoices(editor->document,child->id,property->id,slots,&current);
    if (!count) return UID_OK;
    xui_widget grid=editor->grid;
    xui_property_grid_property_t item={.iType=XUI_TABLE_CELL_TYPE_ENUM};
    snprintf(item.sId,sizeof(item.sId),"%s",property->id);
    snprintf(item.sName,sizeof(item.sName),"%s",property->name);
    snprintf(item.sDescription,sizeof(item.sDescription),"选择控件的容器位置，保留局部坐标。");
    if (count>XUI_PROPERTY_GRID_OPTION_CAPACITY) {
        item.iType=XUI_TABLE_CELL_TYPE_CUSTOM;
        item.onAction=grid_action;
        item.pActionUser=editor;
        for (int i=0;i<count;++i)
            if (slots[i].id==current) snprintf(item.sValue,sizeof(item.sValue),"%s",slots[i].label);
    } else {
        snprintf(item.sValue,sizeof(item.sValue),"%d",current);
    }
    int category=xuiPropertyGridFindCategory(grid,property->category);
    if (category<0) category=xuiPropertyGridAddCategory(grid,property->category,property->category,1);
    int index=category>=0 ? grid_add(grid,category,&item) : -1;
    if (index<0) return UID_ERROR;
    if (item.iType==XUI_TABLE_CELL_TYPE_CUSTOM) return UID_OK;
    uid_choice choices[XUI_PROPERTY_GRID_OPTION_CAPACITY];
    for (int i=0;i<count;++i) choices[i]=(uid_choice){slots[i].label,slots[i].id};
    uid_property_desc schema={.choices=choices,.choice_count=count};
    return grid_choices(grid,index,&schema,current);
}

static int needs_full_text(uid_value value) {
    return value.kind == UID_STRING && value.text &&
        (strlen(value.text) >= XUI_PROPERTY_GRID_VALUE_CAPACITY || strpbrk(value.text, "\r\n"));
}

static void initial_caption(const uid_editor *e,const uid_node_info *node,uid_value value,
                            uid_value initial,xui_property_grid_property_t *item) {
    xui_widget widget=uidEditorNodeWidget(e,node->id);
    const char *text=NULL;
    int selected=0;
    if (!strcmp(node->type,"xui.treeView")) {
        const xui_tree_view_node_t *entry=xuiTreeViewGetNodeById(widget,xuiTreeViewGetSelected(widget));
        if (entry) { text=entry->sText; selected=1; }
    } else if (xuiCascaderGetSelectedDepth(widget)>0) {
        text=xuiCascaderGetSelectedText(widget);
        selected=1;
    }
    if (!text || !*text) text=selected ? "（空白节点）" : "未选中";
    size_t length=strcspn(text,"\r\n");
    size_t shown=length<120 ? length : 120;
    while (shown && ((unsigned char)text[shown]&0xc0)==0x80) --shown;
    snprintf(item->sValue,sizeof(item->sValue),"%.*s%s",(int)shown,text,text[shown] ? "…" : "");
    item->sDefaultValue[0]=0;
    if (value.number!=initial.number) item->iFlags|=XUI_PROPERTY_FLAG_DIRTY;
}

static int is_radio_group_option(const uid_document *doc,const uid_node_i *node) {
    if (!node || !uidSelectionMember(node->type)) return 0;
    const uid_node_i *parent=uid_node(doc,node->parent);
    return parent && uidSelectionKind(parent->type)==UID_SELECTION_GROUP;
}

static int native_focus_default(const uid_editor *e,uid_id id,const char *key,uid_value *value) {
    if (strcmp(key,"common.focusable") && strcmp(key,"common.tabStop")) return 0;
    int focusable=!strcmp(key,"common.focusable");
    if (!focusable && is_radio_group_option(e->document,uid_node(e->document,id))) {
        /* The option is eligible by default, even while another option owns the group entry. */
        *value=uidBool(1);
        return 1;
    }
    xui_widget widget=uidCommonFocusWidget(e->document,id,uid_scene_common_widget(e->scene,id));
    if (!widget) return 0;
    /* Design previews use the control defaults for these two flags. */
    *value=uidBool(focusable ? xuiWidgetGetFocusable(widget) : xuiWidgetGetTabStop(widget));
    return 1;
}

static void grid_property_value(const uid_editor *e,uid_id id,const char *key,uid_value *value)
{
    if (!uidLayoutHas(e->document,id,key)) {
        if (native_focus_default(e,id,key,value)) return;
        int side=padding_side(key);
        const uid_node_i *node=side>=0 ? uid_node(e->document,id) : NULL;
        if (node && uidLayoutCanHost(node->type)) {
            uid_layout_hosts hosts=uidXuiLayoutHosts(uidEditorNodeWidget(e,id),node->type);
            xui_widget host=hosts.count>0 ? uidXuiLayoutHostAt(&hosts,0) : NULL;
            if (host) {
                xui_thickness_t pad=xuiWidgetGetLayout(host).tPadding;
                const int values[]={pad.fLeft,pad.fTop,pad.fRight,pad.fBottom};
                *value=uidNumber(values[side]);
                return;
            }
        }
        if (!strncmp(key,"cache.",6) && uidCommonCacheProperty(uid_scene_common_widget(e->scene,id),key,value)) return;
    }
    (void)uidGetProperty(e->document,id,key,value);
}

static int refresh_split_grid(uid_editor *e, const uid_node_info *owner) {
    uid_split_panes panes;
    int result=uidSplitPanesGet(e->document,owner->id,&panes,NULL);
    if (result) return result;
    int selected=uidSplitPaneIndex(&panes,e->selected_part);
    if (selected<0) { uidSplitPanesClear(&panes); return UID_NOT_FOUND; }
    const uid_split_pane *pane=&panes.items[selected];
    char heading[128];
    snprintf(heading,sizeof(heading),"%s · 窗格 %d",owner->name,selected+1);
    (void)xuiLabelSetText(e->heading,heading);
    int category=xuiPropertyGridAddCategory(e->grid,"splitPane","窗格",1);
    for (int i=0;category>=0 && !result && i<(int)(sizeof(split_fields)/sizeof(*split_fields));++i) {
        const uid_property_desc *field=&split_fields[i];
        uid_value value=split_field_value(pane,i);
        xui_property_grid_property_t item={0};
        snprintf(item.sId,sizeof(item.sId),"%s",field->id);
        snprintf(item.sName,sizeof(item.sName),"%s",field->name);
        if (field->description) snprintf(item.sDescription,sizeof(item.sDescription),"%s",field->description);
        value_text(value,item.sValue,sizeof(item.sValue));
        value_text(field->initial,item.sDefaultValue,sizeof(item.sDefaultValue));
        if (i==SPLIT_TITLE && strlen(value.text)>=sizeof(item.sValue)) {
            snprintf(item.sValue,sizeof(item.sValue),"在窗格设置中编辑…");
            item.iFlags=XUI_PROPERTY_FLAG_READONLY;
        }
        item.iType=i==SPLIT_TITLE ? XUI_TABLE_CELL_TYPE_TEXT : i==SPLIT_MODE ? XUI_TABLE_CELL_TYPE_ENUM : XUI_TABLE_CELL_TYPE_FLOAT;
        int index=grid_add(e->grid,category,&item);
        if (index<0 || (i==SPLIT_MODE && grid_choices(e->grid,index,field,value.number)!=XUI_OK)) result=UID_ERROR;
    }
    uidSplitPanesClear(&panes);
    if (category<0 || result) return UID_ERROR;
    xui_property_grid_property_t settings={.sId="panes",.sName="窗格设置",.sValue="编辑…",
        .iType=XUI_TABLE_CELL_TYPE_CUSTOM,.onAction=grid_action,.pActionUser=e};
    return grid_add(e->grid,category,&settings)>=0 ? UID_OK : UID_ERROR;
}

static int named_part_category(uid_editor *e, const uid_node_info *owner, int kind, int selected,
                               const char *caption) {
    const char *label=outline_part_label(kind);
    char heading[128];
    snprintf(heading,sizeof(heading),"%s · %s %d",owner->name,label,selected+1);
    (void)xuiLabelSetText(e->heading,heading);
    int category=xuiPropertyGridAddCategory(e->grid,"member",label,1);
    if (category<0) return category;
    xui_property_grid_property_t title={.sId="member.title",.sName="标题",.iType=XUI_TABLE_CELL_TYPE_TEXT};
    if (strlen(caption)<sizeof(title.sValue))
        snprintf(title.sValue,sizeof(title.sValue),"%s",caption);
    else {
        snprintf(title.sValue,sizeof(title.sValue),"在%s设置中编辑…",label);
        title.iFlags=XUI_PROPERTY_FLAG_READONLY;
    }
    return grid_add(e->grid,category,&title)>=0 ? category : -1;
}

static int add_part_settings(uid_editor *e, int category, int kind) {
    const char *key=kind==OUTLINE_DOCK_WINDOW ? "windows" :
        kind==OUTLINE_TABLE_COLUMN ? "columns" : uidSectionProperty(kind);
    xui_property_grid_property_t settings={.sValue="编辑…",.iType=XUI_TABLE_CELL_TYPE_CUSTOM,
        .onAction=grid_action,.pActionUser=e};
    snprintf(settings.sId,sizeof(settings.sId),"%s",key);
    snprintf(settings.sName,sizeof(settings.sName),"%s设置",outline_part_label(kind));
    return grid_add(e->grid,category,&settings)>=0 ? UID_OK : UID_ERROR;
}

static int add_part_status(uid_editor *e, int category, const char *key, const char *value) {
    xui_property_grid_property_t status={.sName="状态",.iType=XUI_TABLE_CELL_TYPE_TEXT,.iFlags=XUI_PROPERTY_FLAG_READONLY};
    snprintf(status.sId,sizeof(status.sId),"%s",key);
    snprintf(status.sValue,sizeof(status.sValue),"%s",value);
    return grid_add(e->grid,category,&status)>=0 ? UID_OK : UID_ERROR;
}

static int refresh_named_part_grid(uid_editor *e, const uid_node_info *owner, int kind, int selected,
                                   const char *caption, const char *value) {
    int category=named_part_category(e,owner,kind,selected,caption);
    if (category<0) return UID_ERROR;
    int result=add_part_status(e,category,kind==OUTLINE_DOCK_WINDOW ? "member.state" : "member.enabled",value);
    return result ? result : add_part_settings(e,category,kind);
}

static int refresh_section_grid(uid_editor *e, const uid_node_info *owner, int kind) {
    uid_sections sections;
    int result=uidSectionsGet(e->document,owner->id,kind,&sections);
    if (result) return result;
    int selected=uidSectionIndex(&sections,e->selected_part);
    const uid_section *part=selected>=0 ? &sections.items[selected] : NULL;
    result=part ? refresh_named_part_grid(e,owner,kind,selected,part->title,
                 part->enabled ? "已启用" : "已禁用（设计预览）") : UID_NOT_FOUND;
    uidSectionsClear(&sections);
    return result;
}

static int refresh_dock_window_grid(uid_editor *e, const uid_node_info *owner) {
    static const char *const states[]={"停靠","自动隐藏","浮动","隐藏"};
    uid_dock_windows windows;
    int result=read_dock_windows(e->document,owner->id,&windows);
    if (result) return result;
    int selected=uidDockWindowIndex(&windows,e->selected_part);
    const uid_dock_window *part=selected>=0 ? &windows.items[selected] : NULL;
    result=part ? refresh_named_part_grid(e,owner,OUTLINE_DOCK_WINDOW,selected,part->title,states[part->state]) : UID_NOT_FOUND;
    uidDockWindowsClear(&windows);
    return result;
}

static int refresh_table_column_grid(uid_editor *e, const uid_node_info *owner) {
    uid_table_columns columns;
    int result=read_table_columns(e->document,owner->id,&columns);
    if (result) return result;
    int selected=table_column_index(&columns,e->selected_part);
    if (selected<0) { uidTableColumnsClear(&columns); return UID_NOT_FOUND; }
    const uid_table_column *column=&columns.items[selected];
    int category=named_part_category(e,owner,OUTLINE_TABLE_COLUMN,selected,column->title);
    xui_property_grid_property_t width={.sId="member.width",.sName="列宽 (px)",
        .sDescription="0 使用默认列宽。显示宽度受该列的最小和最大列宽限制。",
        .sDefaultValue="0",.iType=XUI_TABLE_CELL_TYPE_FLOAT};
    snprintf(width.sValue,sizeof(width.sValue),"%.17g",column->width);
    int index=category<0 ? -1 : grid_add(e->grid,category,&width);
    xui_table_grid_editor_config_t config={.fMin=0,.fMax=65536,.fStep=0.5f,.iPrecision=6};
    if (index<0 || xuiPropertyGridSetEditorConfig(e->grid,index,&config)!=XUI_OK) result=UID_ERROR;
    if (!result) result=add_part_status(e,category,"member.state",column->hidden ? "隐藏" : "可见");
    if (!result) result=add_part_settings(e,category,OUTLINE_TABLE_COLUMN);
    uidTableColumnsClear(&columns);
    return result;
}

static int refresh_grid(uid_editor *e) {
    uid_node_info n, other;
    const uid_control_desc *d;
    const uid_property_desc *p, *op;
    uid_value v, ov;
    xui_property_grid_property_t item;
    uid_binding binding;
    int i, j, cat, mixed, common;
    char heading[128], a[UID_MAX_TEXT + 1], b[UID_MAX_TEXT + 1];
    uidNodeGet(e->document, e->selected[0], &n);
    d = uidFindControl(e->context, n.type);
    snprintf(heading, sizeof(heading), "%s%s", n.name,
             e->selection_count > 1 ? "  (multiple)" : "");
    xuiLabelSetText(e->heading, heading);
    xuiPropertyGridClear(e->grid);
    if (e->edit_text) {
        const char *label=e->events ? "打开事件" : "编辑全文";
        if (strcmp(xuiButtonGetText(e->edit_text),label)) (void)xuiButtonSetText(e->edit_text,label);
        (void)xuiWidgetSetEnabled(e->edit_text,0);
    }
    if (!d)
        return UID_OK;
    if (e->events) {
        cat = xuiPropertyGridAddCategory(e->grid,"events","事件处理函数",1);
        for (i = 0; i < d->event_count; ++i) {
            memset(&item, 0, sizeof(item));
            snprintf(item.sId, sizeof(item.sId), "%s", d->events[i].id);
            snprintf(item.sName, sizeof(item.sName), "%s", d->events[i].name);
            snprintf(item.sDescription, sizeof(item.sDescription), "%s", d->events[i].description);
            uidGetBinding(e->document, n.id, d->events[i].id, &binding);
            snprintf(item.sValue, sizeof(item.sValue), "%s", binding.handler);
            item.iType = XUI_TABLE_CELL_TYPE_TEXT;
            item.onAction = grid_action;
            item.pActionUser = e;
            if (e->selection_count > 1)
                item.iFlags = XUI_PROPERTY_FLAG_READONLY;
            grid_add(e->grid, cat, &item);
        }
        return UID_OK;
    }
    int part_kind=selected_part_kind(e);
    if (part_kind==OUTLINE_SPLIT_PANE) return refresh_split_grid(e,&n);
    if (part_kind==OUTLINE_DOCK_WINDOW) return refresh_dock_window_grid(e,&n);
    if (part_kind==OUTLINE_TABLE_COLUMN) {
        int result=refresh_table_column_grid(e,&n);
        if (result) return result;
    } else if (part_kind) return refresh_section_grid(e,&n,part_kind);
    for (i = 0; i < d->property_count; ++i) {
        p = &d->properties[i];
        if ((p->flags & UID_HIDDEN) || (part_kind==OUTLINE_TABLE_COLUMN && !strcmp(p->id,"columns")) ||
            (!strcmp(p->id,"event.onClick") && !uidLayoutHas(e->document,n.id,p->id)))
            continue;
        if (uidLayoutIsSlot(p->id)) {
            int result=grid_container_slot(e,&n,p);
            if (result) return result;
            continue;
        }
        if (!uidLayoutVisible(e->document,n.id,p->id)) continue;
        grid_property_value(e,n.id,p->id,&v);
        /* Preview forms can edit one control while shared selections keep the scalar editor. */
        int table_picker=uidTableSelectionProperty(p->id) &&
            (!strcmp(n.type,"xui.tableView") || !strcmp(n.type,"xui.tableGrid"));
        int joystick_axis=!strcmp(n.type,"xui.virtualJoystick") &&
            (!strcmp(p->id,"value.x") || !strcmp(p->id,"value.y"));
        int custom = (p->flags & UID_CUSTOM_EDITOR) &&
            (e->selection_count == 1 || (strncmp(p->id, "viewport.", 9) && !table_picker && !joystick_axis));
        int batch=batch_scalar(e,p) && !(p->flags & UID_READONLY);
        int full_text = needs_full_text(v);
        int padding=padding_side(p->id)>=0;
        int authored_padding=padding && uidLayoutHas(e->document,n.id,p->id);
        value_text(v, a, sizeof(a));
        mixed = 0;
        common = 1;
        for (j = 1; j < e->selection_count; ++j) {
            uidNodeGet(e->document, e->selected[j], &other);
            op = uidFindProperty(e->context, other.type, p->id);
            if (!op || !uidLayoutVisible(e->document,other.id,p->id) ||
                op->initial.kind != p->initial.kind || !(p->flags & UID_MULTIEDIT) ||
                !(op->flags & UID_MULTIEDIT)) {
                common = 0;
                break;
            }
            grid_property_value(e,other.id,p->id,&ov);
            if (padding && uidLayoutHas(e->document,other.id,p->id)) authored_padding=1;
            full_text |= needs_full_text(ov);
            batch &= !(op->flags & (UID_READONLY | UID_HIDDEN));
            value_text(ov, b, sizeof(b));
            if ((v.kind==UID_STRING || v.kind==UID_ARRAY) ? strcmp(a,b) : v.number!=ov.number)
                mixed = 1;
        }
        if (!common)
            continue;
        batch &= mixed;
        int expanded_text = full_text && !custom && can_edit_text(e, p->id);
        cat = xuiPropertyGridFindCategory(e->grid, p->category);
        if (cat < 0)
            cat = xuiPropertyGridAddCategory(e->grid, p->category, p->category, 1);
        memset(&item, 0, sizeof(item));
        snprintf(item.sId, sizeof(item.sId), "%s", p->id);
        snprintf(item.sName, sizeof(item.sName), "%s", p->name);
        snprintf(item.sDescription, sizeof(item.sDescription), "%s%s", p->description,
                 mixed ? " 所选控件的值不同，编辑后可应用到整个选择。" : "");
        snprintf(item.sValue, sizeof(item.sValue), "%.*s", (int)sizeof(item.sValue) - 1,
                 mixed ? "" : a);
        if (full_text && (custom || expanded_text)) {
            snprintf(item.sValue, sizeof(item.sValue), "%s", mixed ? "多个值…" : "编辑…");
        } else if (strlen(a) >= sizeof(item.sValue)) {
            item.iFlags |= XUI_PROPERTY_FLAG_READONLY;
            snprintf(item.sDescription, sizeof(item.sDescription),
                     "Long value is preserved. Edit through the host property API.");
        }
        uid_value initial=p->initial;
        (void)native_focus_default(e,n.id,p->id,&initial);
        value_text(initial, b, sizeof(b));
        if (padding) {
            b[0]=0;
            if (authored_padding) item.iFlags|=XUI_PROPERTY_FLAG_DIRTY;
            snprintf(item.sDescription,sizeof(item.sDescription),"%s%s",
                     "选中这一行，按住 Alt 拖动画布辅助线。重置可恢复控件默认值。",
                     mixed ? " 当前所选控件的值不同。" : "");
        }
        if (margin_side(p->id)>=0 && n.parent && e->selection_count==1)
            snprintf(item.sDescription,sizeof(item.sDescription),
                     "选中这一行，按住 Alt 拖动控件边缘。向控件内侧拖动可增加外边距。");
        if (uidLayoutAxis(p->id)>=0 || uidCommonRowsKind(p->id)>=0 || !strcmp(p->id,"data.statePatches") ||
            !strcmp(p->id,"data.decorations") || !strcmp(p->id,"data.menuTitles")) {
            snprintf(item.sValue,sizeof(item.sValue),"%s","配置…");
            snprintf(b,sizeof(b),"%s","配置…");
        }
        if (custom && uidInputKind(n.type)==UID_INPUT_SINGLE && !strcmp(p->id,"value.selectionStart")) {
            const char *caption="默认光标";
            if (uidLayoutHas(e->document,n.id,"value.selectionStart") || uidLayoutHas(e->document,n.id,"value.selectionEnd"))
                caption=xuiInputHasSelection(uidEditorNodeWidget(e,n.id)) ? "选中文字" : "已定位光标";
            snprintf(item.sValue,sizeof(item.sValue),"%s",caption);
            snprintf(b,sizeof(b),"默认光标");
        }
        snprintf(item.sDefaultValue, sizeof(item.sDefaultValue), "%.*s",
                 (int)sizeof(item.sDefaultValue) - 1, b);
        if (initial_property(&n,p->id)) initial_caption(e,&n,v,p->initial,&item);
        if (batch) snprintf(item.sValue,sizeof(item.sValue),"多个值…");
        item.bAutoDirty = 1;
        item.iType = mixed                           ? XUI_TABLE_CELL_TYPE_TEXT
                     : p->initial.kind == UID_STRING || p->initial.kind == UID_ARRAY ? XUI_TABLE_CELL_TYPE_TEXT
                     : p->initial.kind == UID_BOOL   ? XUI_TABLE_CELL_TYPE_BOOL
                     : p->initial.kind == UID_COLOR  ? XUI_TABLE_CELL_TYPE_COLOR
                     : (p->flags & UID_INTEGER) ? uidCommonIntegerEditor(p->minimum,p->maximum)
                                                : XUI_TABLE_CELL_TYPE_FLOAT;
        if (p->flags & UID_READONLY)
            item.iFlags |= XUI_PROPERTY_FLAG_READONLY;
        if (custom || expanded_text || batch) {
            item.iType = XUI_TABLE_CELL_TYPE_CUSTOM;
            item.onAction = grid_action;
            item.pActionUser = e;
        } else if (!mixed && p->choice_count) {
            item.iType = XUI_TABLE_CELL_TYPE_ENUM;
        }
        int index = grid_add(e->grid, cat, &item);
        if (index < 0) return UID_ERROR;
        if (item.iType == XUI_TABLE_CELL_TYPE_ENUM && grid_choices(e->grid, index, p, v.number) != XUI_OK)
            return UID_ERROR;
    }
    return UID_OK;
}
static int excluded_from_drop(const uid_editor *e, uid_id id, uid_id moving) {
    if (!moving) return 0;
    if (e->selection_count>1 && selected(e,moving))
        return selected(e,id) || selected_ancestor(e,id);
    for (const uid_node_i *node=uid_node(e->document,id);node;node=uid_node(e->document,node->parent))
        if (node->id==moving) return 1;
    return 0;
}

static int widget_depth(xui_widget widget) {
    int depth = 0;
    for (; widget; widget = xuiWidgetGetParent(widget)) ++depth;
    return depth;
}

static int paints_above(xui_widget candidate, xui_widget current) {
    int candidate_depth = widget_depth(candidate);
    int current_depth = widget_depth(current);
    int depth_difference = candidate_depth - current_depth;
    for (; candidate_depth > current_depth; --candidate_depth)
        candidate = xuiWidgetGetParent(candidate);
    for (; current_depth > candidate_depth; --current_depth)
        current = xuiWidgetGetParent(current);
    if (candidate == current)
        return depth_difference > 0;

    /* XUI paints siblings by layer, Z index, then child order. Compare
       the two branches under their common parent before their descendants. */
    while (xuiWidgetGetParent(candidate) != xuiWidgetGetParent(current)) {
        candidate = xuiWidgetGetParent(candidate);
        current = xuiWidgetGetParent(current);
    }
    int candidate_layer, candidate_z, current_layer, current_z;
    if (xuiWidgetGetLayer(candidate, &candidate_layer, &candidate_z) != XUI_OK ||
        xuiWidgetGetLayer(current, &current_layer, &current_z) != XUI_OK)
        return 0;
    if (candidate_layer != current_layer) return candidate_layer > current_layer;
    if (candidate_z != current_z) return candidate_z > current_z;
    for (xui_widget sibling = xuiWidgetGetNextSibling(current); sibling;
         sibling = xuiWidgetGetNextSibling(sibling))
        if (sibling == candidate) return 1;
    return 0;
}

static xui_dock_window_info_t raised_dock_window_at(xui_widget dock,float x,float y,int include_auto_hide) {
    xui_dock_window_info_t front={0};
    for (int i=0;i<xuiDockPanelGetWindowCount(dock);++i) {
        xui_dock_window_info_t info={.iSize=sizeof(info)};
        if (xuiDockPanelGetWindowInfo(dock,i,&info)!=XUI_OK ||
            (info.iState!=XUI_DOCK_PANEL_WINDOW_FLOATING &&
             !(include_auto_hide && info.iState==XUI_DOCK_PANEL_WINDOW_AUTO_HIDE)) ||
            !visible_at(info.pHostWidget,x,y)) continue;
        if (!front.pHostWidget || paints_above(info.pHostWidget,front.pHostWidget)) front=info;
    }
    return front;
}

static xui_widget canvas_menu(xui_widget owner) {
    xui_widget child=xuiWidgetGetFirstChild(owner);
    return child && xuiWidgetGetType(child)==xuiMenuGetType(xuiWidgetGetContext(child)) ? child : NULL;
}

static int canvas_menu_row(xui_widget widget,int title,float x,float y) {
    if (!visible_at(widget,x,y)) return -1;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    int count=title ? xuiMenuBarGetItemCount(widget) : xuiMenuGetItemCount(widget);
    for (int i=0;i<count;++i) {
        xui_rect_t row=title ? xuiMenuBarGetItemRect(widget,i) : xuiMenuGetItemRect(widget,i);
        if (contains_positive(row,x-bounds.fX,y-bounds.fY)) return i;
    }
    return -1;
}

static uid_id hit(uid_editor *e, float x, float y, int container, uid_id excluded) {
    int i;
    uid_id result=0;
    xui_widget top = NULL;
    uid_node_info n;
    const uid_control_desc *d;
    for (i = uidNodeCount(e->document) - 1; i >= 0; --i) {
        uidNodeAt(e->document, i, &n);
        d = uidFindControl(e->context, n.type);
        if (container && (!d || !(d->flags & UID_CONTAINER)))
            continue;
        xui_widget w = uidEditorNodeWidget(e, n.id);
        if (!strcmp(n.type,"xui.dockPanel")) {
            xui_dock_window_info_t raised=raised_dock_window_at(w,x,y,1);
            if (raised.pHostWidget) w=raised.pHostWidget;
        } else if (!container && uidMenuKind(n.type)) {
            xui_widget menu=canvas_menu(w);
            if (visible_at(menu,x,y)) w=menu;
        }
        if (visible_at(w,x,y) && !excluded_from_drop(e,n.id,excluded) && (!top || paints_above(w, top))) {
            result = n.id;
            top = w;
        }
    }
    return result ? result : uidDocumentRoot(e->document);
}
static int section_count(xui_widget widget,int kind)
{
    if (kind==UID_SECTION_CAROUSEL) return xuiCarouselGetPageCount(widget);
    return kind==UID_SECTION_TABS ? xuiTabsGetItemCount(widget) : xuiAccordionGetSectionCount(widget);
}

static xui_widget section_client(xui_widget widget,int kind,int index)
{
    if (kind==UID_SECTION_CAROUSEL) return xuiCarouselGetPageWidget(widget,index);
    return kind==UID_SECTION_TABS ? xuiTabsGetPageWidget(widget,index) : xuiAccordionGetClientWidget(widget,index);
}

static int section_index_for_id(xui_widget widget, int kind, int id) {
    for (int i=0, count=section_count(widget,kind);i<count;++i) {
        xui_widget client=section_client(widget,kind,i);
        if ((intptr_t)xuiWidgetGetUserData(client)==id) return i;
    }
    return -1;
}

static int tab_scroll_direction(xui_widget widget, float x, float y) {
    if (contains_positive(xuiTabsGetScrollBackwardRect(widget),x,y)) return -1;
    if (contains_positive(xuiTabsGetScrollForwardRect(widget),x,y)) return 1;
    return 0;
}

static int section_header_index(xui_widget widget, int kind, float x, float y) {
    int tabs=kind==UID_SECTION_TABS;
    if (tabs && (!contains_positive(xuiTabsGetTabBarRect(widget),x,y) || tab_scroll_direction(widget,x,y)))
        return -1;
    for (int i=0,count=section_count(widget,kind);i<count;++i) {
        xui_rect_t rect=tabs ? xuiTabsGetTabRect(widget,i) : xuiAccordionGetHeaderRect(widget,i);
        if (contains_positive(rect,x,y)) return i;
    }
    return -1;
}

typedef struct section_drop_target {
    uid_id owner;
    int kind, member, index;
    xui_widget widget;
    xui_rect_t indicator;
} section_drop_target;

static int dock_index_for_id(xui_widget dock, int id) {
    if (!dock || id<=0) return -1;
    for (int i=0;i<xuiDockPanelGetWindowCount(dock);++i)
        if ((intptr_t)xuiDockPanelGetWindowUserData(dock,i)==id) return i;
    return -1;
}

static section_drop_target section_drop_header(uid_editor *e, float x, float y, uid_id dragged) {
    uid_id owner=hit(e,x,y,0,dragged);
    for (const uid_node_i *node=uid_node(e->document,owner);node;node=uid_node(e->document,node->parent)) {
        int kind=uidSectionKind(node->type);
        int carousel=kind==UID_SECTION_CAROUSEL;
        int dock=dragged && !strcmp(node->type,"xui.dockPanel");
        if (!carousel && (node->id!=owner || (!dock && kind!=UID_SECTION_TABS && kind!=UID_SECTION_ACCORDION))) continue;
        xui_widget widget=uidEditorNodeWidget(e,node->id);
        if (!visible_at(widget,x,y)) continue;
        xui_rect_t world=xuiWidgetGetWorldRect(widget),indicator={0};
        if (dock) {
            xui_dock_hit_t target={.iSize=sizeof(target)};
            if (xuiDockPanelHitTest(widget,x-world.fX,y-world.fY,&target)==XUI_OK &&
                (target.iType==XUI_DOCK_PANEL_HIT_PANE_TAB || target.iType==XUI_DOCK_PANEL_HIT_PANE_TAB_CLOSE ||
                 target.iType==XUI_DOCK_PANEL_HIT_AUTO_HIDE)) {
                int member=(int)(intptr_t)xuiDockPanelGetWindowUserData(widget,target.iWindow);
                if (member>0) return (section_drop_target){node->id,OUTLINE_DOCK_WINDOW,member,target.iWindow,widget,target.tRect};
            }
            continue;
        }
        int index=carousel ? uidCarouselIndicatorAt(widget,x-world.fX,y-world.fY,&indicator) :
            section_header_index(widget,kind,x-world.fX,y-world.fY);
        if (index<0) continue;
        int member=(int)(intptr_t)xuiWidgetGetUserData(section_client(widget,kind,index));
        if (member>0) return (section_drop_target){node->id,kind,member,index,widget,indicator};
    }
    return (section_drop_target){0};
}

static int section_reorder_target(uid_editor *e, float x, float y, xui_rect_t *guide) {
    section_drop_target target=section_drop_header(e,x,y,0);
    if (!target.member || target.owner!=e->drag_parent) return -1;
    int source=section_index_for_id(target.widget,target.kind,e->drag_row);
    if (source<0) return -1;
    int tabs=target.kind==UID_SECTION_TABS;
    int carousel=target.kind==UID_SECTION_CAROUSEL;
    xui_rect_t world=xuiWidgetGetWorldRect(target.widget);
    if (tabs && contains_positive(xuiTabsGetOverflowRect(target.widget),x-world.fX,y-world.fY)) return -1;
    xui_rect_t rect=carousel ? target.indicator : tabs ? xuiTabsGetTabRect(target.widget,target.index) :
        xuiAccordionGetHeaderRect(target.widget,target.index);
    rect.fX+=world.fX;
    rect.fY+=world.fY;
    rect=intersect_rect(rect,visible_rect(target.widget));
    if (rect.fW<=0 || rect.fH<=0 || (!carousel && !contains_positive(rect,x,y))) return -1;
    int sideways=carousel || (tabs && xuiTabsGetPlacement(target.widget)<XUI_TABS_PLACEMENT_LEFT);
    int after=sideways ? x>=rect.fX+rect.fW/2.0f : y>=rect.fY+rect.fH/2.0f;
    int destination=target.index+after;
    if (source<destination) --destination;
    if (source==destination) return -1;
    if (guide) {
        if (sideways) {
            int width=rect.fW<2 ? rect.fW : 2;
            if (after) rect.fX+=rect.fW-width;
            rect.fW=width;
        } else {
            int height=rect.fH<2 ? rect.fH : 2;
            if (after) rect.fY+=rect.fH-height;
            rect.fH=height;
        }
        *guide=rect;
    }
    return destination;
}

static int begin_section_reorder(uid_editor *e, const xui_event_t *event) {
    section_drop_target source=section_drop_header(e,event->fX,event->fY,0);
    if (!source.member) return 0;
    if (section_count(source.widget,source.kind)>1 &&
        xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,e->overlay)==XUI_OK) {
        e->drag=DRAG_SECTION_ROW;
        e->drag_parent=source.owner;
        e->drag_row=source.member;
        e->collection_revision=uidDocumentRevision(e->document);
        e->collection_pointer=event->iPointerId;
        e->collection_pointer_type=event->iPointerType;
        invalidate(e);
    }
    return 1;
}

static int reorder_sections(uid_editor *e, float x, float y) {
    int destination=section_reorder_target(e,x,y,NULL);
    const uid_node_i *owner=uid_node(e->document,e->drag_parent);
    if (!owner || destination<0) return UID_OK;
    uid_id id=owner->id;
    int kind=uidSectionKind(owner->type);
    uid_sections sections;
    int result=uidSectionsGet(e->document,id,kind,&sections);
    if (result!=UID_OK) return result;
    int source=uidSectionIndex(&sections,e->drag_row);
    if (source>=0 && destination<sections.count && source!=destination) {
        const char *startup_key=kind==UID_SECTION_CAROUSEL ? "data.current" : "data.selected";
        int startup=kind==UID_SECTION_ACCORDION ? -1 : (int)uid_num(e->document,id,startup_key,0);
        int startup_index=kind==UID_SECTION_CAROUSEL && startup>=sections.count ? sections.count-1 : startup;
        int startup_id=startup_index>=0 && startup_index<sections.count ? sections.items[startup_index].id : 0;
        uid_section moved=sections.items[source];
        if (source<destination)
            memmove(&sections.items[source],&sections.items[source+1],(size_t)(destination-source)*sizeof(moved));
        else
            memmove(&sections.items[destination+1],&sections.items[destination],(size_t)(source-destination)*sizeof(moved));
        sections.items[destination]=moved;
        int next=startup_id ? uidSectionIndex(&sections,startup_id) : startup;
        char *json=NULL;
        result=uidSectionsWrite(&sections,kind,&json);
        uid_change changes[]={{id,uidSectionProperty(kind),uidArray(json)},{id,startup_key,uidNumber(next)}};
        if (result==UID_OK) result=uidSetProperties(e->document,changes,next==startup ? 1 : 2);
        uidFree(json);
        if (result==UID_OK) (void)select_outline_part(e,id,e->drag_row);
    }
    uidSectionsClear(&sections);
    return result;
}

static int apply_section_drop_preview(xui_widget widget, const section_drop_preview *preview) {
    if (!widget) return XUI_OK;
    if (preview->kind==OUTLINE_DOCK_WINDOW) {
        int index=preview->count ? dock_index_for_id(widget,preview->members[0]) : -1;
        xui_dock_window_info_t info={.iSize=sizeof(info)};
        if (index<0 || xuiDockPanelGetWindowInfo(widget,index,&info)!=XUI_OK) return XUI_OK;
        if (info.iState==XUI_DOCK_PANEL_WINDOW_AUTO_HIDE)
            return xuiDockPanelExpandAutoHideWindow(widget,index);
        if (info.iState==XUI_DOCK_PANEL_WINDOW_DOCKED)
            return xuiDockPanelSetPaneActiveWindow(widget,info.iPane,index);
        return XUI_OK;
    }
    for (int i=0;i<preview->count;++i) {
        int index=section_index_for_id(widget,preview->kind,preview->members[i]);
        if (index<0) continue;
        if (preview->kind==UID_SECTION_CAROUSEL) return xuiCarouselSetCurrent(widget,index,0);
        if (preview->kind==UID_SECTION_TABS) {
            int result=xuiTabsGetSelected(widget)==index ? XUI_OK : xuiTabsSetSelected(widget,index);
            /* Keep the hovered tab under the pointer, including when it is partly clipped. */
            return result==XUI_OK ? xuiTabsSetScroll(widget,preview->tab_scroll) : result;
        }
        if (!xuiAccordionIsExpanded(widget,index)) {
            int result=xuiAccordionSetExpanded(widget,index,1);
            if (result) return result;
        }
    }
    return XUI_OK;
}

static int track_section_drop(uid_editor *e, uid_id dragged, float x, float y) {
    section_drop_target target=section_drop_header(e,x,y,dragged);
    if (!target.member) return XUI_OK;
    int tabs=target.kind==UID_SECTION_TABS;
    int carousel=target.kind==UID_SECTION_CAROUSEL;
    int dock=target.kind==OUTLINE_DOCK_WINDOW;
    if (dock) {
        xui_dock_window_info_t info={.iSize=sizeof(info)};
        if (xuiDockPanelGetWindowInfo(target.widget,target.index,&info)!=XUI_OK) return UID_INVALID;
        if (info.iState==XUI_DOCK_PANEL_WINDOW_AUTO_HIDE ?
            xuiDockPanelGetAutoHideExpandedWindow(target.widget)==target.index :
            xuiDockPanelGetPaneActiveWindow(target.widget,info.iPane)==target.index) return XUI_OK;
    } else {
        if (tabs ? xuiTabsGetSelected(target.widget)==target.index : carousel ? xuiCarouselGetCurrent(target.widget)==target.index :
            xuiAccordionIsExpanded(target.widget,target.index)) return XUI_OK;
        uid_sections sections;
        int result=uidSectionsGet(e->document,target.owner,target.kind,&sections);
        if (result) return result;
        int index=uidSectionIndex(&sections,target.member);
        int enabled=index>=0 && sections.items[index].enabled;
        uidSectionsClear(&sections);
        if (!enabled) return XUI_OK;
    }

    int owner_index=0;
    while (owner_index<e->drop_preview_count && e->drop_previews[owner_index].owner!=target.owner) ++owner_index;
    section_drop_preview *preview=&e->drop_previews[owner_index];
    if (owner_index==e->drop_preview_count) {
        if (owner_index==UID_MAX_NODES) return UID_INVALID;
        *preview=(section_drop_preview){.owner=target.owner,.kind=target.kind};
        ++e->drop_preview_count;
    }
    if (tabs || carousel || dock || xuiAccordionGetMode(target.widget)==XUI_ACCORDION_MODE_SINGLE) preview->count=0;
    if (tabs) preview->tab_scroll=xuiTabsGetScroll(target.widget);
    if (preview->count==UID_MAX_ACCORDION_SECTIONS) return UID_INVALID;
    preview->members[preview->count++]=target.member;
    int result=apply_section_drop_preview(target.widget,preview);
    return result==XUI_OK ? xuiLayout(e->host.xui) : result;
}

static xui_rect_t section_drop_guide(uid_editor *e) {
    uid_id dragged=e->drag==DRAG_LAYOUT_CHILD ? e->arranged_child.node : e->selected[0];
    float x=e->current_x,y=e->current_y;
    section_drop_target header=section_drop_header(e,x,y,dragged);
    for (int i=e->drop_preview_count-1;i>=0;--i) {
        const section_drop_preview *preview=&e->drop_previews[i];
        xui_widget widget=uidEditorNodeWidget(e,preview->owner);
        if (!widget) continue;
        for (int j=preview->count-1;j>=0;--j) {
            int member=preview->members[j];
            int dock=preview->kind==OUTLINE_DOCK_WINDOW;
            int index=dock ? dock_index_for_id(widget,member) : section_index_for_id(widget,preview->kind,member);
            if (index<0) continue;
            xui_widget client=dock ? xuiDockPanelGetWindowClient(widget,index) : section_client(widget,preview->kind,index);
            xui_rect_t rect=visible_rect(client);
            if (contains_positive(rect,x,y) || (header.owner==preview->owner && header.member==member)) return rect;
        }
    }
    return (xui_rect_t){0};
}

static xui_widget outline_part_widget(const uid_editor *e, xui_widget owner) {
    if (!owner || !e->selected_part) return NULL;
    int kind=selected_part_kind(e);
    if (kind==OUTLINE_SPLIT_PANE) return split_pane_widget(owner,e->selected_part);
    if (kind==OUTLINE_DOCK_WINDOW) {
        int index=dock_index_for_id(owner,e->selected_part);
        return index>=0 ? xuiDockPanelGetWindowClient(owner,index) : NULL;
    }
    if (kind<=0) return NULL;
    int index=section_index_for_id(owner,kind,e->selected_part);
    if (index<0) return NULL;
    if (kind==UID_SECTION_CAROUSEL) return xuiCarouselGetPageWidget(owner,index);
    return kind==UID_SECTION_TABS ? xuiTabsGetButtonWidget(owner,index) : xuiAccordionGetHeaderWidget(owner,index);
}

static const char *split_slot_name(uid_editor *e, int pane_id) {
    if (pane_id<=0) return NULL;
    snprintf(e->drag_slot_text,sizeof(e->drag_slot_text),"pane%d",pane_id);
    return e->drag_slot_text;
}

static const char *section_slot_name(uid_editor *e, int id) {
    if (id<=0) return NULL;
    snprintf(e->drag_slot_text,sizeof(e->drag_slot_text),"section_%d",id);
    return e->drag_slot_text;
}

static const char *dock_slot_name(uid_editor *e, int id) {
    if (id<=0) return NULL;
    snprintf(e->drag_slot_text,sizeof(e->drag_slot_text),"window_%d",id);
    return e->drag_slot_text;
}

static const char *drop_slot(uid_editor *e,uid_id parent,float x,float y,int *raised_window) {
    uid_node_info node;
    if (uidNodeGet(e->document, parent, &node) != UID_OK)
        return NULL;
    xui_widget frame = uid_scroll_frame(uidEditorNodeWidget(e,parent));
    if (frame) return visible_at(xuiScrollFrameGetViewportWidget(frame),x,y) ? "content" : NULL;
    if (!strcmp(node.type,"xui.window"))
        return visible_at(xuiWindowGetClientWidget(uidEditorNodeWidget(e,parent)),x,y) ? "content" : NULL;
    int kind=uidSectionKind(node.type);
    if (kind) {
        xui_widget widget=uidEditorNodeWidget(e,parent);
        int count=section_count(widget,kind);
        for (int i=0; i<count; ++i) {
            xui_widget client=section_client(widget,kind,i);
            if (!visible_at(client,x,y)) continue;
            return section_slot_name(e,(int)(intptr_t)xuiWidgetGetUserData(client));
        }
        return NULL;
    }
    if (!strcmp(node.type, "xui.dockPanel")) {
        xui_widget dock = uidEditorNodeWidget(e, parent);
        xui_dock_window_info_t raised=raised_dock_window_at(dock,x,y,1);
        if (raised.pHostWidget) {
            *raised_window=1;
            return dock_slot_name(e,(int)(intptr_t)raised.pUser);
        }
        for (int window = 0; window < xuiDockPanelGetWindowCount(dock); ++window) {
            xui_widget client = xuiDockPanelGetWindowClient(dock, window);
            if (visible_at(client,x,y)) return dock_slot_name(e,(int)(intptr_t)xuiDockPanelGetWindowUserData(dock,window));
        }
        return NULL;
    }
    if (strcmp(node.type, "xui.splitLayout"))
        return "content";
    xui_widget split = uidEditorNodeWidget(e, parent);
    for (int i = 0; split && i < xuiSplitLayoutGetPaneCount(split); ++i) {
        xui_widget pane = xuiSplitLayoutGetPaneWidget(split, i);
        if (!visible_at(pane,x,y)) continue;
        return split_slot_name(e,(int)(intptr_t)xuiWidgetGetUserData(pane));
    }
    return NULL;
}

static int scroll_tab_strip(uid_editor *e, uid_id id, xui_widget widget, float delta) {
    double before=xuiTabsGetScroll(widget);
    double offset=fmin(xuiTabsGetMaxScroll(widget),fmax(0,before+delta));
    if (offset==before) return 0;
    report(e,uidSetProperty(e->document,id,"value.scrollX",uidNumber(offset/e->zoom)));
    return 1;
}

static int bar_item(uid_editor *e, uid_id id, xui_widget widget, int kind, float x, float y) {
    int toolbar=kind==UID_BAR_TOOLBAR;
    int index=toolbar ? xuiToolbarGetItemAt(widget,x,y) : xuiStatusBarGetItemAt(widget,x,y);
    if (index<0 || uidEditorFlushPendingEdits(e)!=UID_OK) return 0;
    uid_value value;
    if (uidGetProperty(e->document,id,"data.items",&value)!=UID_OK) return 0;
    uid_bar_items items;
    if (uidBarItemsRead(value.text,kind,&items)!=UID_OK) return 0;
    int handled=0;
    if (index<items.count && items.items[index].enabled && items.items[index].type!=2) {
        uid_change changes[2]={{id,"data.hoverIndex",uidNumber(index)}};
        char *json=NULL;
        int result=UID_OK, count=1;
        if (toolbar && items.items[index].type==XUI_TOOLBAR_ITEM_TOGGLE) {
            items.items[index].flag=!items.items[index].flag;
            result=uidBarItemsWrite(&items,kind,&json);
            changes[count++]=(uid_change){id,"data.items",uidArray(json)};
        }
        if (!result) result=uidSetProperties(e->document,changes,count);
        uidFree(json);
        report(e,result);
        handled=1;
    }
    uidBarItemsClear(&items);
    return handled;
}

static int toast_canvas_hit(uid_editor *e,uid_id id,xui_widget widget,float x,float y,uid_toast_queue *queue,int *close) {
    queue->count=0;
    if (!uid_num(e->document,id,"behavior.open",1)) return -1;
    uid_value value;
    if (uidGetProperty(e->document,id,"data.toasts",&value)!=UID_OK || uidToastQueueRead(value.text,queue)!=UID_OK)
        return -1;
    uid_toast_style style=uidToastStyle(e->document,id,e->zoom);
    return uidToastHit(xuiWidgetGetContentRect(widget),&style,queue,-1,x,y,close);
}

static void edit_toast_row(uid_editor *e,int row) {
    e->toast_hint=row+1;
    (void)edit_property(e,"data.toasts",0);
    e->toast_hint=0;
}

static int toast_click(uid_editor *e,uid_id id,xui_widget widget,float x,float y) {
    uid_toast_queue queue;
    int close=0;
    int index=toast_canvas_hit(e,id,widget,x,y,&queue,&close);
    if (index>=0 && close) {
        int result;
        if (!queue.count) result=uidSetProperty(e->document,id,"behavior.open",uidBool(0));
        else {
            uidToastRowClear(&queue.rows[index]);
            memmove(queue.rows+index,queue.rows+index+1,(size_t)(--queue.count-index)*sizeof(queue.rows[0]));
            char *json=NULL;
            result=uidToastQueueWrite(&queue,&json);
            if (!result) result=uidSetProperty(e->document,id,"data.toasts",uidArray(json));
            uidFree(json);
        }
        report(e,result);
    } else if (index>=0) edit_toast_row(e,queue.count ? index : -1);
    uidToastQueueClear(&queue);
    return index>=0;
}

static int file_dialog_hit(uid_editor *e,uid_id id,xui_widget widget,float x,float y,
                           uid_file_data *data,int *part,int *index) {
    *data=(uid_file_data){0};
    if (!uid_num(e->document,id,"behavior.open",1)) return 0;
    if (uidFileDataGet(e->document,id,data)!=UID_OK) return 0;
    uid_file_dialog_style style=uidFileDialogStyle(e->document,id);
    return uidFileDialogHit(xuiWidgetGetContentRect(widget),&style,data,x,y,part,index);
}

static void edit_file_dialog_part(uid_editor *e,int part,int index) {
    const char *key=part==UID_FILE_INITIAL_DIR ? "text.initialDir" : part==UID_FILE_INITIAL_NAME ? "text.fileName" :
        uidFileDialogKeys[part];
    e->file_dialog_hint=index+1;
    (void)edit_property(e,key,0);
    e->file_dialog_hint=0;
}

static int file_dialog_click(uid_editor *e,uid_id id,xui_widget widget,float x,float y) {
    uid_file_data data;
    int part,index;
    int hit=file_dialog_hit(e,id,widget,x,y,&data,&part,&index);
    if (hit && (part==UID_FILE_ROOTS || part==UID_FILE_ENTRIES)) {
        uid_file_rows *rows=&data.parts[part];
        if (rows->items[index].enabled) {
            for (int i=0;i<rows->count;++i) rows->items[i].selected=i==index;
            char *json=NULL;
            int result=uidFileRowsWrite(rows,part,&json);
            if (!result) result=uidSetProperty(e->document,id,uidFileDialogKeys[part],uidArray(json));
            uidFree(json);
            report(e,result);
        }
    } else if (hit) edit_file_dialog_part(e,part,index);
    uidFileDataClear(&data);
    return hit;
}

static int input_decoration_click(uid_editor *e,xui_widget widget,float x,float y)
{
    for (int side=XUI_INPUT_DECORATION_SIDE_LEADING;side<=XUI_INPUT_DECORATION_SIDE_TRAILING;++side) {
        int count=xuiInputDecorationGetCount(widget,side);
        for (int i=0;i<count;++i) {
            xui_input_decoration decoration=xuiInputDecorationGetAt(widget,side,i);
            xui_rect_t rect=xuiInputDecorationGetRect(widget,decoration);
            if (x<rect.fX || y<rect.fY || x>=rect.fX+rect.fW || y>=rect.fY+rect.fH) continue;
            (void)edit_property(e,"data.decorations",1);
            return 1;
        }
    }
    return 0;
}

static int tag_authored_row(xui_widget widget,const uid_tag_items *items,int visibleIndex,int *row)
{
    int visible=xuiTagInputGetTagCount(widget);
    if (visibleIndex<0 || visibleIndex>=visible) return UID_NOT_FOUND;
    if (visible==items->count) {
        *row=visibleIndex;
        return UID_OK;
    }
    xui_widget probe=NULL;
    int result=uidInputCreate(xuiWidgetGetContext(widget),NULL,UID_INPUT_TAGS,&probe);
    if (!result) result=xuiTagInputSetMaxTags(probe,xuiTagInputGetMaxTags(widget));
    if (!result) result=xuiTagInputSetMaxLength(probe,xuiTagInputGetMaxLength(widget));
    int rows[XUI_TAG_INPUT_TAG_CAPACITY];
    if (!result) result=uidTagItemsApply(probe,items,rows);
    if (!result && xuiTagInputGetTagCount(probe)!=visible) result=UID_CONFLICT;
    if (!result) *row=rows[visibleIndex];
    if (probe) (void)xuiWidgetDestroy(probe);
    return result;
}

static int tag_edit(uid_editor *e,uid_id id,xui_widget widget,int visibleIndex,int remove)
{
    uid_tag_items items;
    int result=uidTagItemsGet(e->document,id,&items),index;
    if (!result) result=tag_authored_row(widget,&items,visibleIndex,&index);
    if (!result && remove) {
        free(items.items[index]);
        memmove(items.items+index,items.items+index+1,(size_t)(--items.count-index)*sizeof(items.items[0]));
        char *json=NULL;
        result=uidTagItemsWrite(&items,&json);
        if (!result) result=uidSetProperty(e->document,id,"data.tags",uidArray(json));
        uidFree(json);
    } else if (!result) {
        e->tag_hint=index+1;
        result=edit_property(e,"data.tags",0);
        e->tag_hint=0;
    }
    uidTagItemsClear(&items);
    return result;
}

static int tag_click(uid_editor *e,uid_id id,xui_widget widget,float x,float y)
{
    int close;
    int index=uidTagHit(widget,x,y,&close);
    if (index>=0) {
        report(e,tag_edit(e,id,widget,index,close));
        return 1;
    }
    if (contains_positive(xuiTagInputGetInputRect(widget),x,y)) {
        (void)edit_property(e,"text.inputText",1);
        return 1;
    }
    return 0;
}

static int msgbox_canvas_hit(uid_editor *e,uid_id id,float x,float y)
{
    xui_msgbox box=uid_scene_msgbox(e->scene,id);
    return box && visible_at(xuiMsgBoxGetContentWidget(box),x,y) ? uidMsgBoxHit(box,x,y) : UID_MSGBOX_HIT_NONE;
}

static int edit_msgbox_part(uid_editor *e,uid_id id,int part)
{
    if (part==UID_MSGBOX_HIT_NONE) return 0;
    const char *key=part==UID_MSGBOX_HIT_ICON ? "data.iconSource" : part==UID_MSGBOX_HIT_MESSAGE ? "text.message" :
        uidMsgBoxKeys[(int)uid_num(e->document,id,"behavior.buttons",0)==XUI_MSGBOX_BUTTON_CUSTOM];
    e->msgbox_hint=part;
    (void)edit_property(e,key,0);
    e->msgbox_hint=UID_MSGBOX_HIT_NONE;
    return 1;
}

static int popup_canvas_label(uid_editor *e,uid_id id,float x,float y,xui_widget *label) {
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || strcmp(node->type,"xui.popup") || uidPopupHasChildren(e->document,id)) return -1;
    xui_widget popup=uidEditorNodeWidget(e,id);
    if (!popup || !visible_at(xuiPopupGetViewportWidget(popup),x,y)) return -1;
    return uidPopupLabelAt(popup,x,y,label);
}

static int edit_popup_label(uid_editor *e,int index) {
    e->popup_label_hint=index+1;
    int result=edit_property(e,"data.content",0);
    e->popup_label_hint=0;
    return result;
}

static int popup_labels(uid_editor *e,uid_id id,uid_popup_labels *labels) {
    uid_value value;
    int result=uidGetProperty(e->document,id,"data.content",&value);
    return result ? result : uidPopupLabelsRead(value.text,labels);
}

static int begin_popup_label_drag(uid_editor *e,const xui_event_t *event) {
    uid_id id=hit(e,event->fX,event->fY,0,0);
    xui_widget label=NULL;
    int index=popup_canvas_label(e,id,event->fX,event->fY,&label);
    if (index<0) return 0;
    uid_popup_labels labels={0};
    int result=popup_labels(e,id,&labels);
    if (!result && index>=labels.count) result=UID_CONFLICT;
    if (!result && (e->selection_count!=1 || e->selected[0]!=id)) result=uidEditorSelect(e,id,0);
    if (!result) result=xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,e->overlay);
    if (!result) {
        e->drag=DRAG_POPUP_LABEL;
        e->drag_parent=id;
        e->drag_row=index;
        e->collection_pointer=event->iPointerId;
        e->collection_pointer_type=event->iPointerType;
        e->collection_revision=uidDocumentRevision(e->document);
        e->display_drag_zoom=e->zoom;
        e->popup_drag_label=label;
        e->popup_drag_rect=xuiWidgetGetRect(label);
        e->popup_drag_x=labels.items[index].x;
        e->popup_drag_y=labels.items[index].y;
    }
    uidPopupLabelsClear(&labels);
    report(e,result);
    return 1;
}

static int move_popup_label(uid_editor *e,float x,float y,int apply) {
    double next_x=fmax(-8192,fmin(8192,e->popup_drag_x+(x-e->start_x)/e->display_drag_zoom));
    double next_y=fmax(-8192,fmin(8192,e->popup_drag_y+(y-e->start_y)/e->display_drag_zoom));
    if (!apply) {
        xui_rect_t rect=e->popup_drag_rect;
        rect.fX=lround(next_x*e->display_drag_zoom);
        rect.fY=lround(next_y*e->display_drag_zoom);
        return xuiWidgetSetRect(e->popup_drag_label,rect);
    }
    if (next_x==e->popup_drag_x && next_y==e->popup_drag_y) return UID_OK;
    uid_popup_labels labels={0};
    int result=popup_labels(e,e->drag_parent,&labels);
    if (!result && e->drag_row>=labels.count) result=UID_CONFLICT;
    char *json=NULL;
    if (!result) {
        labels.items[e->drag_row].x=next_x;
        labels.items[e->drag_row].y=next_y;
        result=uidPopupLabelsWrite(&labels,&json);
    }
    if (!result) result=uidSetProperty(e->document,e->drag_parent,"data.content",uidArray(json));
    uidFree(json);
    uidPopupLabelsClear(&labels);
    return result;
}

static xui_rect_t progress_track(xui_widget widget) {
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget), track=xuiWidgetGetContentRect(widget);
    track.fX+=bounds.fX;
    track.fY+=bounds.fY;
    return track;
}

static int begin_progress_drag(uid_editor *e,const xui_event_t *event) {
    uid_id id=hit(e,event->fX,event->fY,0,0);
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || strcmp(node->type,"xui.progress")) return 0;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!visible_at(widget,event->fX,event->fY) ||
        !contains_positive(progress_track(widget),event->fX,event->fY)) return 0;
    float minimum,maximum;
    if (xuiProgressGetRange(widget,&minimum,&maximum)!=XUI_OK || minimum==maximum) return 1;
    int result=UID_OK;
    if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
        result=uidEditorSelect(e,id,0);
    if (!result) result=xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,e->overlay);
    if (!result) {
        e->drag=DRAG_PROGRESS;
        e->drag_parent=id;
        e->collection_pointer=event->iPointerId;
        e->collection_pointer_type=event->iPointerType;
        e->collection_revision=uidDocumentRevision(e->document);
        e->display_drag_zoom=e->zoom;
        e->progress_drag_start=xuiProgressGetValue(widget);
    }
    report(e,result);
    return 1;
}

static int move_progress(uid_editor *e,float x,float y,int apply) {
    xui_widget widget=uidEditorNodeWidget(e,e->drag_parent);
    float minimum,maximum;
    if (xuiProgressGetRange(widget,&minimum,&maximum)!=XUI_OK) return UID_CONFLICT;
    xui_rect_t track=progress_track(widget);
    if (track.fW<=0 || track.fH<=0) return UID_CONFLICT;
    int direction=xuiProgressGetFillDirection(widget);
    xui_style_property_t style={.iSize=sizeof(style)};
    if (xuiWidgetGetResolvedStyleProperty(widget,"progress.fill_direction",&style)==XUI_OK &&
        (style.tValue.iType==XUI_STYLE_VALUE_INT || style.tValue.iType==XUI_STYLE_VALUE_BOOL) &&
        style.tValue.iInt>=XUI_PROGRESS_LEFT_TO_RIGHT && style.tValue.iInt<=XUI_PROGRESS_TOP_TO_BOTTOM)
        direction=style.tValue.iInt;
    double rate;
    switch (direction) {
    case XUI_PROGRESS_RIGHT_TO_LEFT: rate=1.0-(x-track.fX)/track.fW; break;
    case XUI_PROGRESS_BOTTOM_TO_TOP: rate=1.0-(y-track.fY)/track.fH; break;
    case XUI_PROGRESS_TOP_TO_BOTTOM: rate=(double)(y-track.fY)/track.fH; break;
    default: rate=(double)(x-track.fX)/track.fW; break;
    }
    float value=(float)(minimum+((double)maximum-minimum)*fmax(0.0,fmin(1.0,rate)));
    if (!apply) return xuiProgressSetValue(widget,value);
    return value==e->progress_drag_start ? UID_OK :
        uidSetProperty(e->document,e->drag_parent,"value.value",uidNumber(value));
}

static uint32_t image_destination_edges(xui_rect_t rect, float x, float y) {
    uint32_t edges=0;
    float insetX=fminf(5,rect.fW/4.0f), insetY=fminf(5,rect.fH/4.0f);
    if (x-rect.fX<=insetX) edges|=XUI_WINDOW_EDGE_LEFT;
    else if (rect.fX+rect.fW-x<=insetX) edges|=XUI_WINDOW_EDGE_RIGHT;
    if (y-rect.fY<=insetY) edges|=XUI_WINDOW_EDGE_TOP;
    else if (rect.fY+rect.fH-y<=insetY) edges|=XUI_WINDOW_EDGE_BOTTOM;
    return edges;
}

static int begin_image_destination(uid_editor *e,const xui_event_t *event) {
    uid_id id=hit(e,event->fX,event->fY,0,0);
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || strcmp(node->type,"xui.image")) return 0;
    xui_widget image=uidEditorNodeWidget(e,id);
    if (!visible_at(image,event->fX,event->fY)) return 0;
    xui_rect_t draw=image_draw_world(image);
    if (!contains_positive(draw,event->fX,event->fY)) return 0;
    int override=image_mode_override(image);
    if (override>=0 && override!=XUI_IMAGE_CUSTOM) {
        report(e,uid_fail(e->context,UID_UNSUPPORTED,"图片显示模式由样式指定。请将样式中的模式改为自定义后再拖动。"));
        return 1;
    }
    int mode=override>=0 ? override : xuiImageGetMode(image);
    xui_rect_t world=xuiWidgetGetWorldRect(image), content=xuiWidgetGetContentRect(image);
    double rect[]={(draw.fX-world.fX-content.fX)/e->zoom,(draw.fY-world.fY-content.fY)/e->zoom,
        draw.fW/e->zoom,draw.fH/e->zoom};
    if (mode==XUI_IMAGE_CUSTOM) {
        const uid_artwork_fields *fields=uidArtworkFields(UID_ARTWORK_IMAGE);
        for (int i=0;i<4;++i) rect[i]=uid_num(e->document,id,fields->slice[i],0);
    }
    if (fabs(rect[0])>32768 || fabs(rect[1])>32768 ||
        rect[2]<=0 || rect[3]<=0 || rect[2]>32768 || rect[3]>32768) return 1;
    int result=UID_OK;
    if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
        result=uidEditorSelect(e,id,0);
    if (!result) result=xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,e->overlay);
    if (!result) {
        e->drag=DRAG_IMAGE_DESTINATION;
        e->drag_parent=id;
        e->collection_pointer=event->iPointerId;
        e->collection_pointer_type=event->iPointerType;
        e->collection_revision=uidDocumentRevision(e->document);
        e->display_drag_zoom=e->zoom;
        e->image_drag_mode=mode;
        e->image_drag_edges=image_destination_edges(draw,event->fX,event->fY);
        memcpy(e->image_drag_rect,rect,sizeof(rect));
    }
    report(e,result);
    return 1;
}

static void resize_image_axis(double *origin, double *length, double delta, int near_edge, int far_edge) {
    if (delta==0) return;
    double minimum=fmin(*length,1);
    if (near_edge) {
        double end=*origin+*length;
        double next=fmax(fmax(-32768,end-32768),fmin(fmin(32768,end-minimum),*origin+delta));
        if (next!=*origin) {
            *origin=next;
            *length=end-next;
        }
    } else if (far_edge) {
        *length=fmax(minimum,fmin(32768,*length+delta));
    }
}

static int move_image_destination(uid_editor *e, float x, float y, int apply) {
    double rect[4];
    memcpy(rect,e->image_drag_rect,sizeof(rect));
    float zoom=e->display_drag_zoom;
    double dx=(x-e->start_x)/zoom, dy=(y-e->start_y)/zoom;
    uint32_t edges=e->image_drag_edges;
    if (edges) {
        resize_image_axis(&rect[0],&rect[2],dx,edges&XUI_WINDOW_EDGE_LEFT,edges&XUI_WINDOW_EDGE_RIGHT);
        resize_image_axis(&rect[1],&rect[3],dy,edges&XUI_WINDOW_EDGE_TOP,edges&XUI_WINDOW_EDGE_BOTTOM);
    } else {
        rect[0]=fmax(-32768,fmin(32768,rect[0]+dx));
        rect[1]=fmax(-32768,fmin(32768,rect[1]+dy));
    }
    int changed=rect[0]!=e->image_drag_rect[0] || rect[1]!=e->image_drag_rect[1] ||
        rect[2]!=e->image_drag_rect[2] || rect[3]!=e->image_drag_rect[3];
    if (!apply) {
        xui_widget image=uidEditorNodeWidget(e,e->drag_parent);
        if (!image) return UID_CONFLICT;
        if (!changed && e->image_drag_mode!=XUI_IMAGE_CUSTOM) return xuiImageSetMode(image,e->image_drag_mode);
        return xuiImageSetCustomRect(image,rect[0]*zoom,rect[1]*zoom,(rect[0]+rect[2])*zoom,(rect[1]+rect[3])*zoom);
    }
    if (!changed) return UID_OK;
    const uid_artwork_fields *fields=uidArtworkFields(UID_ARTWORK_IMAGE);
    uid_change changes[5];
    for (int i=0;i<4;++i)
        changes[i]=(uid_change){e->drag_parent,fields->slice[i],uidNumber(rect[i])};
    int count=4;
    if (e->image_drag_mode!=XUI_IMAGE_CUSTOM)
        changes[count++]=(uid_change){e->drag_parent,fields->mode,uidNumber(XUI_IMAGE_CUSTOM)};
    return uidSetProperties(e->document,changes,count);
}

static int numeric_click(uid_editor *e,uid_id id,xui_widget widget,float x,float y) {
    if (!xuiNumericInputGetSpinnerVisible(widget)) return 0;
    for (int button=XUI_NUMERIC_INPUT_BUTTON_UP;button<=XUI_NUMERIC_INPUT_BUTTON_DOWN;++button) {
        if (!contains_positive(xuiNumericInputGetButtonRect(widget,button),x,y)) continue;
        if (xuiNumericInputIsButtonEnabled(widget,button)) {
            int direction=button==XUI_NUMERIC_INPUT_BUTTON_UP ? 1 : -1;
            int result=xuiNumericInputStep(widget,direction);
            if (!result) {
                const uid_change changes[]={
                    {id,"value.value",uidNumber(xuiNumericInputGetValue(widget))},
                    {id,"behavior.textOverride",uidBool(0)}};
                result=uidSetProperties(e->document,changes,2);
            }
            report(e,result);
        }
        return 1;
    }
    return 0;
}

static xui_rect_t selection_decoration(xui_widget widget,int kind)
{
    xui_rect_t part=kind==UID_SELECTION_CHECKBOX ? xuiCheckBoxGetIndicatorRect(widget) :
        kind==UID_SELECTION_RADIO ? xuiRadioGetIndicatorRect(widget) :
        kind==UID_SELECTION_TOGGLE ? xuiToggleGetTrackRect(widget) : xuiCheckCardGetCornerRect(widget);
    if (part.fW>0 && part.fH>0) return part;

    /* The SDK fills these rectangles during painting. Use the authored
       geometry before the first paint as well. */
    xui_rect_t content=xuiWidgetGetContentRect(widget);
    if (kind==UID_SELECTION_CARD) {
        xui_rect_t outer=xuiWidgetGetRect(widget);
        float border=0,checkedBorder=0,corner=0,focus=0;
        if (xuiCheckCardGetMetrics(widget,&border,&checkedBorder,&corner,&focus)!=XUI_OK) return part;
        float inset=xuiCheckCardGetChecked(widget) ? checkedBorder : border;
        int size=(int)lround(fmax(0,fmin(corner,fmin(outer.fW,outer.fH)-inset*2)));
        return (xui_rect_t){(int)lround(outer.fW-inset)-size,(int)lround(inset),size,size};
    }
    int square=kind!=UID_SELECTION_TOGGLE;
    float width=kind==UID_SELECTION_CHECKBOX ? xuiCheckBoxGetIndicatorSize(widget) :
        kind==UID_SELECTION_RADIO ? xuiRadioGetIndicatorSize(widget) : xuiToggleGetTrackWidth(widget);
    float height=square ? width : xuiToggleGetTrackHeight(widget);
    int h=(int)lround(fmin(height,content.fH));
    int w=(int)lround(fmin(width,content.fW));
    if (square) {
        int size=w<h ? w : h;
        w=size;
        h=size;
    }
    return (xui_rect_t){content.fX,content.fY+(content.fH-h)/2,w,h};
}

static int timelineCell(const xui_timeline_hit_t *hit)
{
    return hit->iFrame>=0 && hit->iLayer>=0 &&
        (hit->iType==XUI_TIMELINE_HIT_FRAME || hit->iType==XUI_TIMELINE_HIT_SPAN ||
         hit->iType==XUI_TIMELINE_HIT_SELECTION);
}

static void trackTimeline(uid_editor *e,float x,float y)
{
    xui_widget widget=uidEditorNodeWidget(e,e->drag_parent);
    if (!widget) return;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    if (e->drag==DRAG_TIMELINE_PLAYHEAD) {
        float header,width,offset;
        if (xuiTimeLineViewGetMetrics(widget,&header,&width,NULL,NULL) ||
            xuiTimeLineViewGetOffset(widget,&offset,NULL) || width<=0) return;
        double frame=floor(((double)x-bounds.fX-header+offset)/width);
        frame=fmin(fmax(0,frame),xuiTimeLineViewGetFrameCount(widget)-1);
        (void)xuiTimeLineViewSetCurrentFrame(widget,(int)frame);
        return;
    }
    xui_timeline_hit_t hit;
    if (xuiTimeLineViewHitTest(widget,x-bounds.fX,y-bounds.fY,&hit) || !timelineCell(&hit)) return;
    if (hit.iLayer==e->timeline_end.iLayer && hit.iFrame==e->timeline_end.iFrame) return;
    const xui_timeline_hit_t *first=&e->timeline_anchor;
    int64_t cells=(int64_t)(abs(first->iLayer-hit.iLayer)+1)*(llabs((int64_t)first->iFrame-hit.iFrame)+1);
    if (cells>XUI_TIMELINE_SELECTION_CAPACITY) return;
    if (!xuiTimeLineViewClearSelection(widget) &&
        !xuiTimeLineViewSelectRange(widget,first->iLayer,first->iFrame,hit.iLayer,hit.iFrame,1))
        e->timeline_end=hit;
}

static int finishTimeline(uid_editor *e,int drag)
{
    uid_id id=e->drag_parent;
    e->refresh=1;
    if (drag==DRAG_TIMELINE_PLAYHEAD) {
        xui_widget widget=uidEditorNodeWidget(e,id);
        return widget ? uidSetProperty(e->document,id,"data.currentFrame",uidNumber(xuiTimeLineViewGetCurrentFrame(widget))) :
            UID_NOT_FOUND;
    }
    uid_timeline_data data;
    int result=uidTimelineReadData(e->document,id,&data);
    if (result) return result;
    const uid_timeline_rows *layers=&data.parts[UID_TIMELINE_LAYERS];
    int first=e->timeline_anchor.iLayer,last=e->timeline_end.iLayer;
    if (first<0 || last<0 || first>=layers->count || last>=layers->count) result=UID_NOT_FOUND;
    if (!result) {
        uid_timeline_row row=uidTimelineDefaultRow(UID_TIMELINE_SELECTION);
        row.layer=layers->items[first].id;
        row.end_layer=layers->items[last].id;
        row.start=e->timeline_anchor.iFrame;
        row.end=e->timeline_end.iFrame;
        uid_timeline_rows *selection=&data.parts[UID_TIMELINE_SELECTION];
        selection->count=0;
        result=uidTimelineRowAppend(selection,UID_TIMELINE_SELECTION,row);
        if (!result) result=uidTimelineStoreParts(e->document,id,&data,1u<<UID_TIMELINE_SELECTION);
    }
    uidTimelineDataClear(&data);
    return result;
}

static int timelineClick(uid_editor *e,uid_id id,xui_widget widget,xui_rect_t bounds,float x,float y)
{
    if (x>=bounds.fW-9 && y>=bounds.fH-9) return 0;
    xui_timeline_hit_t hit;
    if (xuiTimeLineViewHitTest(widget,x,y,&hit)) return 0;
    if (hit.iType==XUI_TIMELINE_HIT_LAYER_VISIBLE || hit.iType==XUI_TIMELINE_HIT_LAYER_LOCK) {
        uid_timeline_data data;
        int result=uidTimelineReadData(e->document,id,&data);
        if (!result) {
            uid_timeline_rows *layers=&data.parts[UID_TIMELINE_LAYERS];
            if (hit.iLayer>=0 && hit.iLayer<layers->count) {
                uid_timeline_row *row=&layers->items[hit.iLayer];
                if (hit.iType==XUI_TIMELINE_HIT_LAYER_VISIBLE) row->visible=!row->visible;
                else row->locked=!row->locked;
                result=uidTimelineStoreParts(e->document,id,&data,1u<<UID_TIMELINE_LAYERS);
            }
            uidTimelineDataClear(&data);
        }
        report(e,result);
        return 1;
    }
    if (hit.iType==XUI_TIMELINE_HIT_RULER || hit.iType==XUI_TIMELINE_HIT_PLAYHEAD)
        e->drag=DRAG_TIMELINE_PLAYHEAD;
    else if (timelineCell(&hit))
        e->drag=DRAG_TIMELINE_SELECTION;
    else return 0;
    e->drag_parent=id;
    e->timeline_anchor=hit;
    e->timeline_end=(xui_timeline_hit_t){.iLayer=-1,.iFrame=-1};
    (void)xuiSetPointerCapture(e->host.xui,e->overlay);
    trackTimeline(e,x+bounds.fX,y+bounds.fY);
    invalidate(e);
    return 1;
}

static int propertyGridRowAt(xui_widget widget,float x,float y)
{
    xui_widget table=xuiPropertyGridGetTableView(widget);
    if (!table || !visible_at(xuiTableViewGetViewportWidget(table),x,y)) return -1;
    xui_rect_t bounds=xuiWidgetGetWorldRect(table);
    int row=-1;
    if (xuiTableViewGetItemAt(table,x-bounds.fX,y-bounds.fY,&row,NULL) ||
        row<0 || row>=xuiPropertyGridGetVisibleCount(widget)) return -1;
    return row;
}

static int propertyGridClick(uid_editor *e,uid_id id,xui_widget widget,float x,float y)
{
    int row=propertyGridRowAt(widget,x,y);
    if (row<0) return 0;
    int property=xuiPropertyGridGetVisibleProperty(widget,row);
    if (property>=0) {
        report(e,uidSetProperty(e->document,id,"data.selected",uidNumber(property)));
        return 1;
    }
    int category=-1;
    for (int i=0;i<=row;++i)
        if (xuiPropertyGridGetVisibleProperty(widget,i)<0) ++category;
    uid_grid_data *data;
    int result=uidGridDataGet(e->document,id,&data);
    if (!result && category>=0 && category<data->category_count) {
        data->categories[category].expanded=!data->categories[category].expanded;
        char *json=NULL;
        result=uidGridDataWrite(data,&json);
        if (!result) result=uidSetProperty(e->document,id,"data.properties",uidArray(json));
        uidFree(json);
    }
    uidGridDataDestroy(data);
    report(e,result);
    return 1;
}

static void edit_breadcrumb_item(uid_editor *e,int index,int separator)
{
    e->breadcrumb_item_hint=separator ? 0 : index+1;
    (void)edit_property(e,separator ? "data.separatorIconSource" : "data.items",1);
    e->breadcrumb_item_hint=0;
}

static int section_header(uid_editor *e, uid_id id, float x, float y) {
    uid_node_info node;
    if (uidNodeGet(e->document,id,&node)!=UID_OK) return 0;
    int kind=uidSectionKind(node.type);
    int step=!strcmp(node.type,"xui.stepBar");
    int bar=uidBarKind(node.type);
    int menu=uidMenuKind(node.type);
    int toast=!strcmp(node.type,"xui.toast");
    int file=!strcmp(node.type,"xui.fileDialog");
    int msgbox=!strcmp(node.type,"xui.msgBox");
    int popup=!strcmp(node.type,"xui.popup");
    int inputKind=uidInputKind(node.type);
    int navigation=uidNavigationKind(node.type);
    int colorPicker=!strcmp(node.type,"xui.colorPicker"), datePicker=!strcmp(node.type,"xui.datePicker");
    int cascader=!strcmp(node.type,"xui.cascader");
    int combo=!strcmp(node.type,"xui.comboBox");
    int message=!strcmp(node.type,"xui.messageList");
    int timeline=!strcmp(node.type,"xui.timeLineView");
    int propertyGrid=!strcmp(node.type,"xui.propertyGrid");
    int panel=!strcmp(node.type,"xui.panel");
    int selectionKind=uidSelectionKind(node.type);
    int interactiveInput=inputKind==UID_INPUT_SINGLE || inputKind==UID_INPUT_TAGS || inputKind==UID_INPUT_NUMBER || navigation ||
        colorPicker || datePicker || cascader || combo || message || timeline || propertyGrid || selectionKind;
    if (!kind && ((!step && !bar && !menu && !toast && !file && !msgbox && !panel && !popup && !interactiveInput) || *e->tool || e->selection_count!=1 || e->selected[0]!=id)) return 0;
    if (msgbox) return edit_msgbox_part(e,id,msgbox_canvas_hit(e,id,x,y));
    if (popup) {
        int index=popup_canvas_label(e,id,x,y,NULL);
        if (index<0) return 0;
        (void)edit_popup_label(e,index);
        return 1;
    }
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!widget) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    x-=bounds.fX;
    y-=bounds.fY;
    if (panel) {
        xui_widget icon=xuiPanelGetIconWidget(widget);
        if (!icon || !xuiPanelGetIconSurface(widget) ||
            !contains_positive(xuiWidgetGetWorldRect(icon),x+bounds.fX,y+bounds.fY)) return 0;
        (void)edit_property(e,"data.iconSource",1);
        return 1;
    }
    if (bar) return bar_item(e,id,widget,bar,x,y);
    if (timeline) return timelineClick(e,id,widget,bounds,x,y);
    if (propertyGrid && (x<bounds.fW-9 || y<bounds.fH-9))
        return propertyGridClick(e,id,widget,x+bounds.fX,y+bounds.fY);
    if (message) {
        int index=xuiMessageListGetNodeAt(widget,x+bounds.fX,y+bounds.fY);
        if (index<0) return 0;
        report(e,uidSetProperty(e->document,id,"data.selected",uidNumber(index)));
        return 1;
    }
    if (toast) return toast_click(e,id,widget,x,y);
    if (file) return file_dialog_click(e,id,widget,x,y);
    if (inputKind==UID_INPUT_SINGLE) return input_decoration_click(e,widget,x,y);
    if (inputKind==UID_INPUT_TAGS) return tag_click(e,id,widget,x,y);
    if (inputKind==UID_INPUT_NUMBER) return numeric_click(e,id,widget,x,y);
    if (selectionKind==UID_SELECTION_GROUP && !uidSelectionHasChildren(e->document,id)) {
        int index=0;
        for (xui_widget child=xuiWidgetGetFirstChild(widget);child;child=xuiWidgetGetNextSibling(child),++index) {
            if (!xuiWidgetGetEnabled(child) ||
                !contains_positive(xuiWidgetGetWorldRect(child),x+bounds.fX,y+bounds.fY)) continue;
            report(e,uidSetProperty(e->document,id,"data.selected",uidNumber(index)));
            return 1;
        }
        return 0;
    }
    if (selectionKind && selectionKind!=UID_SELECTION_GROUP) {
        xui_rect_t part=selection_decoration(widget,selectionKind);
        if (!contains_positive(part,x,y)) return 0;
        uid_node_info parent;
        if (uidSelectionMember(node.type) && uidNodeGet(e->document,node.parent,&parent)==UID_OK &&
            uidSelectionKind(parent.type)==UID_SELECTION_GROUP) {
            int member=0;
            for (int i=0;i<uidNodeCount(e->document);++i) {
                uid_node_info sibling;
                if (uidNodeAt(e->document,i,&sibling)!=UID_OK || sibling.parent!=parent.id || !uidSelectionMember(sibling.type)) continue;
                if (sibling.id==id) {
                    report(e,uidSetProperty(e->document,parent.id,"data.selected",uidNumber(member)));
                    return 1;
                }
                ++member;
            }
        }
        report(e,uidSetProperty(e->document,id,"checked",uidBool(!uid_num(e->document,id,"checked",0))));
        return 1;
    }
    if (combo) {
        if (contains_positive(xuiComboBoxGetButtonRect(widget),x,y)) {
            report(e,uidSetProperty(e->document,id,"behavior.open",uidBool(!uid_num(e->document,id,"behavior.open",0))));
            return 1;
        }
        if (contains_positive(xuiComboBoxGetTextRect(widget),x,y)) {
            (void)edit_property(e,"data.items",1);
            return 1;
        }
        return 0;
    }
    if (cascader) {
        if (xuiCascaderGetClearable(widget) && xuiCascaderGetSelectedDepth(widget)>0 &&
            contains_positive(xuiCascaderGetClearRect(widget),x,y)) {
            report(e,uidSetProperty(e->document,id,"data.selectedPath",uidNumber(-1)));
            return 1;
        }
        if (contains_positive(xuiCascaderGetButtonRect(widget),x,y)) {
            report(e,uidSetProperty(e->document,id,"behavior.open",uidBool(!uid_num(e->document,id,"behavior.open",0))));
            return 1;
        }
        if (contains_positive(xuiCascaderGetTextRect(widget),x,y)) {
            (void)edit_property(e,"data.selectedPath",1);
            return 1;
        }
        return 0;
    }
    if (colorPicker || datePicker) {
        xui_rect_t button=colorPicker ? xuiColorPickerGetButtonRect(widget) : xuiDatePickerGetButtonRect(widget);
        if (contains_positive(button,x,y)) {
            report(e,uidSetProperty(e->document,id,"behavior.open",uidBool(!uid_num(e->document,id,"behavior.open",0))));
            return 1;
        }
        xui_rect_t field=colorPicker ? xuiColorPickerGetSwatchRect(widget) : xuiDatePickerGetTextRect(widget);
        if (contains_positive(field,x,y)) {
            (void)edit_property(e,colorPicker ? "data.palette" : "value.value",1);
            return 1;
        }
        return 0;
    }
    if (navigation==UID_NAV_PAGE || navigation==UID_NAV_CAROUSEL) {
        int index=navigation==UID_NAV_PAGE ? uidPageHit(widget,x,y) : uidCarouselHit(widget,x,y,1);
        if (index<0 || *e->tool) return 0;
        if (navigation==UID_NAV_CAROUSEL && e->selected_part && uidEditorSelect(e,id,0)!=UID_OK) return 1;
        int current=navigation==UID_NAV_PAGE ? xuiPageGetCurrent(widget) : (int)uid_num(e->document,id,"data.current",0);
        if (index!=current) report(e,uidSetProperty(e->document,id,"data.current",uidNumber(index)));
        return 1;
    }
    if (navigation==UID_NAV_BREADCRUMB) {
        int separator;
        int item=uidBreadcrumbHit(widget,x,y,&separator);
        if (item<0) return 0;
        edit_breadcrumb_item(e,item,separator);
        return 1;
    }
    if (menu==UID_MENU_BAR) {
        int title=canvas_menu_row(widget,1,x+bounds.fX,y+bounds.fY);
        if (title>=0) {
            const xui_menubar_item_t *item=xuiMenuBarGetItem(widget,title);
            if (item && item->pMenu && (item->iState&XUI_MENUBAR_ITEM_ENABLED))
                report(e,uidSetProperty(e->document,id,"data.openIndex",
                    uidNumber(uid_num(e->document,id,"data.openIndex",-1)==title ? -1 : title)));
            return 1;
        }
        xui_widget popup=canvas_menu(widget);
        int row=canvas_menu_row(popup,0,x+bounds.fX,y+bounds.fY);
        if (row<0) return 0;
        if (xuiMenuGetItemState(popup,row)&XUI_MENU_ITEM_ENABLED)
            report(e,xuiMenuSetHoverIndex(popup,row));
        return 1;
    }
    if (menu==UID_MENU_POPUP) {
        xui_widget popup=canvas_menu(widget);
        int row=canvas_menu_row(popup,0,x+bounds.fX,y+bounds.fY);
        if (row<0) return 0;
        if (xuiMenuGetItemState(popup,row)&XUI_MENU_ITEM_ENABLED)
            report(e,uidSetProperty(e->document,id,"data.hoverIndex",uidNumber(row)));
        return 1;
    }
    if (step) {
        int index=uidStepAt(widget,x,y);
        if (index<0) return 0;
        report(e,uidSetProperty(e->document,id,"data.current",uidNumber(index)));
        return 1;
    }
    int tabs=kind==UID_SECTION_TABS;
    if (tabs && contains_positive(xuiTabsGetTabBarRect(widget),x,y)) {
        int direction=tab_scroll_direction(widget,x,y);
        if (direction) {
            float step=(float)uid_num(e->document,id,"metrics.tabWidth",92)*e->zoom;
            (void)scroll_tab_strip(e,id,widget,direction*step);
            return 1;
        }
    }
    int index=section_header_index(widget,kind,x,y);
    if (index<0) return 0;
    uidEditorSelect(e,id,0);
    uid_sections sections;
    int result=uidSectionsGet(e->document,id,kind,&sections);
    if (result==UID_OK && index<sections.count && sections.items[index].enabled) {
        if (tabs) result=uidSetProperty(e->document,id,"data.selected",uidNumber(index));
        else {
            int expanded=!xuiAccordionIsExpanded(widget,index);
            if (expanded && xuiAccordionGetMode(widget)==XUI_ACCORDION_MODE_SINGLE)
                for (int i=0;i<sections.count;++i) sections.items[i].expanded=0;
            sections.items[index].expanded=expanded;
            char *json=NULL;
            result=uidSectionsWrite(&sections,kind,&json);
            if (result==UID_OK) result=uidSetProperty(e->document,id,"sections",uidArray(json));
            uidFree(json);
        }
    }
    uidSectionsClear(&sections);
    report(e,result);
    return 1;
}

static int terminalCell(xui_widget widget,float x,float y,int clamp,int *point)
{
    float width,height,pad;
    if (!widget || xuiTerminalGetMetrics(widget,&width,&height,&pad) || width<=0 || height<=0) return 0;
    const xui_scroll_model_t *scroll=xuiTerminalGetScrollModel(widget);
    if (!scroll) return 0;
    xui_rect_t world=xuiWidgetGetWorldRect(widget),content=xuiWidgetGetContentRect(widget);
    double line=(y-world.fY-content.fY-pad+floorf(scroll->fScrollY+.5f))/height;
    double column=(x-world.fX-content.fX-pad+floorf(scroll->fScrollX+.5f))/width;
    int columns=xuiTerminalGetColumns(widget);
    if (!clamp && (line<0 || column<0 || column>=columns || !visible_at(widget,x,y))) return 0;
    point[0]=(int)fmin(UID_TERMINAL_COORD_LIMIT-1,fmax(0,line));
    point[1]=(int)fmin(columns,fmax(0,column));
    return 1;
}

static int beginTerminalSelection(uid_editor *e,uid_id id,const xui_event_t *event)
{
    uid_node_i *node=uid_node(e->document,id);
    if (!node || strcmp(node->type,"xui.terminal") ||
        !terminalCell(uidEditorNodeWidget(e,id),event->fX,event->fY,0,e->terminal_points)) return 0;
    uidEditorSelect(e,id,0);
    e->drag=DRAG_TERMINAL_SELECTION;
    e->drag_parent=id;
    e->terminal_points[2]=e->terminal_points[0];
    e->terminal_points[3]=e->terminal_points[1];
    return 1;
}

static void trackTerminalSelection(uid_editor *e,float x,float y)
{
    xui_widget widget=uidEditorNodeWidget(e,e->drag_parent);
    int *p=e->terminal_points;
    if (terminalCell(widget,x,y,1,p+2))
        (void)xuiTerminalSetSelectionRange(widget,p[0],p[1],p[2],p[3]);
}

static int finishTerminalSelection(uid_editor *e)
{
    xui_widget terminal=uidEditorNodeWidget(e,e->drag_parent);
    uid_terminal_edit data={0};
    int *p=data.points;
    if (!terminal || xuiTerminalGetSelectionRange(terminal,p,p+1,p+2,p+3)) return UID_INVALID;
    data.selected=p[0]>=0 && p[2]>=0;
    char *json=NULL;
    int result=uidTerminalWrite(&data,UID_TERMINAL_SELECTION,&json);
    if (!result) result=uidSetProperty(e->document,e->drag_parent,"data.selection",uidArray(json));
    uidFree(json);
    if (result) e->refresh=1;
    return result;
}

static int beginCodeSelection(uid_editor *e,uid_id id,const xui_event_t *event)
{
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || strcmp(node->type,"xui.codeEdit")) return 0;
    xui_widget code=uidEditorNodeWidget(e,id);
    xui_code_edit_text_hit_t hit={.iSize=sizeof(hit)};
    if (!code || xuiCodeEditHitTestText(code,event->fX,event->fY,&hit)!=XUI_OK || !hit.bInsideText) return 0;
    if (uidEditorSelect(e,id,0)!=UID_OK) return 0;
    e->drag=DRAG_CODE_SELECTION;
    e->drag_parent=id;
    e->code_anchor=hit.iByteOffset;
    return 1;
}

static void trackCodeSelection(uid_editor *e,float x,float y)
{
    xui_widget code=uidEditorNodeWidget(e,e->drag_parent);
    xui_code_edit_text_hit_t hit={.iSize=sizeof(hit)};
    if (code && xuiCodeEditHitTestText(code,x,y,&hit)==XUI_OK)
        (void)xuiCodeSelectionSetRange(xuiCodeEditGetSelection(code),xuiCodeEditGetDocument(code),e->code_anchor,hit.iByteOffset);
}

static int finishCodeSelection(uid_editor *e)
{
    xui_widget code=uidEditorNodeWidget(e,e->drag_parent);
    int anchor,caret;
    if (!code || xuiCodeSelectionGetRange(xuiCodeEditGetSelection(code),&anchor,&caret)) return UID_INVALID;
    uid_code_rows rows={0};
    int result=uidCodeReadPart(e->document,e->drag_parent,UID_CODE_SELECTIONS,&rows);
    if (!result && !rows.count) result=uidCodeRowsAppend(&rows,UID_CODE_SELECTIONS);
    char *json=NULL;
    if (!result) {
        rows.items[0].cells[0].number=anchor;
        rows.items[0].cells[1].number=caret;
        result=uidCodeRowsWrite(&rows,UID_CODE_SELECTIONS,&json);
    }
    if (!result) result=uidSetProperty(e->document,e->drag_parent,"data.selections",uidArray(json));
    uidFree(json);
    uidCodeRowsClear(&rows,UID_CODE_SELECTIONS);
    if (result) e->refresh=1;
    return result;
}

static int inventory_slot(xui_widget grid,float x,float y)
{
    xui_inventory_hit_t hit={.iSize=sizeof(hit)};
    return grid && xuiInventoryGridHitTest(grid,x,y,&hit)==XUI_OK ? hit.iSlot : -1;
}

static float joystick_axis(float point,float origin,int travel,int knob)
{
    int neutral=(travel+1)/2;
    float delta=point-origin-knob/2-neutral;
    int distance=delta<0 ? neutral : travel-neutral;
    return distance>0 ? fmaxf(-1,fminf(1,delta/distance)) : 0;
}

static xui_rect_t joystick_base(xui_widget stick,int *knob)
{
    xui_rect_t base=xuiVirtualJoystickGetBaseRect(stick);
    *knob=xuiVirtualJoystickGetKnobRect(stick).fW;
    if (base.fW>0) return base;
    /* The native rectangles are populated on paint. A gesture may arrive after layout. */
    xui_rect_t content=xuiWidgetGetContentRect(stick);
    float radius,knob_size,deadzone;
    if (xuiVirtualJoystickGetMetrics(stick,&radius,&knob_size,&deadzone)!=XUI_OK || radius<=0) return base;
    float diameter=2*radius;
    int limit=content.fW<content.fH ? content.fW : content.fH;
    int size=limit<diameter ? limit : (int)(diameter+.5f);
    if (size<=0) return base;
    if (limit<diameter) knob_size*=limit/diameter;
    *knob=(int)fmaxf(1,knob_size+.5f);
    return (xui_rect_t){content.fX+(content.fW-size)/2,content.fY+(content.fH-size)/2,size,size};
}

static void track_joystick(uid_editor *e,float x,float y)
{
    xui_widget stick=uidEditorNodeWidget(e,e->drag_parent);
    if (!stick) return;
    int knob;
    xui_rect_t bounds=xuiWidgetGetWorldRect(stick),base=joystick_base(stick,&knob);
    int travel=(int)base.fW-knob;
    e->joystick_x=joystick_axis(x,bounds.fX+base.fX,travel,knob);
    e->joystick_y=joystick_axis(y,bounds.fY+base.fY,travel,knob);
    (void)xuiVirtualJoystickSetValue(stick,e->joystick_x,e->joystick_y,0);
}

static int begin_game_drag(uid_editor *e,uid_id id,const xui_event_t *event)
{
    const uid_node_i *node=uid_node(e->document,id);
    if (!node) return 0;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!widget) return 0;
    int drag;
    if (!strcmp(node->type,"xui.virtualJoystick")) {
        int knob;
        xui_rect_t bounds=xuiWidgetGetWorldRect(widget),base=joystick_base(widget,&knob);
        if (!contains_positive(base,event->fX-bounds.fX,event->fY-bounds.fY)) return 0;
        drag=DRAG_JOYSTICK;
    } else if (!strcmp(node->type,"xui.inventoryGrid")) {
        e->inventory_anchor=inventory_slot(widget,event->fX,event->fY);
        if (e->inventory_anchor<0) return 0;
        drag=DRAG_INVENTORY;
    } else return 0;
    if (uidEditorSelect(e,id,0)!=UID_OK) return 0;
    e->drag=drag;
    e->drag_parent=id;
    if (drag==DRAG_JOYSTICK) track_joystick(e,event->fX,event->fY);
    return 1;
}

static int finish_game_drag(uid_editor *e,int drag,float x,float y)
{
    uid_id id=e->drag_parent;
    if (drag==DRAG_JOYSTICK) {
        const uid_change changes[]={{id,"data.channels",uidArray("[]")},
            {id,"value.x",uidNumber(e->joystick_x)},{id,"value.y",uidNumber(e->joystick_y)}};
        e->refresh=1;
        return uidSetProperties(e->document,changes,3);
    }
    int from=e->inventory_anchor,to=inventory_slot(uidEditorNodeWidget(e,id),x,y);
    if (to<0) return UID_OK;
    const uid_change current={id,"data.current",uidNumber(to)};
    if (from==to) return uidSetProperties(e->document,&current,1);
    uid_inventory_rows rows;
    uid_inventory_selected selected_rows;
    int result=uidInventoryLoad(e->document,id,&rows,&selected_rows);
    char *slots=NULL,*selected_slots=NULL;
    if (!result) {
        int source=uidInventoryFind(&rows,from),target=uidInventoryFind(&rows,to);
        if (source>=0) rows.items[source].index=to;
        if (target>=0) rows.items[target].index=from;
        for (int i=0;i<selected_rows.count;++i) {
            int index=selected_rows.items[i].index;
            if (index==from) selected_rows.items[i].index=to;
            else if (index==to) selected_rows.items[i].index=from;
        }
        result=uidInventoryWrite(&rows,&slots);
        if (!result) result=uidInventoryWriteSelected(&selected_rows,&selected_slots);
    }
    if (!result) {
        const uid_inventory_settings settings=uidInventorySettings(e->document,id,1);
        uid_change changes[4]={current,{id,"data.slots",uidArray(slots)},{id,"data.selectedSlots",uidArray(selected_slots)}};
        int count=3;
        if (settings.split_open && (settings.split_slot==from || settings.split_slot==to)) {
            const int slot=settings.split_slot==from ? to : from;
            changes[count++]=(uid_change){id,"value.previewSplitSlot",uidNumber(slot)};
        }
        result=uidSetProperties(e->document,changes,count);
    }
    uidFree(slots);
    uidFree(selected_slots);
    uidInventoryClear(&rows);
    uidInventoryClearSelected(&selected_rows);
    return result;
}

static xui_widget graph_canvas(uid_editor *e,uid_id id)
{
    const uid_node_i *node=uid_node(e->document,id);
    if (!node) return NULL;
    int workflow=uidGraphIsWorkflow(node->type);
    return workflow || !strcmp(node->type,"xui.flowGraph") ? uidGraphCanvas(uidEditorNodeWidget(e,id),workflow) : NULL;
}

static int begin_graph_drag(uid_editor *e,uid_id id,const xui_event_t *event)
{
    xui_widget widget=graph_canvas(e,id);
    if (!widget) return 0;
    xui_flow_graph graph=xuiFlowGraphWidgetGetGraph(widget);
    xui_flow_hit_t hit={.iSize=sizeof(hit)};
    xui_flow_viewport_t viewport={.iSize=sizeof(viewport)};
    if (!graph || xuiFlowGraphWidgetHitTest(widget,event->fX,event->fY,&hit) ||
        xuiFlowGraphGetViewport(graph,&viewport) || viewport.fZoom<=0 || hit.iType==XUI_FLOW_HIT_NONE) return 0;
    if (hit.iType==XUI_FLOW_HIT_NODE) {
        xui_flow_node_info_t info={.iSize=sizeof(info)};
        if (xuiFlowGraphGetNode(graph,hit.iNode,&info)) return 0;
        e->graph_node_x=info.fX;
        e->graph_node_y=info.fY;
    }
    if (uidEditorSelect(e,id,0)!=UID_OK) return 0;
    e->drag=DRAG_GRAPH;
    e->drag_parent=id;
    e->graph_hit=hit;
    e->graph_viewport=viewport;
    return 1;
}

static int track_graph(uid_editor *e,float x,float y)
{
    xui_widget widget=graph_canvas(e,e->drag_parent);
    xui_flow_graph graph=widget ? xuiFlowGraphWidgetGetGraph(widget) : NULL;
    if (!graph) return UID_NOT_FOUND;
    float dx=x-e->start_x,dy=y-e->start_y;
    int result=XUI_OK;
    if (e->graph_hit.iType==XUI_FLOW_HIT_NODE) {
        xui_flow_node_info_t info={.iSize=sizeof(info)};
        result=xuiFlowGraphGetNode(graph,e->graph_hit.iNode,&info);
        if (!result) result=xuiFlowGraphSetNodePosition(graph,info.sId,e->graph_node_x+dx/e->graph_viewport.fZoom,
                                                        e->graph_node_y+dy/e->graph_viewport.fZoom);
    } else if (e->graph_hit.iType==XUI_FLOW_HIT_BACKGROUND) {
        xui_flow_viewport_t moved=e->graph_viewport;
        moved.fPanX+=dx/moved.fZoom;
        moved.fPanY+=dy/moved.fZoom;
        result=xuiFlowGraphSetViewport(graph,&moved);
    }
    xuiWidgetInvalidate(widget,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
    return result;
}

static int finish_graph(uid_editor *e,float x,float y)
{
    uid_id id=e->drag_parent;
    xui_widget widget=graph_canvas(e,id);
    xui_flow_graph graph=widget ? xuiFlowGraphWidgetGetGraph(widget) : NULL;
    if (!graph) return UID_NOT_FOUND;
    xui_flow_hit_t hit=e->graph_hit;
    e->refresh=1;
    if (e->drag_changed && hit.iType==XUI_FLOW_HIT_PORT) {
        xui_flow_hit_t target={.iSize=sizeof(target)};
        if (xuiFlowGraphWidgetHitTest(widget,x,y,&target) || target.iType!=XUI_FLOW_HIT_PORT) return UID_OK;
        return uidGraphConnect(e->document,id,uidEditorNodeWidget(e,id),hit.iNode,hit.iPort,target.iNode,target.iPort);
    }
    if (e->drag_changed) {
        int result=track_graph(e,x,y);
        if (result) return result;
    }
    if (hit.iType==XUI_FLOW_HIT_NODE || hit.iType==XUI_FLOW_HIT_PORT) {
        xui_flow_node_info_t info={.iSize=sizeof(info)};
        if (xuiFlowGraphGetNode(graph,hit.iNode,&info)) return UID_INVALID;
        if (e->drag_changed && hit.iType==XUI_FLOW_HIT_NODE)
            return uidGraphPosition(e->document,id,info.sId,info.fX,info.fY);
        return uidGraphStore(e->document,id,NULL,0,info.sId,"");
    }
    if (hit.iType==XUI_FLOW_HIT_EDGE) {
        xui_flow_edge_info_t edge={.iSize=sizeof(edge)};
        if (xuiFlowGraphGetEdge(graph,hit.iEdge,&edge)) return UID_INVALID;
        return uidGraphStore(e->document,id,NULL,0,"",edge.sId);
    }
    if (!e->drag_changed) return uidGraphStore(e->document,id,NULL,0,"","");
    xui_flow_viewport_t viewport={.iSize=sizeof(viewport)};
    if (xuiFlowGraphGetViewport(graph,&viewport)) return UID_INVALID;
    const uid_change changes[]={{id,"value.panX",uidNumber(viewport.fPanX)},
                                {id,"value.panY",uidNumber(viewport.fPanY)}};
    return uidSetProperties(e->document,changes,2);
}

static int zoom_graph(uid_editor *e,uid_id id,xui_widget widget,const xui_event_t *event)
{
    if (!(event->iModifiers&XUI_MOD_ALT) || !event->fWheelY) return 0;
    xui_flow_graph graph=xuiFlowGraphWidgetGetGraph(widget);
    xui_flow_viewport_t viewport={.iSize=sizeof(viewport)};
    if (!graph || xuiFlowGraphGetViewport(graph,&viewport) || viewport.fZoom<=0) return 0;
    double zoom=fmax(.05,fmin(8,(viewport.fZoom/e->zoom)*pow(1.15,event->fWheelY)));
    double rendered_zoom=zoom*e->zoom;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    float x=event->fX-bounds.fX,y=event->fY-bounds.fY;
    const uid_change changes[]={{id,"value.zoom",uidNumber(zoom)},
        {id,"value.panX",uidNumber(viewport.fPanX+x/rendered_zoom-x/viewport.fZoom)},
        {id,"value.panY",uidNumber(viewport.fPanY+y/rendered_zoom-y/viewport.fZoom)}};
    if (!uidEditorFlushPendingEdits(e)) report(e,uidSetProperties(e->document,changes,3));
    return 1;
}

static int scroll_code_edit(uid_editor *e,uid_id id,xui_widget code,const xui_event_t *event)
{
    if (event->iModifiers&(XUI_MOD_ALT|XUI_MOD_CTRL)) return 0;
    if (uidEditorFlushPendingEdits(e)!=UID_OK) return 1;
    float x,y,next_x,next_y;
    if (xuiCodeEditGetScroll(code,&x,&y)) return 0;
    float dx=-event->fWheelX*42*e->zoom,dy=-event->fWheelY*42*e->zoom;
    if (event->iModifiers&XUI_MOD_SHIFT) { dx+=dy; dy=0; }
    if (xuiCodeEditSetScroll(code,fmaxf(0,x+dx),fmaxf(0,y+dy)) ||
        xuiCodeEditGetScroll(code,&next_x,&next_y) || (next_x==x && next_y==y)) return 0;
    const uid_change changes[]={{id,"value.scrollX",uidNumber(next_x/e->zoom)},
                                {id,"value.scrollY",uidNumber(next_y/e->zoom)}};
    int result=uidSetProperties(e->document,changes,2);
    if (result) (void)xuiCodeEditSetScroll(code,x,y);
    report(e,result);
    return 1;
}

static int scroll_markdown(uid_editor *editor,uid_id id,xui_widget widget,const xui_event_t *event)
{
    unsigned modifier=event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_ALT|XUI_MOD_SHIFT);
    if (modifier==XUI_MOD_ALT && event->fWheelY) {
        double scale=uid_num(editor->document,id,"value.documentZoom",1);
        double next=fmin(UID_MARKDOWN_ZOOM_MAX,fmax(UID_MARKDOWN_ZOOM_MIN,scale*pow(1.1,event->fWheelY)));
        if (next!=scale && uidEditorFlushPendingEdits(editor)==UID_OK)
            report(editor,uidSetProperty(editor->document,id,"value.documentZoom",uidNumber(next)));
        return 1;
    }
    if (modifier && modifier!=XUI_MOD_SHIFT) return 0;
    double x,y;
    if (xuiDocumentViewGetScroll(widget,&x,&y)) return 0;
    double dx=-event->fWheelX*42*editor->zoom,dy=-event->fWheelY*42*editor->zoom;
    if (modifier==XUI_MOD_SHIFT) { dx+=dy; dy=0; }
    double next_x,next_y;
    if (xuiDocumentViewSetScroll(widget,fmax(0,x+dx),fmax(0,y+dy)) ||
        xuiDocumentViewGetScroll(widget,&next_x,&next_y) || (next_x==x && next_y==y)) return 0;
    invalidate(editor);
    return 1;
}

static int scroll_canvas_content(uid_editor *e, const xui_event_t *event) {
    if (e->drag) return XUI_OK;
    uid_id id = hit(e,event->fX,event->fY,0,0);
    for (uid_node_i *node = uid_node(e->document,id); node; node = uid_node(e->document,node->parent)) {
        xui_widget widget = uidEditorNodeWidget(e,node->id);
        if (widget && (!strcmp(node->type,"xui.flowGraph") || uidGraphIsWorkflow(node->type))) {
            xui_widget canvas=uidGraphCanvas(widget,uidGraphIsWorkflow(node->type));
            if (canvas && visible_at(canvas,event->fX,event->fY) &&
                zoom_graph(e,node->id,canvas,event)) return XUI_EVENT_DISPATCH_STOP;
        }
        if (widget && !strcmp(node->type,"xui.inventoryGrid") &&
            !(event->iModifiers&(XUI_MOD_ALT|XUI_MOD_CTRL)) && visible_at(widget,event->fX,event->fY)) {
            xui_scroll_model_t *scroll=xuiInventoryGridGetScrollModel(widget);
            float step=(float)uid_num(e->document,node->id,"metrics.wheelStep",48)*e->zoom;
            float dx=-event->fWheelX*step,dy=-event->fWheelY*step;
            if (event->iModifiers&XUI_MOD_SHIFT) { dx+=dy; dy=0; }
            if (scroll) {
                float x=scroll->fScrollX,y=scroll->fScrollY;
                if (!xuiScrollModelScrollBy(scroll,dx,dy) && (x!=scroll->fScrollX || y!=scroll->fScrollY)) {
                    xuiWidgetInvalidate(widget,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
                    invalidate(e);
                    return XUI_EVENT_DISPATCH_STOP;
                }
            }
        }
        if (widget && !strcmp(node->type,"xui.codeEdit") && visible_at(widget,event->fX,event->fY) &&
            scroll_code_edit(e,node->id,widget,event)) return XUI_EVENT_DISPATCH_STOP;
        if (widget && uidMarkdownKind(node->type) && visible_at(widget,event->fX,event->fY) &&
            scroll_markdown(e,node->id,widget,event)) return XUI_EVENT_DISPATCH_STOP;
        if (widget && !strcmp(node->type,"xui.tabs")) {
            xui_rect_t bounds=xuiWidgetGetWorldRect(widget), bar=xuiTabsGetTabBarRect(widget);
            float width=(float)uid_num(e->document,node->id,"metrics.tabWidth",92)*e->zoom;
            if (contains(bar,event->fX-bounds.fX,event->fY-bounds.fY) && uidEditorFlushPendingEdits(e)==UID_OK &&
                scroll_tab_strip(e,node->id,widget,-(event->fWheelX ? event->fWheelX : event->fWheelY)*fmaxf(width,24)))
                return XUI_EVENT_DISPATCH_STOP;
        }
        if (widget && !strcmp(node->type,"xui.propertyGrid") && event->fWheelY &&
            !(event->iModifiers&XUI_MOD_SHIFT) && visible_at(widget,event->fX,event->fY)) {
            uid_id gridId=node->id;
            if (uidEditorFlushPendingEdits(e)!=UID_OK) return XUI_EVENT_DISPATCH_STOP;
            node=uid_node(e->document,gridId);
            if (!node) return XUI_EVENT_DISPATCH_STOP;
            widget=uidEditorNodeWidget(e,gridId);
            float old=xuiPropertyGridGetScroll(widget);
            float next=fmaxf(0,old-event->fWheelY*48*e->zoom);
            if (!xuiPropertyGridSetScroll(widget,next)) {
                float offset=xuiPropertyGridGetScroll(widget);
                if (offset!=old) {
                    int result=uidSetProperty(e->document,gridId,"value.scrollY",uidNumber(offset/e->zoom));
                    if (result) (void)xuiPropertyGridSetScroll(widget,old);
                    report(e,result);
                    return XUI_EVENT_DISPATCH_STOP;
                }
            }
        }
        if (widget && !strcmp(node->type,"xui.terminal") && (event->fWheelX || event->fWheelY) &&
            visible_at(widget,event->fX,event->fY)) {
            const xui_scroll_model_t *model=xuiTerminalGetScrollModel(widget);
            float cell_width=0;
            if (model && xuiTerminalGetMetrics(widget,&cell_width,NULL,NULL)==XUI_OK) {
                xui_scroll_model_t scrolled=*model;
                float dx=-event->fWheelX*cell_width*3;
                float dy=-event->fWheelY*42*e->zoom;
                if (!xuiScrollModelScrollBy(&scrolled,dx,dy) &&
                    (scrolled.fScrollX!=model->fScrollX || scrolled.fScrollY!=model->fScrollY)) {
                    const uid_change changes[]={{node->id,"behavior.useScroll",uidBool(1)},
                        {node->id,"value.scrollX",uidNumber(scrolled.fScrollX/e->zoom)},
                        {node->id,"value.scrollY",uidNumber(scrolled.fScrollY/e->zoom)}};
                    if (uidEditorFlushPendingEdits(e)==UID_OK) report(e,uidSetProperties(e->document,changes,3));
                    return XUI_EVENT_DISPATCH_STOP;
                }
            }
        }
        if (widget && !strcmp(node->type,"xui.messageList") && event->fWheelY &&
            !(event->iModifiers&XUI_MOD_SHIFT) && visible_at(widget,event->fX,event->fY)) {
            uid_id messageId=node->id;
            if (uidEditorFlushPendingEdits(e)!=UID_OK) return XUI_EVENT_DISPATCH_STOP;
            node=uid_node(e->document,messageId);
            if (!node) return XUI_EVENT_DISPATCH_STOP;
            widget=uidEditorNodeWidget(e,messageId);
            float old=xuiMessageListGetScroll(widget);
            xui_message_list_metrics_t metrics;
            if (!xuiMessageListGetMetrics(widget,&metrics) &&
                !xuiMessageListScrollBy(widget,-event->fWheelY*metrics.fWheelStep)) {
                float scroll=xuiMessageListGetScroll(widget);
                if (scroll!=old) {
                    int result=uidSetProperty(e->document,messageId,"value.scrollY",uidNumber(scroll/e->zoom));
                    if (result) (void)xuiMessageListSetScroll(widget,old);
                    report(e,result);
                    return XUI_EVENT_DISPATCH_STOP;
                }
            }
        }
        if (widget && uidInputKind(node->type)==UID_INPUT_MULTILINE && visible_at(widget,event->fX,event->fY)) {
            const xui_scroll_model_t *model=xuiTextEditGetScrollModel(widget);
            if (model) {
                float dx=-event->fWheelX*42*e->zoom,dy=-event->fWheelY*42*e->zoom;
                if (event->iModifiers&XUI_MOD_SHIFT) { dx+=dy; dy=0; }
                xui_scroll_model_t scrolled=*model;
                if (!xuiScrollModelScrollBy(&scrolled,dx,dy) &&
                    (scrolled.fScrollX!=model->fScrollX || scrolled.fScrollY!=model->fScrollY)) {
                    const uid_change changes[]={
                        {node->id,"value.scrollX",uidNumber(scrolled.fScrollX/e->zoom)},
                        {node->id,"value.scrollY",uidNumber(scrolled.fScrollY/e->zoom)}};
                    if (uidEditorFlushPendingEdits(e)==UID_OK) report(e,uidSetProperties(e->document,changes,2));
                    return XUI_EVENT_DISPATCH_STOP;
                }
            }
        }
        int tree = !strcmp(node->type,"xui.treeView");
        int list=!strcmp(node->type,"xui.listView");
        int timeline=!strcmp(node->type,"xui.timeLineView");
        xui_widget table=table_view_for(e,node->id);
        xui_widget frame=tree ? xuiTreeViewGetFrameWidget(widget) :
                         list ? xuiListViewGetFrameWidget(widget) :
                         timeline ? xuiTimeLineViewGetFrameWidget(widget) :
                         table ? xuiTableViewGetFrameWidget(table) :
                         !strcmp(node->type,"xui.canvas") ? xuiCanvasGetFrameWidget(widget) : uid_scroll_frame(widget);
        if (!frame || !visible_at(xuiScrollFrameGetViewportWidget(frame),event->fX,event->fY)) continue;
        const xui_scroll_model_t *model = xuiScrollFrameGetModel(frame);
        if (!model) continue;
        int axis = timeline || table ? XUI_WHEEL_AXIS_BOTH : xuiScrollFrameGetWheelAxis(frame);
        float step = xuiScrollFrameGetWheelStep(frame);
        float dx = 0, dy = 0;
        if ((event->iModifiers & XUI_MOD_SHIFT) || axis == XUI_WHEEL_AXIS_HORIZONTAL)
            dx = -(event->fWheelX ? event->fWheelX : event->fWheelY) * step;
        else {
            if (axis == XUI_WHEEL_AXIS_BOTH) dx = -event->fWheelX * step;
            dy = -event->fWheelY * step;
        }
        xui_scroll_model_t scrolled = *model;
        if (xuiScrollModelScrollBy(&scrolled,dx,dy) != XUI_OK ||
            (scrolled.fScrollX == model->fScrollX && scrolled.fScrollY == model->fScrollY)) continue;
        if (tree || list) {
            if (uidEditorFlushPendingEdits(e) == UID_OK)
                report(e,uidSetProperty(e->document,node->id,"value.scrollY",uidNumber(scrolled.fScrollY/e->zoom)));
            return XUI_EVENT_DISPATCH_STOP;
        }
        int popup=!strcmp(node->type,"xui.popup");
        uid_id owner=node->id;
        int horizontal=scrolled.fScrollX!=model->fScrollX;
        uid_change changes[2];
        int count=0;
        /* A column may have been revealed horizontally for design. Save only the axes the wheel moved. */
        if (!table || horizontal)
            changes[count++]=(uid_change){owner,popup ? "value.scrollX" : "value.offsetX",uidNumber(scrolled.fScrollX/e->zoom)};
        if (!table || scrolled.fScrollY!=model->fScrollY)
            changes[count++]=(uid_change){owner,popup ? "value.scrollY" : "value.offsetY",uidNumber(scrolled.fScrollY/e->zoom)};
        if (uidEditorFlushPendingEdits(e) == UID_OK) {
            int result=uidSetProperties(e->document,changes,count);
            if (!result && table && horizontal && e->selected[0]==owner &&
                selected_part_kind(e)==OUTLINE_TABLE_COLUMN) {
                e->table_reveal=TABLE_REVEAL_HOLD_SCROLL;
                e->refresh=1;
                invalidate(e);
            }
            report(e,result);
        }
        return XUI_EVENT_DISPATCH_STOP;
    }
    return XUI_OK;
}
static uint32_t dock_float_edges(xui_rect_t frame,float border,float x,float y)
{
    float grip=fmaxf(5,border+5);
    uint32_t edges=0;
    if (x-frame.fX<grip) edges|=XUI_WINDOW_EDGE_LEFT;
    if (frame.fX+frame.fW-x<=grip) edges|=XUI_WINDOW_EDGE_RIGHT;
    if (y-frame.fY<fminf(4,grip)) edges|=XUI_WINDOW_EDGE_TOP;
    if (frame.fY+frame.fH-y<=grip) edges|=XUI_WINDOW_EDGE_BOTTOM;
    return edges;
}

static xui_widget dock_edit_target(xui_widget dock,float x,float y,xui_dock_hit_t *hit)
{
    enum { FLOAT_FRAME = -1, FLOAT_CLOSE = -2 };
    *hit=(xui_dock_hit_t){.iSize=sizeof(*hit)};
    xui_dock_window_info_t front=raised_dock_window_at(dock,x,y,0);
    if (front.pHostWidget) {
        hit->iWindow=front.iWindow;
        if (visible_at(front.pCloseButtonWidget,x,y)) {
            hit->iType=FLOAT_CLOSE;
            return front.pCloseButtonWidget;
        }
        xui_dock_panel_metrics_t metrics={.iSize=sizeof(metrics)};
        if (xuiDockPanelGetMetrics(dock,&metrics)!=XUI_OK) return NULL;
        xui_rect_t frame=xuiWidgetGetWorldRect(front.pHostWidget);
        uint32_t edges=dock_float_edges(frame,metrics.fFloatBorderWidth,x,y);
        if ((front.bResizable && (edges&front.iResizeEdges)) ||
            (front.bMovable && y-frame.fY<metrics.fFloatTitleHeight)) {
            hit->iType=FLOAT_FRAME;
            return front.pHostWidget;
        }
        return NULL;
    }
    if (!visible_at(dock,x,y)) return NULL;
    xui_rect_t bounds=xuiWidgetGetWorldRect(dock);
    if (xuiDockPanelHitTest(dock,x-bounds.fX,y-bounds.fY,hit)!=XUI_OK) return NULL;
    switch (hit->iType) {
    case XUI_DOCK_PANEL_HIT_SPLITTER:
    case XUI_DOCK_PANEL_HIT_PANE_TAB:
    case XUI_DOCK_PANEL_HIT_PANE_CAPTION:
    case XUI_DOCK_PANEL_HIT_PANE_PIN:
    case XUI_DOCK_PANEL_HIT_PANE_CLOSE:
    case XUI_DOCK_PANEL_HIT_PANE_TAB_CLOSE:
    case XUI_DOCK_PANEL_HIT_PANE_OPTION:
    case XUI_DOCK_PANEL_HIT_PANE_OVERFLOW:
    case XUI_DOCK_PANEL_HIT_PANE_SCROLL_BACKWARD:
    case XUI_DOCK_PANEL_HIT_PANE_SCROLL_FORWARD:
    case XUI_DOCK_PANEL_HIT_AUTO_HIDE_PIN:
    case XUI_DOCK_PANEL_HIT_AUTO_HIDE_CLOSE:
        return dock;
    default:
        return NULL;
    }
}

static int dispatch_native_edit(uid_editor *e,const xui_event_t *event)
{
    xui_event_t native_event=*event;
    native_event.pTarget=e->native_event_target;
    return xuiDispatchEvent(e->host.xui,&native_event);
}

typedef struct canvas_picker {
    xui_widget widget, popup, target;
    int kind, open;
} canvas_picker;
enum { PICKER_COMBO, PICKER_CASCADER, PICKER_COLOR, PICKER_DATE };

static canvas_picker design_picker(uid_editor *e,uid_id id)
{
    const uid_node_i *node=uid_node(e->document,id);
    if (!node) return (canvas_picker){0};
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!widget) return (canvas_picker){0};
    if (!strcmp(node->type,"xui.comboBox"))
        return (canvas_picker){widget,xuiComboBoxGetPopupWidget(widget),xuiComboBoxGetMenuWidget(widget),
                               PICKER_COMBO,xuiComboBoxIsOpen(widget)};
    if (!strcmp(node->type,"xui.cascader"))
        return (canvas_picker){widget,xuiCascaderGetPopupWidget(widget),xuiCascaderGetPanelWidget(widget),
                               PICKER_CASCADER,xuiCascaderIsOpen(widget)};
    if (!strcmp(node->type,"xui.colorPicker"))
        return (canvas_picker){widget,xuiColorPickerGetPopupWidget(widget),xuiColorPickerGetPanelWidget(widget),
                               PICKER_COLOR,xuiColorPickerIsOpen(widget)};
    if (!strcmp(node->type,"xui.datePicker"))
        return (canvas_picker){widget,xuiDatePickerGetPopupWidget(widget),xuiDatePickerGetPanelWidget(widget),
                               PICKER_DATE,xuiDatePickerIsOpen(widget)};
    return (canvas_picker){0};
}

static picker_value picker_selection(canvas_picker picker)
{
    if (picker.kind==PICKER_COLOR) return (picker_value){xuiColorPickerGetColor(picker.widget),0,1};
    if (picker.kind==PICKER_DATE) {
        picker_value value={0};
        value.has_value=xuiDatePickerHasValue(picker.widget);
        if (!value.has_value) return value;
        if (uidDatePickerIsRange(xuiDatePickerGetMode(picker.widget)))
            (void)xuiDatePickerGetRangeValue(picker.widget,&value.first,&value.last);
        else value.first=xuiDatePickerGetValue(picker.widget);
        return value;
    }
    int selected=picker.kind==PICKER_CASCADER ? xuiCascaderGetSelectedLeaf(picker.widget) :
                                               xuiComboBoxGetSelected(picker.widget);
    return (picker_value){selected,0,selected>=0};
}

static int picker_has_focus(uid_editor *e,canvas_picker picker)
{
    for (xui_widget focus=xuiGetFocusWidget(e->host.xui);focus;focus=xuiWidgetGetParent(focus))
        if (focus==picker.widget || focus==picker.target) return 1;
    return 0;
}

static void end_picker(uid_editor *e,canvas_picker picker)
{
    e->picker_node=0;
    if (picker_has_focus(e,picker)) (void)xuiSetFocusWidget(e->host.xui,e->overlay);
}

static int picker_pointer_up(xui_widget widget,const xui_event_t *event,void *user)
{
    (void)widget;
    uid_editor *e=user;
    /* Observe release before the native panel updates the value and ends capture. */
    if (event->iPhase==XUI_EVENT_PHASE_CAPTURE && e->drag==DRAG_PICKER_NATIVE &&
        event->pTarget==e->native_event_target && event->iButton==XUI_POINTER_BUTTON_LEFT &&
        event->iPointerId==e->picker_pointer && event->iPointerType==e->picker_pointer_type)
        e->picker_released=1;
    return XUI_OK;
}

static int canvas_picker_input(uid_editor *e,const xui_event_t *event)
{
    int down=event->iType==XUI_EVENT_POINTER_DOWN;
    int double_click=event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK;
    int wheel=event->iType==XUI_EVENT_POINTER_WHEEL;
    if (!(down || double_click || event->iType==XUI_EVENT_POINTER_MOVE || wheel) ||
        e->selection_count!=1 || *e->tool || (event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT)) ||
        ((down || double_click) && event->iButton!=XUI_POINTER_BUTTON_LEFT)) return 0;
    uid_id id=e->selected[0];
    canvas_picker picker=design_picker(e,id);
    if (!picker.open || !picker.popup || !visible_at(picker.target,event->fX,event->fY) ||
        !xuiWidgetGetEffectiveEnabled(picker.widget)) return 0;
    /* Only the popup in front at this position can receive forwarded input. */
    for (xui_widget sibling=xuiWidgetGetNextSibling(picker.popup);sibling;sibling=xuiWidgetGetNextSibling(sibling))
        if (visible_at(sibling,event->fX,event->fY)) return 0;
    if (double_click) return 1;
    uint64_t revision=uidDocumentRevision(e->document);
    int session=picker.kind==PICKER_COLOR || picker.kind==PICKER_DATE;
    if ((down || (wheel && session)) &&
        (uidEditorFlushPendingEdits(e)!=UID_OK || revision!=uidDocumentRevision(e->document))) return 1;
    if (down || (wheel && session)) {
        if (down && session && xuiWidgetSetEventHandler(picker.popup,XUI_EVENT_POINTER_UP,picker_pointer_up,e)!=XUI_OK) {
            report(e,UID_ERROR);
            return 1;
        }
        if (id!=e->picker_node || revision!=e->picker_revision || e->zoom!=e->picker_zoom) {
            e->picker_original=picker_selection(picker);
            e->picker_revision=revision;
            e->picker_zoom=e->zoom;
        }
        e->picker_node=id;
        if (down && picker.kind==PICKER_DATE && !picker_has_focus(e,picker))
            (void)xuiSetFocusWidget(e->host.xui,picker.target);
    }
    xui_event_t native_event=*event;
    native_event.pTarget=picker.target;
    int result=xuiDispatchEvent(e->host.xui,&native_event);
    if (down && xuiGetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType)==picker.target) {
        e->drag=DRAG_PICKER_NATIVE;
        e->drag_parent=id;
        e->native_event_target=picker.target;
        e->picker_released=!session;
        e->picker_pointer=event->iPointerId;
        e->picker_pointer_type=event->iPointerType;
    } else if (down && !session) end_picker(e,picker);
    if (result) report(e,result);
    invalidate(e);
    return 1;
}

static int apply_picker_selection(uid_editor *e,uid_id id,canvas_picker picker,picker_value value)
{
    xui_widget widget=picker.widget;
    if (picker.kind==PICKER_COLOR) {
        uint32_t color=(uint32_t)value.first;
        char hex[10];
        snprintf(hex,sizeof(hex),"#%08X",(unsigned)color);
        const uid_change changes[]={{id,"value.color",uidColor(color)},{id,"value.hex",uidString(hex)}};
        return uidSetProperties(e->document,changes,2);
    }
    if (picker.kind==PICKER_DATE) {
        uid_change changes[3]={{id,"value.hasValue",uidBool(value.has_value)}};
        if (!value.has_value) return uidSetProperties(e->document,changes,1);
        int mode=xuiDatePickerGetMode(widget),range=uidDatePickerIsRange(mode);
        char first[32],last[32];
        uidTableEditorFormatDate(value.first,mode,first,sizeof(first));
        changes[1]=(uid_change){id,range ? "value.rangeStart" : "value.value",uidString(first)};
        if (range) {
            uidTableEditorFormatDate(value.last,mode,last,sizeof(last));
            changes[2]=(uid_change){id,"value.rangeEnd",uidString(last)};
        }
        return uidSetProperties(e->document,changes,range ? 3 : 2);
    }
    int selected=(int)value.first;
    if (selected<0) return UID_OK;
    if (picker.kind==PICKER_CASCADER) {
        uid_tree_items items;
        int result=uidCascaderItemsGet(e->document,id,&items);
        if (result) return result;
        int chosen=selected<items.count ? items.items[selected].id : -1;
        uidTreeItemsClear(&items);
        return chosen<0 ? UID_INVALID : uidSetProperty(e->document,id,"data.selectedPath",uidNumber(chosen));
    }
    uid_combo_items items;
    int result=uidComboItemsGet(e->document,id,&items);
    if (result) return result;
    int item_value=0;
    if (!uidComboSelectable(&items,selected)) result=UID_INVALID;
    else {
        item_value=items.items[selected].iValue;
        if (uid_num(e->document,id,"behavior.useValue",0) && uidComboIndexForValue(&items,item_value)!=selected)
            result=uid_fail(e->context,UID_CONFLICT,"选项值与前面的选项重复。请在选项表单中改用唯一的值，或按序号选中。");
    }
    uidComboItemsClear(&items);
    if (result) return result;
    const uid_change changes[]={
        {id,"data.selected",uidNumber(selected)},{id,"data.selectedValue",uidNumber(item_value)},
        {id,"data.noSelection",uidBool(0)},{id,"text.inputText",uidString(xuiComboBoxGetText(widget))}
    };
    return uidSetProperties(e->document,changes,xuiComboBoxGetMode(widget)==XUI_COMBOBOX_MODE_EDIT ? 4 : 3);
}

static int finish_picker_edit(uid_editor *e)
{
    uid_id id=e->picker_node;
    canvas_picker picker=design_picker(e,id);
    if (!picker.widget) { e->picker_node=0; return UID_OK; }
    picker_value before=e->picker_original, after=picker_selection(picker);
    int changed=after.first!=before.first || after.last!=before.last || after.has_value!=before.has_value;
    /* Keep the authored popup preview open after native confirmation or cancellation. */
    if (!picker.open) e->refresh=1;
    if (changed || !picker.open || picker.kind==PICKER_COMBO || picker.kind==PICKER_CASCADER)
        end_picker(e,picker);
    return changed ? apply_picker_selection(e,id,picker,after) : UID_OK;
}

static int begin_dock_native(uid_editor *e,uid_id id,const xui_event_t *event)
{
    for (const uid_node_i *node=uid_node(e->document,id);node;node=uid_node(e->document,node->parent)) {
        if (strcmp(node->type,"xui.dockPanel")) continue;
        uid_id owner=node->id;
        xui_widget dock=uidEditorNodeWidget(e,owner);
        if (!dock) continue;
        xui_dock_hit_t hit;
        xui_widget target=dock_edit_target(dock,event->fX,event->fY,&hit);
        if (!target) continue;
        for (int i=0;i<e->dock_preview_count;++i) {
            dock_preview *preview=&e->dock_previews[i];
            if (preview->owner!=owner || !preview->authored) continue;
            /* Native gestures save the whole layout. Start from the authored state
               so an unrelated gesture cannot persist a temporarily revealed window. */
            int result=uidEditorSelect(e,owner,0);
            if (!result) result=xuiDockPanelLoadState(dock,preview->authored);
            if (!result) result=xuiLayout(e->host.xui);
            if (result) { (void)report(e,result); return 1; }
            xuiDockPanelStateFree(preview->authored);
            preview->authored=NULL;
            xui_dock_hit_t original=hit;
            target=dock_edit_target(dock,event->fX,event->fY,&hit);
            if (!target || hit.iType!=original.iType || hit.iWindow!=original.iWindow || hit.iRegion!=original.iRegion)
                return 1;
            if (hit.iType==XUI_DOCK_PANEL_HIT_SPLITTER &&
                (hit.tRect.fX!=original.tRect.fX || hit.tRect.fY!=original.tRect.fY ||
                 hit.tRect.fW!=original.tRect.fW || hit.tRect.fH!=original.tRect.fH)) return 1;
            break;
        }
        if (e->selection_count!=1 || e->selected[0]!=owner) (void)uidEditorSelect(e,owner,0);
        e->drag=DRAG_DOCK_NATIVE;
        e->drag_parent=owner;
        e->native_event_target=target;
        e->native_change_count=xuiDockPanelGetChangeCount(dock);
        int result=dispatch_native_edit(e,event);
        if (result) { e->drag=0; e->native_event_target=NULL; report(e,result); }
        invalidate(e);
        return 1;
    }
    return 0;
}

static const uid_menu_item *menu_child_at(const uid_menu_data *data,int parent,int index) {
    for (int i=0;index>=0 && i<data->count;++i)
        if (data->items[i].parent==parent && index--==0) return &data->items[i];
    return NULL;
}

static int canvas_menu_member(uid_editor *e,uid_id id,int kind,const xui_event_t *event,int *part) {
    xui_widget widget=uidEditorNodeWidget(e,id);
    int row=canvas_menu_row(canvas_menu(widget),0,event->fX,event->fY);
    int dropdown=kind==UID_MENU_BAR && row>=0;
    if (row<0 && kind==UID_MENU_BAR)
        row=canvas_menu_row(widget,1,event->fX,event->fY);
    if (row<0) return 0;
    uid_menu_data data;
    int result=uidMenuDataGet(e->document,id,kind,&data);
    if (result) return 0;
    int parent=0;
    if (dropdown) {
        int open=(int)uid_num(e->document,id,"data.openIndex",-1);
        const uid_menu_item *title=menu_child_at(&data,0,open);
        parent=title ? title->id : -1;
    }
    const uid_menu_item *item=menu_child_at(&data,parent,row);
    int member=item ? item->id : 0;
    if (item) *part=item->part;
    uidMenuDataClear(&data);
    return member;
}

static int dock_member_at(uid_editor *e,uid_id owner,float x,float y)
{
    const uid_node_i *node=uid_node(e->document,owner);
    if (!node || strcmp(node->type,"xui.dockPanel")) return 0;
    xui_widget dock=uidEditorNodeWidget(e,owner);
    xui_dock_window_info_t raised=raised_dock_window_at(dock,x,y,1);
    if (raised.pHostWidget && raised.iState==XUI_DOCK_PANEL_WINDOW_FLOATING) {
        xui_dock_panel_metrics_t metrics={.iSize=sizeof(metrics)};
        if (visible_at(raised.pCloseButtonWidget,x,y) ||
            xuiDockPanelGetMetrics(dock,&metrics)!=XUI_OK) return 0;
        xui_rect_t frame=xuiWidgetGetWorldRect(raised.pHostWidget), client=xuiWidgetGetWorldRect(raised.pClientWidget);
        if (x<client.fX || x>=client.fX+client.fW || y<frame.fY+metrics.fFloatBorderWidth || y>=client.fY ||
            (raised.bResizable && (dock_float_edges(frame,metrics.fFloatBorderWidth,x,y)&raised.iResizeEdges)))
            return 0;
        return (int)(intptr_t)raised.pUser;
    }
    if (!visible_at(dock,x,y)) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(dock);
    xui_dock_hit_t hit={.iSize=sizeof(hit)};
    if (xuiDockPanelHitTest(dock,x-bounds.fX,y-bounds.fY,&hit)!=XUI_OK) return 0;
    switch (hit.iType) {
    case XUI_DOCK_PANEL_HIT_PANE_TAB:
    case XUI_DOCK_PANEL_HIT_PANE_CAPTION:
    case XUI_DOCK_PANEL_HIT_AUTO_HIDE:
    case XUI_DOCK_PANEL_HIT_AUTO_HIDE_PANEL:
        return (int)(intptr_t)xuiDockPanelGetWindowUserData(dock,hit.iWindow);
    default:
        return 0;
    }
}

static int edit_dock_member(uid_editor *e,uid_id owner,int member)
{
    if (member<=0) return 0;
    if ((e->selection_count==1 && e->selected[0]==owner) || uidEditorSelect(e,owner,0)==UID_OK) {
        e->dock_window_hint=member;
        (void)edit_property(e,"windows",1);
        e->dock_window_hint=0;
    }
    return 1;
}

static int section_member_at(uid_editor *e,uid_id owner,int kind,float x,float y)
{
    xui_widget widget=uidEditorNodeWidget(e,owner);
    if (!kind || !visible_at(widget,x,y)) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    float local_x=x-bounds.fX, local_y=y-bounds.fY;
    int index;
    if (kind==UID_SECTION_CAROUSEL) {
        index=uidCarouselHit(widget,local_x,local_y,0);
        if (index<0) {
            if (uidCarouselHit(widget,local_x,local_y,1)>=0) return 0;
            int current=xuiCarouselGetCurrent(widget);
            if (!visible_at(section_client(widget,kind,current),x,y)) return 0;
            index=current;
        }
    } else {
        index=section_header_index(widget,kind,local_x,local_y);
        if (index>=0 && kind==UID_SECTION_TABS &&
            (contains_positive(xuiTabsGetCloseRect(widget,index),local_x,local_y) ||
             contains_positive(xuiTabsGetOverflowRect(widget),local_x,local_y))) return 0;
    }
    return index>=0 ? (int)(intptr_t)xuiWidgetGetUserData(section_client(widget,kind,index)) : 0;
}

static void edit_section_member(uid_editor *e,uid_id owner,int member)
{
    const uid_node_i *node=uid_node(e->document,owner);
    int kind=node ? uidSectionKind(node->type) : UID_SECTION_NONE;
    if (kind && member>0 && select_outline_part(e,owner,member)==UID_OK)
        (void)edit_property(e,uidSectionProperty(kind),1);
}

static int chart_item_at(uid_editor *e,uid_id id,float x,float y,xui_chart_hit_t *item)
{
    const uid_node_i *node=uid_node(e->document,id);
    xui_widget chart=node && !strcmp(node->type,"xui.chart") ? uidEditorNodeWidget(e,id) : NULL;
    if (!chart) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(chart);
    *item=(xui_chart_hit_t){.iSize=sizeof(*item)};
    return xuiChartHitTest(chart,x-bounds.fX,y-bounds.fY,item)==XUI_OK && item->iSeries>=0 &&
           (item->iPart==XUI_CHART_HIT_LEGEND || (item->iPart==XUI_CHART_HIT_SERIES && item->iItem>=0));
}

static void clear_chart_drag(uid_editor *e)
{
    if (!e->chart_drag) return;
    uidChartDataClear(&e->chart_drag->data);
    free(e->chart_drag);
    e->chart_drag=NULL;
}

static int begin_chart_point_drag(uid_editor *e, uid_id id, const xui_event_t *event)
{
    xui_chart_hit_t hit;
    if (!chart_item_at(e,id,event->fX,event->fY,&hit) || hit.iPart!=XUI_CHART_HIT_SERIES) return 0;
    xui_widget chart=uidEditorNodeWidget(e,id);
    if (!visible_at(chart,event->fX,event->fY) || !xuiWidgetGetEffectiveEnabled(chart)) return 1;
    int type=xuiChartGetSeriesType(chart,hit.iSeries);
    if (type==XUI_CHART_SERIES_PIE) return 0;
    int horizontal=type==XUI_CHART_SERIES_BAR && xuiChartGetBarDirection(chart)==XUI_CHART_BAR_HORIZONTAL;
    int move_x=!horizontal && xuiChartGetXAxis(chart)==XUI_CHART_AXIS_VALUE;
    int move_y=horizontal || xuiChartGetYAxis(chart)==XUI_CHART_AXIS_VALUE;
    if (!move_x && !move_y) return 0;
    xui_rect_t plot=xuiChartGetPlotRect(chart);
    double range[4];
    int fixed=xuiChartGetViewRange(chart,&range[0],&range[1],&range[2],&range[3]);
    if (plot.fW<=0 || plot.fH<=0 || fixed<0 || !uidChartRangeValid(0,range)) return 1;
    int result=UID_OK;
    if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part) result=uidEditorSelect(e,id,0);
    chart_point_drag *drag=NULL;
    if (!result) {
        drag=calloc(1,sizeof(*drag));
        if (!drag) result=UID_ERROR;
    }
    if (result) { report(e,result); return 1; }
    e->chart_drag=drag;
    result=uidChartDataGet(e->document,id,&drag->data);
    if (!result && hit.iSeries>=drag->data.series_count) result=UID_CONFLICT;
    if (!result) {
        const uid_chart_series *series=&drag->data.series[hit.iSeries];
        uid_chart_style style=uidChartStyle(e->document,id);
        drag->series_color=uidChartSeriesColor(&style,series);
        drag->point=-1;
        for (int i=0;i<drag->data.point_count;++i) {
            const uid_chart_point *point=&drag->data.points[i];
            if (point->series!=series->id) continue;
            if (drag->count==hit.iItem) drag->point=i;
            drag->native[drag->count++]=uidChartNativePoint(point,drag->series_color);
        }
        if (drag->point<0) result=UID_CONFLICT;
    }
    if (!result) result=xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,e->overlay);
    if (result) {
        clear_chart_drag(e);
        report(e,result);
        return 1;
    }
    drag->series=hit.iSeries;
    drag->row=hit.iItem;
    drag->move_x=move_x;
    drag->move_y=move_y;
    drag->horizontal=horizontal;
    drag->frozen=fixed;
    drag->initial_x=drag->data.points[drag->point].x;
    drag->initial_y=drag->data.points[drag->point].y;
    drag->plot=plot;
    memcpy(drag->range,range,sizeof(range));
    e->drag=DRAG_CHART_POINT;
    e->drag_parent=id;
    e->collection_revision=uidDocumentRevision(e->document);
    e->collection_pointer=event->iPointerId;
    e->collection_pointer_type=event->iPointerType;
    e->display_drag_zoom=e->zoom;
    invalidate(e);
    return 1;
}

static double chart_drag_coordinate(double initial, double delta, double length, const double range[2])
{
    if (delta==0) return initial;
    double value=initial+delta/length*(range[1]-range[0]);
    return fmin(fmin(range[1],UID_CHART_COORD_LIMIT),fmax(fmax(range[0],-UID_CHART_COORD_LIMIT),value));
}

static int move_chart_point(uid_editor *e,float x,float y,int apply)
{
    chart_point_drag *drag=e->chart_drag;
    uid_chart_point *point=&drag->data.points[drag->point];
    double dx=x-e->start_x, dy=e->start_y-y;
    double next_x=drag->move_x ? chart_drag_coordinate(drag->initial_x,dx,drag->plot.fW,drag->range) : drag->initial_x;
    double next_y=drag->initial_y;
    if (drag->move_y)
        next_y=drag->horizontal ? chart_drag_coordinate(next_y,dx,drag->plot.fW,drag->range) :
                                 chart_drag_coordinate(next_y,dy,drag->plot.fH,drag->range+2);
    int changed=next_x!=point->x || next_y!=point->y;
    point->x=next_x;
    point->y=next_y;
    if (apply) {
        if (next_x==drag->initial_x && next_y==drag->initial_y) return UID_OK;
        char *json=NULL;
        int result=uidChartPointsWrite(&drag->data,&json);
        if (!result) result=uidSetProperty(e->document,e->drag_parent,"data.series",uidArray(json));
        uidFree(json);
        return result;
    }
    if (!changed) return UID_OK;
    xui_widget chart=uidEditorNodeWidget(e,e->drag_parent);
    if (!drag->frozen) {
        /* Use the original scale throughout the gesture, even when moving an extreme point. */
        int result=xuiChartSetViewRange(chart,drag->range[0],drag->range[1],drag->range[2],drag->range[3]);
        if (result) return result;
        drag->frozen=1;
    }
    drag->native[drag->row]=uidChartNativePoint(point,drag->series_color);
    return xuiChartSetSeriesData(chart,drag->series,drag->native,drag->count);
}

static int edit_chart_item(uid_editor *e,uid_id id,const xui_chart_hit_t *item)
{
    if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part) {
        int result=uidEditorSelect(e,id,0);
        if (result) return result;
    }
    e->chart_hint=item;
    int result=edit_property(e,item->iPart==XUI_CHART_HIT_LEGEND ? "data.seriesList" : "data.series",0);
    e->chart_hint=NULL;
    return result;
}

static int edit_inventory_slot(uid_editor *e,uid_id id,int slot,int selection)
{
    if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part) {
        int result=uidEditorSelect(e,id,0);
        if (result) return result;
    }
    e->inventory_slot_hint=slot+1;
    int result=edit_property(e,selection ? "data.selectedSlots" : "data.slots",0);
    e->inventory_slot_hint=0;
    return result;
}

static int edit_collection_member(uid_editor *e, uid_id id, const xui_event_t *event)
{
    if (event->iButton!=XUI_POINTER_BUTTON_LEFT) return 0;
    const uid_node_i *node=uid_node(e->document,id);
    if (!node) return 0;
    int menu=uidMenuKind(node->type);
    const char *property;
    int *hint, member, absent=0;
    if (!strcmp(node->type,"xui.listView") || !strcmp(node->type,"xui.treeView")) {
        int tree;
        member=collection_row_at(e,id,event->fX,event->fY,NULL,&tree);
        if (member<0) return 0;
        if (tree) {
            if (tree_decoration_at(uidEditorNodeWidget(e,id),event->fX,event->fY,NULL)) return 1;
            hint=&e->tree_node_hint;
            property="nodes";
            absent=-1;
        } else {
            ++member;
            hint=&e->list_row_hint;
            property="items";
        }
    } else if (!strcmp(node->type,"xui.inventoryGrid")) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return 1; }
        int slot=inventory_slot(uidEditorNodeWidget(e,id),event->fX,event->fY);
        if (slot<0) return 0;
        (void)edit_inventory_slot(e,id,slot,0);
        return 1;
    } else if (!strcmp(node->type,"xui.chart")) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return 1; }
        xui_chart_hit_t item;
        if (!chart_item_at(e,id,event->fX,event->fY,&item)) return 0;
        (void)edit_chart_item(e,id,&item);
        return 1;
    } else if (!strcmp(node->type,"xui.dockPanel")) {
        return edit_dock_member(e,id,dock_member_at(e,id,event->fX,event->fY));
    } else if (menu) {
        int part=UID_MENU_ITEMS;
        member=canvas_menu_member(e,id,menu,event,&part);
        hint=&e->menu_item_hint;
        property=uidMenuKeys[part];
    } else return 0;
    if (member<=absent) return 0;
    if ((e->selection_count==1 && e->selected[0]==id) || uidEditorSelect(e,id,0)==UID_OK) {
        *hint=member;
        (void)edit_property(e,property,1);
        *hint=absent;
    }
    return 1;
}

static int begin_split_native(uid_editor *e, uid_id id, const xui_event_t *event) {
    for (const uid_node_i *node=uid_node(e->document,id);node;node=uid_node(e->document,node->parent)) {
        if (strcmp(node->type,"xui.splitLayout")) continue;
        xui_widget split=uidEditorNodeWidget(e,node->id);
        if (!visible_at(split,event->fX,event->fY)) continue;
        xui_rect_t bounds=xuiWidgetGetWorldRect(split);
        for (int i=0;i+1<xuiSplitLayoutGetPaneCount(split);++i) {
            xui_rect_t divider=xuiSplitLayoutGetDividerHitRect(split,i);
            if (!contains_positive(divider,event->fX-bounds.fX,event->fY-bounds.fY)) continue;
            if (e->selection_count!=1 || e->selected[0]!=node->id) (void)uidEditorSelect(e,node->id,0);
            e->drag=DRAG_SPLIT_NATIVE;
            e->drag_parent=node->id;
            e->split_divider=i;
            e->native_event_target=split;
            e->native_change_count=xuiSplitLayoutGetChangeCount(split);
            int result=dispatch_native_edit(e,event);
            if (result) { e->drag=0; e->native_event_target=NULL; report(e,result); }
            invalidate(e);
            return 1;
        }
    }
    return 0;
}

static int native_pointer_up(xui_widget widget, const xui_event_t *event, void *user) {
    uid_editor *e=user;
    (void)widget;
    if (event->iPhase!=XUI_EVENT_PHASE_CAPTURE || event->pTarget!=e->native_event_target ||
        event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    if (e->drag==DRAG_TABLE_NATIVE &&
        event->iPointerId==e->table_pointer_id && event->iPointerType==e->table_pointer_type &&
        xuiGetPointerCaptureEx(e->host.xui,e->table_pointer_id,e->table_pointer_type)==e->native_event_target)
        e->table_released=1;
    if (e->drag==DRAG_SCALAR_NATIVE &&
        event->iPointerId==e->scalar_drag.pointer && event->iPointerType==e->scalar_drag.pointer_type &&
        xuiGetPointerCaptureEx(e->host.xui,e->scalar_drag.pointer,e->scalar_drag.pointer_type)==e->native_event_target)
        e->scalar_drag.released=1;
    return XUI_OK;
}

static void end_table_capture(uid_editor *e) {
    (void)xuiReleasePointerCaptureEx(e->host.xui,e->table_pointer_id,e->table_pointer_type,e->native_event_target);
    e->native_event_target=NULL;
    e->drag=0;
}

static int table_header_edit(uid_editor *e, uid_id id, const xui_event_t *event) {
    xui_widget table=table_view_for(e,id);
    if (!table || event->iButton!=XUI_POINTER_BUTTON_LEFT) return 0;
    int edge;
    int index=table_header_hit(table,event->fX,event->fY,&edge);
    const xui_table_view_column_t *column=xuiTableViewGetColumn(table,index);
    if (!column) return 0;
    int column_id=column->iId;
    if (select_outline_part(e,id,column_id)!=UID_OK) return 1;
    if (event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK) {
        (void)edit_property(e,"columns",1);
    } else if (edge) {
        e->drag=DRAG_TABLE_NATIVE;
        e->drag_parent=id;
        e->table_drag_column_id=column_id;
        e->table_column_index=index;
        e->table_start_width=xuiTableViewGetColumnWidth(table,index);
        e->table_drag_zoom=e->zoom;
        e->table_drag_revision=uidDocumentRevision(e->document);
        e->table_pointer_type=event->iPointerType;
        e->table_pointer_id=event->iPointerId;
        e->table_released=0;
        e->native_event_target=table;
        e->native_change_count=xuiTableViewGetColumnResizeCount(table);
        int result=dispatch_native_edit(e,event);
        /* The native table captures the pointer. Keep Escape and IDE shortcuts on the overlay. */
        if (!result) result=xuiSetFocusWidget(e->host.xui,e->overlay);
        if (result) {
            end_table_capture(e);
            report(e,result);
        }
    }
    return 1;
}

static int capture_table_width(uid_editor *e, xui_widget table) {
    const xui_table_view_column_t *column=xuiTableViewGetColumn(table,e->table_column_index);
    float width=xuiTableViewGetColumnWidth(table,e->table_column_index);
    if (!column || column->iId!=e->table_drag_column_id || width==e->table_start_width) return UID_OK;
    uid_table_columns columns;
    int result=read_table_columns(e->document,e->drag_parent,&columns);
    if (result) return result;
    int index=table_column_index(&columns,column->iId);
    if (index>=0) {
        uid_table_column *item=&columns.items[index];
        float zoom=e->table_drag_zoom;
        double logical=fmin(65536,width/(double)zoom);
        if (item->has_limits && width==(float)(item->maximum*zoom)) logical=item->maximum;
        else if (item->has_limits && width==(float)(item->minimum*zoom)) logical=item->minimum;
        result=update_table_column(e,e->drag_parent,&columns,index,uidNumber(logical));
    }
    uidTableColumnsClear(&columns);
    return result;
}

static int begin_spacing(uid_editor *e,const xui_event_t *event) {
    spacing_guide guide;
    xui_widget host=spacing_hit(e,event->fX,event->fY,&guide);
    if (!host) return 0;
    uid_id id=e->selected[0];
    const uid_node_i *node=uid_node(e->document,id);
    const char *key=spacing_properties[guide.metric].key;
    const uid_property_desc *property=uidFindProperty(e->context,node->type,key);
    if (!property || (property->flags&UID_READONLY)) return 0;
    xui_layout_t layout=xuiWidgetGetLayout(host);
    const double current[]={layout.tPadding.fLeft,layout.tPadding.fTop,layout.tPadding.fRight,
                            layout.tPadding.fBottom,layout.fGap,layout.tMargin.fLeft,layout.tMargin.fTop,
                            layout.tMargin.fRight,layout.tMargin.fBottom};
    double initial=uidLayoutHas(e->document,id,key) ? uid_num(e->document,id,key,0) : current[guide.metric]/e->zoom;
    int result=xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,e->overlay);
    if (result!=XUI_OK) { report(e,UID_ERROR); return 1; }
    e->spacing=(spacing_drag){.host=host,.hosts=spacing_hosts(e),.node=id,.revision=uidDocumentRevision(e->document),
        .pointer_id=event->iPointerId,.pointer_type=event->iPointerType,.metric=guide.metric,.vertical=guide.vertical,
        .zoom=e->zoom,.initial=initial,.value=initial,.minimum=property->minimum,.maximum=property->maximum};
    e->drag=DRAG_LAYOUT_SPACING;
    invalidate(e);
    return 1;
}

static int track_spacing(uid_editor *e,const xui_event_t *event) {
    spacing_drag *drag=&e->spacing;
    e->current_x=event->fX;
    e->current_y=event->fY;
    double delta=drag->vertical ? e->current_x-e->start_x : e->current_y-e->start_y;
    if (drag->metric==SPACING_RIGHT || drag->metric==SPACING_BOTTOM ||
        drag->metric==SPACING_MARGIN_RIGHT || drag->metric==SPACING_MARGIN_BOTTOM) delta=-delta;
    double value=fmax(drag->minimum,fmin(drag->maximum,drag->initial+delta/drag->zoom));
    if (drag->value==value) return UID_OK;
    float pixels=(float)(value*drag->zoom);
    for (int i=0;i<drag->hosts.count;++i) {
        xui_widget host=uidXuiLayoutHostAt(&drag->hosts,i);
        if (!host) continue;
        int result;
        if (drag->metric==SPACING_GAP) {
            result=xuiWidgetSetGap(host,pixels);
        } else {
            int margin=drag->metric>=SPACING_MARGIN_LEFT;
            xui_layout_t layout=xuiWidgetGetLayout(host);
            xui_thickness_t insets=margin ? layout.tMargin : layout.tPadding;
            int *sides[]={&insets.fLeft,&insets.fTop,&insets.fRight,&insets.fBottom};
            *sides[margin ? drag->metric-SPACING_MARGIN_LEFT : drag->metric]=(int)lround(value*drag->zoom);
            result=margin ? xuiWidgetSetMargin(host,insets) : xuiWidgetSetPadding(host,insets);
        }
        if (result!=XUI_OK) return UID_ERROR;
    }
    drag->value=value;
    return UID_OK;
}

static int canvas_cursor(xui_widget widget, int x, int y, void *user) {
    uid_editor *e=user;
    (void)widget;
    if (*e->tool) return XUI_CURSOR_INHERIT;
    if (e->drag==1 && e->resize_edges) return resize_cursor(e->resize_edges);
    if (e->drag==DRAG_WINDOW_FRAME && e->window_edges) return resize_cursor(e->window_edges);
    if (!e->drag && !(xuiInputGetModifiers(e->host.xui)&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT))) {
        uint32_t edges=selection_handle_at(e,x,y);
        if (edges) return resize_cursor(edges);
    }
    if (e->drag==DRAG_SECTION_ROW) return XUI_CURSOR_MOVE;
    if (e->drag==DRAG_LAYOUT_SPACING)
        return e->spacing.vertical ? XUI_CURSOR_RESIZE_EW : XUI_CURSOR_RESIZE_NS;
    if (e->drag==DRAG_TABLE_TRACK)
        return e->track_drag.guide.column ? XUI_CURSOR_RESIZE_EW : XUI_CURSOR_RESIZE_NS;
    if ((e->drag==DRAG_LAYOUT_CHILD && e->arranged_child.span) || (!e->drag && span_handle_at(e,x,y)))
        return XUI_CURSOR_RESIZE_NWSE;
    if (e->drag==DRAG_LAYOUT_CHILD) {
        const layout_child_drag *drag=&e->arranged_child;
        if (drag->size_axis)
            return drag->size_axis==LAYOUT_CHILD_HEIGHT ? XUI_CURSOR_RESIZE_NS : XUI_CURSOR_RESIZE_EW;
        if (drag->dock_size_property)
            return dock_uses_height(drag->start_dock) ? XUI_CURSOR_RESIZE_NS : XUI_CURSOR_RESIZE_EW;
        return XUI_CURSOR_MOVE;
    }
    if (!e->drag) {
        int dock=dock_handle_at(e,x,y);
        if (dock) return dock_uses_height(dock) ? XUI_CURSOR_RESIZE_NS : XUI_CURSOR_RESIZE_EW;
        int size=child_size_action_at(e,x,y);
        if (size) return size==LAYOUT_CHILD_HEIGHT ? XUI_CURSOR_RESIZE_NS : XUI_CURSOR_RESIZE_EW;
    }
    if (e->drag==DRAG_TABLE_NATIVE) return XUI_CURSOR_RESIZE_EW;
    if (!e->drag) {
        table_track_guide track;
        if (track_guide_at(e,x,y,&track)) return track.column ? XUI_CURSOR_RESIZE_EW : XUI_CURSOR_RESIZE_NS;
        spacing_guide guide;
        if (e->spacing_guides_visible && spacing_hit(e,x,y,&guide))
            return guide.vertical ? XUI_CURSOR_RESIZE_EW : XUI_CURSOR_RESIZE_NS;
        xui_widget table=table_view_for(e,hit(e,x,y,0,0));
        int edge;
        if (table && table_header_hit(table,x,y,&edge)>=0 && edge) return XUI_CURSOR_RESIZE_EW;
    }
    return XUI_CURSOR_INHERIT;
}

static int select_split_pane_label(uid_editor *e, float x, float y, int open_editor) {
    if (e->selection_count!=1) return 0;
    const uid_node_i *node=uid_node(e->document,e->selected[0]);
    if (!node || strcmp(node->type,"xui.splitLayout")) return 0;
    xui_widget split=uidEditorNodeWidget(e,node->id);
    for (int i=0;i<xuiSplitLayoutGetPaneCount(split);++i) {
        xui_rect_t label=split_pane_label(split,i);
        if (label.fW<18 || label.fH<12 || !contains(label,x,y)) continue;
        int part=(int)(intptr_t)xuiWidgetGetUserData(xuiSplitLayoutGetPaneWidget(split,i));
        if (part && select_outline_part(e,node->id,part)==UID_OK && open_editor)
            (void)edit_property(e,"panes",1);
        return 1;
    }
    return 0;
}

int uidEditorSplitPaneHint(const uid_editor *e) {
    return e && selected_part_kind(e)==OUTLINE_SPLIT_PANE ? e->selected_part : 0;
}

int uidEditorSectionHint(const uid_editor *e, int kind) {
    return e && kind>0 && selected_part_kind(e)==kind ? e->selected_part : 0;
}

static int capture_split_sizes(uid_editor *e, xui_widget split) {
    uid_split_panes panes;
    int explicit_panes;
    int result=uidSplitPanesGet(e->document,e->drag_parent,&panes,&explicit_panes);
    if (result != UID_OK) return result;
    uidXuiReadSplitSizes(split,&panes,e->split_divider,e->zoom);
    double percent=explicit_panes ? 0 :
        100*panes.items[0].weight/(panes.items[0].weight+panes.items[1].weight);
    if (!explicit_panes && percent>=10 && percent<=90)
        result=uidSetProperty(e->document,e->drag_parent,"firstPanePercent",uidNumber(percent));
    else {
        char *json=NULL;
        result=uidSplitPanesWrite(&panes,&json);
        if (result==UID_OK) result=uidSetProperty(e->document,e->drag_parent,"panes",uidArray(json));
        uidFree(json);
    }
    uidSplitPanesClear(&panes);
    return result;
}
static int change_rect(uid_editor *e, uid_id id, xui_rect_t r) {
    const uid_node_i *node=uid_node(e->document,id);
    if (node && !strcmp(node->type,"xui.popup") && e->drag==1 && e->resize_edges) {
        uid_change caps[2];
        int count=0;
        if (e->resize_edges&XUI_WINDOW_EDGE_RIGHT) caps[count++]=(uid_change){id,"metrics.maxWidth",uidNumber(r.fW)};
        if (e->resize_edges&XUI_WINDOW_EDGE_BOTTOM) caps[count++]=(uid_change){id,"metrics.maxHeight",uidNumber(r.fH)};
        return count ? uidSetProperties(e->document,caps,count) : UID_OK;
    }
    uid_change c[] = {{id, "x", uidNumber(r.fX)},
                      {id, "y", uidNumber(r.fY)},
                      {id, "width", uidNumber(r.fW)},
                      {id, "height", uidNumber(r.fH)}};
    return uidSetProperties(e->document, c, 4);
}
static int slotted_container(uid_editor *e, uid_id id) {
    uid_node_info node;
    return uidNodeGet(e->document, id, &node) == UID_OK &&
        (!strcmp(node.type, "xui.splitLayout") || !strcmp(node.type, "xui.dockPanel") ||
         !strcmp(node.type,"xui.widget") || !strcmp(node.type,"xui.window") || uidSectionKind(node.type) ||
         uid_scroll_frame(uidEditorNodeWidget(e,id)));
}
static int has_sibling_order(int layout) {
    return layout==XUI_LAYOUT_ROW || layout==XUI_LAYOUT_COLUMN ||
           layout==XUI_LAYOUT_GRID || layout==XUI_LAYOUT_FLOW;
}

static int slot_has_drop_layout(xui_widget slot) {
    int layout=slot ? xuiWidgetGetLayoutType(slot) : XUI_LAYOUT_MANUAL;
    return layout==XUI_LAYOUT_TABLE || layout==XUI_LAYOUT_DOCK ||
        layout==XUI_LAYOUT_OVERLAY || has_sibling_order(layout);
}
typedef struct container_drop {
    uid_id parent;
    const char *slot;
    xui_widget from, to;
    int blocked;
} container_drop;

static int at_container_insertion_edge(uid_editor *e,uid_id id,float x,float y) {
    int kind=layout_child_kind(e,id,NULL);
    if (kind!=XUI_LAYOUT_ROW && kind!=XUI_LAYOUT_COLUMN && kind!=XUI_LAYOUT_GRID && kind!=XUI_LAYOUT_TABLE)
        return 0;
    xui_rect_t rect=xuiWidgetGetWorldRect(uidEditorNodeWidget(e,id));
    /* Keep an insertion edge around containers whose client fills the widget. */
    float edge_x=fminf(x-rect.fX,rect.fX+rect.fW-x);
    float edge_y=fminf(y-rect.fY,rect.fY+rect.fH-y);
    return (kind!=XUI_LAYOUT_COLUMN && edge_x<fminf(6,rect.fW*.25f)) ||
           ((kind==XUI_LAYOUT_COLUMN || kind==XUI_LAYOUT_TABLE) && edge_y<fminf(6,rect.fH*.25f));
}

static container_drop drop_host_at(uid_editor *e,float x,float y,uid_id excluded) {
    const uid_node_i *moving=uid_node(e->document,excluded);
    for (uid_id parent=hit(e,x,y,1,excluded);parent;) {
        const uid_node_i *node=uid_node(e->document,parent);
        if (!node) break;
        int raised_window=0;
        const char *slot=drop_slot(e,parent,x,y,&raised_window);
        xui_widget host=slot ? slot_widget(e,parent,slot) : NULL;
        int inside=visible_at(host,x,y);
        if (raised_window && !inside) return (container_drop){.blocked=1};
        if (inside && (raised_window || (moving && moving->parent==parent) || !at_container_insertion_edge(e,parent,x,y)))
            return (container_drop){.parent=parent,.slot=slot,.to=host};
        parent=node->parent;
    }
    return (container_drop){0};
}

static container_drop container_drop_at(uid_editor *e,uid_id id,float x,float y) {
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || !node->parent) return (container_drop){0};
    container_drop target=drop_host_at(e,x,y,id);
    if (target.blocked) return target;
    if (!target.to) return (container_drop){0};
    if (e->selection_count>1 && selected(e,id)) {
        if (!e->move_root_count) return (container_drop){.blocked=1};
        for (int i=0;i<e->move_root_count;++i) {
            const uid_node_i *member=uid_node(e->document,e->move_roots[i].id);
            if (!member) return (container_drop){.blocked=1};
            if (member->parent!=target.parent || strcmp(member->slot,target.slot)) return target;
        }
        return (container_drop){0};
    }
    if (target.parent==node->parent && !strcmp(node->slot,target.slot)) return (container_drop){0};
    target.from=slot_widget(e,node->parent,node->slot);
    if (!target.from ||
        (!slot_has_drop_layout(target.to) && !slot_has_drop_layout(target.from) &&
         !slotted_container(e,target.parent) && !slotted_container(e,node->parent))) return (container_drop){0};
    return target;
}

static void record_drag_source_slot(uid_editor *e, uid_id id) {
    const uid_node_i *node=uid_node(e->document,id);
    xui_widget source=node && node->parent ? slot_widget(e,node->parent,node->slot) : NULL;
    e->drag_source_slot=source ? xuiWidgetGetWorldRect(source) : (xui_rect_t){0};
}

static void record_move_roots(uid_editor *e) {
    e->move_root_count=0;
    for (int n=0;n<uidNodeCount(e->document);++n) {
        uid_node_info node;
        if (uidNodeAt(e->document,n,&node)!=UID_OK || !node.parent) continue;
        int index=0;
        while (index<e->selection_count && e->selected[index]!=node.id) ++index;
        if (index==e->selection_count || selected_ancestor(e,node.id)) continue;
        xui_widget widget=uidEditorNodeWidget(e,node.id);
        xui_widget source=slot_widget(e,node.parent,node.slot);
        if (!widget || !source) {
            e->move_root_count=0;
            return;
        }
        int i=e->move_root_count++;
        e->move_roots[i].id=node.id;
        e->move_roots[i].index=index;
        e->move_roots[i].world=xuiWidgetGetWorldRect(widget);
        e->move_roots[i].manual=size_layout_kind(e,node.id,NULL)==XUI_LAYOUT_MANUAL;
        e->move_roots[i].source=xuiWidgetGetWorldRect(source);
    }
}

static int read_table_tracks(uid_editor *e,xui_widget host,table_layout_tracks *measured) {
    int rows,columns;
    if (xuiWidgetGetTableSize(host,&rows,&columns)!=XUI_OK ||
        rows>UID_LAYOUT_TRACK_LIMIT || columns>UID_LAYOUT_TRACK_LIMIT) return UID_INVALID;
    /* XGE extends a table past the authored tracks when its children occupy more cells. */
    for (xui_widget child=xuiWidgetGetFirstChild(host);child;child=xuiWidgetGetNextSibling(child)) {
        int row,column,row_span,column_span;
        if (xuiWidgetGetTableCell(child,&row,&column,&row_span,&column_span)!=XUI_OK) continue;
        int64_t row_end=(int64_t)row+row_span,column_end=(int64_t)column+column_span;
        if (row_end>rows) rows=row_end>UID_LAYOUT_TRACK_LIMIT ? UID_LAYOUT_TRACK_LIMIT : (int)row_end;
        if (column_end>columns) columns=column_end>UID_LAYOUT_TRACK_LIMIT ? UID_LAYOUT_TRACK_LIMIT : (int)column_end;
    }
    if (!rows) rows=1;
    if (!columns) columns=1;
    int count=rows+columns;
    xui_widget *probes=calloc((size_t)count,sizeof(*probes));
    xui_rect_t *tracks=calloc((size_t)count,sizeof(*tracks));
    int result=probes && tracks ? XUI_OK : XUI_ERROR_OUT_OF_MEMORY;
    /* Measure empty content, then stretch it to read the allocated track bounds. */
    for (int i=0;!result && i<count;++i) {
        int row=i<rows;
        result=xuiWidgetCreate(e->host.xui,&probes[i]);
        if (!result) result=xuiWidgetSetHitTestVisible(probes[i],0);
        if (!result) result=xuiWidgetSetSizeMode(probes[i],XUI_SIZE_CONTENT,XUI_SIZE_CONTENT);
        if (!result) result=xuiWidgetSetAlign(probes[i],XUI_ALIGN_STRETCH,XUI_ALIGN_STRETCH);
        if (!result) result=xuiWidgetSetTableCell(probes[i],row ? i : 0,row ? 0 : i-rows,
                                                row ? 1 : rows,row ? columns : 1);
        if (!result) result=xuiWidgetAddChild(host,probes[i]);
    }
    if (!result) result=xuiLayout(e->host.xui);
    if (!result) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(host);
        for (int i=0;i<count;++i) {
            tracks[i]=xuiWidgetGetWorldRect(probes[i]);
            tracks[i].fX-=bounds.fX;
            tracks[i].fY-=bounds.fY;
        }
        free(measured->rects);
        *measured=(table_layout_tracks){.host=host,.rects=tracks,.bounds=bounds,.rows=rows,.columns=columns};
    } else free(tracks);
    for (int i=0;probes && i<count && probes[i];++i) (void)xuiWidgetDestroy(probes[i]);
    free(probes);
    return result==XUI_OK ? UID_OK : UID_ERROR;
}

static void clear_track_guides(uid_editor *e) {
    free(e->track_guides.rects);
    e->track_guides=(table_layout_tracks){0};
}

static void refresh_track_guides(uid_editor *e) {
    if (e->drag || e->refresh) return;
    xui_widget target=NULL;
    if (e->spacing_guides_visible && !e->selected_part) {
        uid_layout_hosts hosts=spacing_hosts(e);
        for (int i=0;i<hosts.count;++i) {
            xui_widget host=uidXuiLayoutHostAt(&hosts,i);
            if (!host || xuiWidgetGetLayoutType(host)!=XUI_LAYOUT_TABLE) continue;
            xui_rect_t clip=visible_rect(host);
            if (clip.fW<=0 || clip.fH<=0) continue;
            if (!target) target=host;
            if (contains(clip,e->track_hover_x,e->track_hover_y)) target=host;
        }
    }
    table_layout_tracks *cache=&e->track_guides;
    if (!target && !cache->host) return;
    xui_rect_t bounds=target ? xuiWidgetGetWorldRect(target) : (xui_rect_t){0};
    if (target==cache->host && bounds.fW==cache->bounds.fW && bounds.fH==cache->bounds.fH) return;
    clear_track_guides(e);
    if (target && read_table_tracks(e,target,cache)!=UID_OK)
        *cache=(table_layout_tracks){.host=target,.bounds=bounds};
    invalidate(e);
}

static table_track_guide track_guide(const table_layout_tracks *tracks,xui_rect_t bounds,xui_rect_t clip,int i) {
    int column=i>=tracks->rows;
    xui_rect_t r=tracks->rects[i];
    float extent=column ? r.fW : r.fH;
    if (extent<=0) return (table_track_guide){0};
    float end=column ? bounds.fX+r.fX+r.fW : bounds.fY+r.fY+r.fH;
    xui_rect_t line=column ? (xui_rect_t){end-1,clip.fY,2,clip.fH} : (xui_rect_t){clip.fX,end-1,clip.fW,2};
    xui_rect_t handle=column ? (xui_rect_t){end-5,clip.fY+4,10,16} : (xui_rect_t){clip.fX+4,end-5,16,10};
    line=intersect_rect(line,clip);
    if (line.fW<=0 || line.fH<=0) return (table_track_guide){0};
    return (table_track_guide){.line=line,.handle=intersect_rect(handle,clip),.column=column,
        .index=column ? i-tracks->rows : i,.extent=extent};
}

static int track_guide_at(const uid_editor *e,float x,float y,table_track_guide *out) {
    const table_layout_tracks *tracks=&e->track_guides;
    if (!tracks->host || !e->spacing_guides_visible || *e->tool || e->refresh) return 0;
    xui_rect_t clip=visible_rect(tracks->host);
    if (!contains_positive(clip,x,y)) return 0;
    xui_rect_t bounds=xuiWidgetGetWorldRect(tracks->host);
    float best=6;
    int found=0;
    for (int i=0;i<tracks->rows+tracks->columns;++i) {
        table_track_guide guide=track_guide(tracks,bounds,clip,i);
        if (!contains_positive(guide.handle,x,y)) continue;
        float distance=guide.column ? fabsf(x-guide.line.fX-guide.line.fW/2) :
            fabsf(y-guide.line.fY-guide.line.fH/2);
        if (distance>=best) continue;
        best=distance;
        *out=guide;
        found=1;
    }
    return found;
}

static void paint_track_guide(uid_editor *e,xui_rect_t origin,xui_draw_context draw,table_track_guide guide) {
    xui_rect_t line=guide.line, handle=guide.handle;
    line.fX-=origin.fX;
    line.fY-=origin.fY;
    handle.fX-=origin.fX;
    handle.fY-=origin.fY;
    if (line.fW>0 && line.fH>0) e->proxy.drawRectFill(&e->proxy,draw,line,0x8462B6BFu);
    if (handle.fW>0 && handle.fH>0) e->proxy.drawRectFill(&e->proxy,draw,handle,0x7857B0FFu);
}

static void paint_track_guides(uid_editor *e,xui_rect_t origin,xui_draw_context draw) {
    const table_layout_tracks *tracks=&e->track_guides;
    if (!tracks->host) return;
    if (e->drag==DRAG_TABLE_TRACK) {
        const table_track_drag *drag=&e->track_drag;
        table_track_guide guide=drag->guide;
        float offset=(float)((drag->size-drag->initial)*drag->zoom);
        if (guide.column) { guide.line.fX+=offset; guide.handle.fX+=offset; }
        else { guide.line.fY+=offset; guide.handle.fY+=offset; }
        xui_rect_t clip=visible_rect(tracks->host);
        guide.line=intersect_rect(guide.line,clip);
        guide.handle=intersect_rect(guide.handle,clip);
        paint_track_guide(e,origin,draw,guide);
        char label[64];
        snprintf(label,sizeof(label),guide.column ? "列 %d   %.5g px" : "行 %d   %.5g px",guide.index+1,drag->size);
        paint_measurement(e,origin,draw,label);
    } else if (!e->drag && e->spacing_guides_visible) {
        xui_rect_t clip=visible_rect(tracks->host);
        xui_rect_t bounds=xuiWidgetGetWorldRect(tracks->host);
        for (int i=0;i<tracks->rows+tracks->columns;++i)
            paint_track_guide(e,origin,draw,track_guide(tracks,bounds,clip,i));
    }
}

static int begin_track_drag(uid_editor *e,const xui_event_t *event) {
    refresh_track_guides(e);
    table_track_guide guide;
    if (!track_guide_at(e,event->fX,event->fY,&guide)) return 0;
    table_track_drag drag={.hosts=spacing_hosts(e),.guide=guide,.node=e->selected[0],
        .revision=uidDocumentRevision(e->document),.pointer_id=event->iPointerId,.pointer_type=event->iPointerType,
        .zoom=e->zoom,.track=uidLayoutTrackDefault(guide.index)};
    int result=uidLayoutGetAxis(e->document,drag.node,guide.column,&drag.count,&drag.axis);
    if (!result && guide.index<drag.count) {
        xui_widget host=e->track_guides.host;
        result=guide.column ? xuiWidgetGetTableColumn(host,guide.index,&drag.native) : xuiWidgetGetTableRow(host,guide.index,&drag.native);
    }
    if (!result) {
        uid_layout_track legacy;
        if (uidLayoutGetLegacyTrack(e->document,drag.node,guide.column,&legacy) && legacy.index==guide.index)
            drag.track=legacy;
        while (drag.item<drag.axis.count && drag.axis.items[drag.item].index!=guide.index) ++drag.item;
        if (drag.item<drag.axis.count) drag.track=drag.axis.items[drag.item];
        else {
            uid_layout_track *items=realloc(drag.axis.items,(size_t)(drag.axis.count+1)*sizeof(*items));
            if (!items) result=UID_ERROR;
            else drag.axis.items=items;
        }
    }
    if (!result) result=xuiSetPointerCaptureEx(e->host.xui,drag.pointer_id,drag.pointer_type,e->overlay);
    if (result) {
        uidLayoutTracksClear(&drag.axis);
        report(e,result);
        return 1;
    }
    drag.initial=drag.size=guide.index<drag.count && drag.track.mode==XUI_SIZE_FIXED ? drag.track.value :
        guide.extent/(double)drag.zoom;
    e->track_drag=drag;
    e->drag=DRAG_TABLE_TRACK;
    invalidate(e);
    return 1;
}

static int valid_track_drag(const uid_editor *e) {
    const table_track_drag *drag=&e->track_drag;
    return uidDocumentRevision(e->document)==drag->revision && e->zoom==drag->zoom &&
        xuiGetPointerCaptureEx(e->host.xui,drag->pointer_id,drag->pointer_type)==e->overlay;
}

static int preview_implicit_track(uid_editor *e,const table_track_drag *drag,int promote) {
    uid_layout_settings layout;
    int result=uidLayoutLoad(e->document,drag->node,&layout);
    if (promote) {
        if (drag->guide.column) layout.columns=drag->guide.index+1;
        else layout.rows=drag->guide.index+1;
    }
    for (int i=0;!result && i<drag->hosts.count;++i) {
        xui_widget host=uidXuiLayoutHostAt(&drag->hosts,i);
        if (host && xuiWidgetGetLayoutType(host)==XUI_LAYOUT_TABLE)
            result=uidLayoutApply(host,&layout,drag->zoom,UID_LAYOUT_CONTENT);
    }
    uidLayoutClear(&layout);
    return result ? UID_ERROR : UID_OK;
}

static int resize_table_track(uid_editor *e,const xui_event_t *event) {
    table_track_drag *drag=&e->track_drag;
    e->current_x=event->fX;
    e->current_y=event->fY;
    int column=drag->guide.column;
    int implicit=drag->guide.index>=drag->count;
    float distance=column ? event->fX-e->start_x : event->fY-e->start_y;
    double size=drag->initial;
    int changed=0;
    if (fabsf(distance)>=3) {
        double limit=drag->track.maximum>=0 ? drag->track.maximum : 262144;
        size=fmax(drag->track.minimum,fmin(limit,drag->initial+distance/(double)drag->zoom));
        changed=implicit || drag->track.mode!=XUI_SIZE_FIXED || size!=drag->initial;
    }
    if (size==drag->size && changed==drag->changed) return UID_OK;
    if (implicit && changed!=drag->changed) {
        int result=preview_implicit_track(e,drag,changed);
        if (result) return result;
    }
    for (int i=0;i<drag->hosts.count;++i) {
        xui_widget host=uidXuiLayoutHostAt(&drag->hosts,i);
        if (!host || xuiWidgetGetLayoutType(host)!=XUI_LAYOUT_TABLE || (implicit && !changed)) continue;
        xui_table_track_t native=drag->native;
        if (implicit) {
            int result=column ? xuiWidgetGetTableColumn(host,drag->guide.index,&native) :
                xuiWidgetGetTableRow(host,drag->guide.index,&native);
            if (result) return UID_ERROR;
        }
        if (changed) {
            native.iSizeMode=XUI_SIZE_FIXED;
            native.fValue=(float)(size*drag->zoom);
        }
        int result=column ? xuiWidgetSetTableColumn(host,drag->guide.index,&native) :
            xuiWidgetSetTableRow(host,drag->guide.index,&native);
        if (result) return UID_ERROR;
    }
    drag->size=size;
    drag->changed=changed;
    return UID_OK;
}

static int finish_track_drag(uid_editor *e,int commit) {
    table_track_drag drag=e->track_drag;
    e->track_drag=(table_track_drag){0};
    e->drag=0;
    (void)xuiReleasePointerCaptureEx(e->host.xui,drag.pointer_id,drag.pointer_type,e->overlay);
    int result=UID_OK;
    if (commit && drag.changed) {
        drag.track.mode=XUI_SIZE_FIXED;
        drag.track.value=drag.size;
        drag.axis.items[drag.item]=drag.track;
        if (drag.item==drag.axis.count) ++drag.axis.count;
        char *json=NULL;
        result=uidLayoutTracksWrite(&drag.axis,&json);
        int count=drag.guide.index>=drag.count ? drag.guide.index+1 : drag.count;
        if (!result) result=uidLayoutSetAxis(e->document,drag.node,drag.guide.column,count,json,0);
        free(json);
    }
    uidLayoutTracksClear(&drag.axis);
    if (drag.changed || !commit || result) e->refresh=1;
    invalidate(e);
    return result;
}

static void edit_layout_track(uid_editor *e,table_track_guide guide) {
    e->layout_track_hint=guide.index+1;
    (void)edit_property(e,guide.column ? "layout.tableColumnsConfig" : "layout.tableRowsConfig",1);
    e->layout_track_hint=0;
}

static int nearest_track(const xui_rect_t *tracks,int count,float position,int columns) {
    int closest=-1;
    float distance=XUI_LAYOUT_UNBOUNDED;
    for (int i=0;i<count;++i) {
        int start=columns ? tracks[i].fX : tracks[i].fY;
        int size=columns ? tracks[i].fW : tracks[i].fH;
        if (size<=0) continue;
        float next=fmaxf(start-position,fmaxf(position-start-size,0));
        if (next<distance) { closest=i; distance=next; }
    }
    return closest;
}

typedef struct placement_axis {
    int index, span, start, end;
} placement_axis;

static placement_axis choose_placement_axis(const xui_rect_t *tracks,int count,float point,
                                            int columns,int start,int size,int span) {
    int index=nearest_track(tracks,count,point,columns);
    if (index<0) {
        /* Empty content tracks receive equal share of the hit area until they have native sizes. */
        index=size>0 ? (int)fminf(count-1,fmaxf(0,(point-start)/size*count)) : 0;
        span=(int)fmax(1,fmin(span,count-index));
        return (placement_axis){index,span,start+(int)ceilf((float)size*index/count),
            start+(int)ceilf((float)size*(index+span)/count)};
    }
    span=(int)fmax(1,fmin(span,count-index));
    xui_rect_t first=tracks[index], last=tracks[index+span-1];
    return (placement_axis){index,span,columns ? first.fX : first.fY,
        columns ? last.fX+last.fW : last.fY+last.fH};
}

static int dock_side_at(xui_rect_t content,float x,float y) {
    x-=content.fX;
    y-=content.fY;
    if (content.fW<=1 || content.fH<=1 ||
        (x>content.fW*.25f && x<content.fW*.75f && y>content.fH*.25f && y<content.fH*.75f)) return XUI_DOCK_FILL;
    const float distances[]={x,y,content.fW-x,content.fH-y};
    const int sides[]={XUI_DOCK_LEFT,XUI_DOCK_TOP,XUI_DOCK_RIGHT,XUI_DOCK_BOTTOM};
    int nearest=0;
    for (int i=1;i<4;++i)
        if (distances[i]<distances[nearest]) nearest=i;
    return sides[nearest];
}

static xui_rect_t dock_drop_guide(xui_rect_t content,int dock) {
    int width=(int)fmax(1,content.fW/4), height=(int)fmax(1,content.fH/4);
    switch (dock) {
    case XUI_DOCK_LEFT: content.fW=width; break;
    case XUI_DOCK_TOP: content.fH=height; break;
    case XUI_DOCK_RIGHT: content.fX+=content.fW-width; content.fW=width; break;
    case XUI_DOCK_BOTTOM: content.fY+=content.fH-height; content.fH=height; break;
    default: content.fX+=width; content.fY+=height; content.fW-=2*width; content.fH-=2*height; break;
    }
    return content;
}

typedef struct flow_candidate {
    uid_id id;
    xui_rect_t rect;
    int block;
} flow_candidate;

static float distance_to_interval(float point,int start,int size) {
    return fmaxf(0,fmaxf(start-point,point-start-size));
}

static void plan_flow_order(uid_editor *e,container_drop target,uid_id excluded,float x,float y,layout_placement *drop) {
    flow_candidate first={0}, last={0}, best={0};
    float nearest_row=INFINITY, nearest_column=INFINITY;
    int top=INT_MAX,bottom=INT_MIN;
    for (int i=0;i<uidNodeCount(e->document);++i) {
        uid_node_info node;
        if (uidNodeAt(e->document,i,&node)!=UID_OK || node.parent!=target.parent ||
            strcmp(node.slot,target.slot) || excluded_from_drop(e,node.id,excluded)) continue;
        xui_widget widget=uidEditorNodeWidget(e,node.id);
        if (!widget || xuiWidgetGetParent(widget)!=target.to) continue;
        int mode=xuiWidgetGetFlowMode(widget);
        if (!participates_in_flow(mode)) continue;
        xui_rect_t visible=visible_rect(widget);
        if (visible.fW<=0 || visible.fH<=0) continue;
        flow_candidate candidate={node.id,xuiWidgetGetWorldRect(widget),mode==XUI_FLOW_BLOCK};
        if (!first.id) first=candidate;
        last=candidate;
        if (top>visible.fY) top=visible.fY;
        if (bottom<visible.fY+visible.fH) bottom=visible.fY+visible.fH;
        /* Resolve the line before choosing the nearest control on it. */
        float row=distance_to_interval(y,visible.fY,visible.fH);
        float column=distance_to_interval(x,visible.fX,visible.fW);
        if (row<nearest_row || (row==nearest_row && column<nearest_column)) {
            best=candidate;
            nearest_row=row;
            nearest_column=column;
        }
    }
    if (!best.id) return;
    if (y<top) best=first;
    else if (y>=bottom) best=last;
    xui_rect_t r=best.rect;
    int after=y>=top && (y>=bottom || (best.block ? y>=r.fY+r.fH/2.0f : x>=r.fX+r.fW/2.0f));
    if (best.block) { r.fY+=after && r.fH>2 ? r.fH-2 : 0; r.fH=2; }
    else { r.fX+=after && r.fW>2 ? r.fW-2 : 0; r.fW=2; }
    drop->sibling=best.id;
    drop->after=after;
    drop->guide=intersect_rect(visible_rect(target.to),r);
}

static void plan_sibling_drop(uid_editor *e,container_drop target,uid_id excluded,float x,float y,
                             layout_placement *drop) {
    if (drop->kind==XUI_LAYOUT_FLOW) {
        plan_flow_order(e,target,excluded,x,y,drop);
        return;
    }
    int vertical=drop->kind==XUI_LAYOUT_COLUMN;
    float closest=INFINITY, nearest_center=INFINITY;
    for (int i=0;i<uidNodeCount(e->document);++i) {
        uid_node_info item;
        if (uidNodeAt(e->document,i,&item)!=UID_OK || item.parent!=target.parent ||
            strcmp(item.slot,target.slot) || excluded_from_drop(e,item.id,excluded)) continue;
        xui_widget widget=uidEditorNodeWidget(e,item.id);
        if (!widget || xuiWidgetGetParent(widget)!=target.to) continue;
        xui_rect_t visible=visible_rect(widget);
        if (visible.fW<=0 || visible.fH<=0) continue;
        xui_rect_t r=xuiWidgetGetWorldRect(widget);
        float dx=x-r.fX-r.fW/2.0f,dy=y-r.fY-r.fH/2.0f;
        float edge_x=distance_to_interval(x,visible.fX,visible.fW);
        float edge_y=distance_to_interval(y,visible.fY,visible.fH);
        int grid=drop->kind==XUI_LAYOUT_GRID;
        float distance=grid ? edge_x*edge_x+edge_y*edge_y : (vertical ? edge_y : edge_x);
        float center=grid ? dx*dx+dy*dy : fabsf(vertical ? dy : dx);
        if (distance>closest || (distance==closest && center>=nearest_center)) continue;
        closest=distance;
        nearest_center=center;
        drop->sibling=item.id;
        drop->after=(vertical ? dy : dx)>=0;
        if (vertical) { r.fY+=drop->after && r.fH>2 ? r.fH-2 : 0; r.fH=2; }
        else { r.fX+=drop->after && r.fW>2 ? r.fW-2 : 0; r.fW=2; }
        drop->guide=intersect_rect(r,visible_rect(target.to));
    }
}

static int plan_layout_drop(uid_editor *e,container_drop target,uid_id excluded,float x,float y,int row_span,int column_span,
                            table_layout_tracks *measured,layout_placement *drop) {
    *drop=(layout_placement){0};
    xui_widget host=target.to;
    if (!slot_has_drop_layout(host)) return UID_OK;
    drop->kind=xuiWidgetGetLayoutType(host);
    if (drop->kind==XUI_LAYOUT_OVERLAY) return UID_OK;
    if (has_sibling_order(drop->kind)) {
        plan_sibling_drop(e,target,excluded,x,y,drop);
        if (!drop->sibling) drop->guide=visible_rect(host);
        return UID_OK;
    }

    xui_rect_t bounds=xuiWidgetGetWorldRect(host), content=xuiWidgetGetContentRect(host), guide;
    if (drop->kind==XUI_LAYOUT_DOCK) {
        drop->dock=dock_side_at(content,x-bounds.fX,y-bounds.fY);
        guide=dock_drop_guide(content,drop->dock);
    } else {
        if (!measured->rects || measured->host!=host ||
            bounds.fW!=measured->bounds.fW || bounds.fH!=measured->bounds.fH) {
            int result=read_table_tracks(e,host,measured);
            if (result) return result;
            bounds=xuiWidgetGetWorldRect(host);
            content=xuiWidgetGetContentRect(host);
        }
        placement_axis row=choose_placement_axis(measured->rects,measured->rows,y-bounds.fY,0,
                                                 content.fY,content.fH,row_span);
        placement_axis column=choose_placement_axis(measured->rects+measured->rows,measured->columns,x-bounds.fX,1,
                                                    content.fX,content.fW,column_span);
        drop->row=row.index;
        drop->column=column.index;
        drop->row_span=row.span;
        drop->column_span=column.span;
        guide=(xui_rect_t){column.start,row.start,column.end-column.start,row.end-row.start};
    }
    guide.fX+=bounds.fX;
    guide.fY+=bounds.fY;
    drop->guide=intersect_rect(visible_rect(host),guide);
    return UID_OK;
}

static int plan_node_drop(uid_editor *e,uid_id id,container_drop target,float x,float y,
                          table_layout_tracks *measured,layout_placement *drop) {
    const uid_node_i *node=uid_node(e->document,id);
    *drop=(layout_placement){0};
    if (!node || !uidLayoutCanPlace(node->type) || !slot_has_drop_layout(target.to)) return UID_OK;
    if (xuiWidgetGetLayoutType(target.to)==XUI_LAYOUT_FLOW &&
        !participates_in_flow((int)uid_num(e->document,id,"layout.flowMode",XUI_FLOW_BLOCK))) return UID_OK;
    return plan_layout_drop(e,target,id,x,y,(int)uid_num(e->document,id,"layout.tableCellRowSpan",1),
                            (int)uid_num(e->document,id,"layout.tableCellColumnSpan",1),measured,drop);
}

static int apply_layout_drop(uid_editor *e,uid_id id,const layout_placement *drop) {
    if (drop->kind==XUI_LAYOUT_OVERLAY)
        return uidSetProperty(e->document,id,"layout.flowMode",uidNumber(XUI_FLOW_ABSOLUTE));
    if (drop->kind==XUI_LAYOUT_DOCK)
        return uidSetProperty(e->document,id,"layout.dock",uidNumber(drop->dock));
    if (has_sibling_order(drop->kind) && drop->sibling)
        return uid_reorder_child(e->document,id,drop->sibling,drop->after);
    if (drop->kind!=XUI_LAYOUT_TABLE) return UID_OK;
    uid_change fields[4]={{id,"layout.tableCellRow",uidNumber(drop->row)},
                         {id,"layout.tableCellColumn",uidNumber(drop->column)}};
    int count=2;
    if (uid_num(e->document,id,"layout.tableCellRowSpan",1)>drop->row_span)
        fields[count++]=(uid_change){id,"layout.tableCellRowSpan",uidNumber(drop->row_span)};
    if (uid_num(e->document,id,"layout.tableCellColumnSpan",1)>drop->column_span)
        fields[count++]=(uid_change){id,"layout.tableCellColumnSpan",uidNumber(drop->column_span)};
    return uidSetProperties(e->document,fields,count);
}

static int apply_group_layout(uid_editor *e,uid_id id,container_drop target,float x,float y,
                             table_layout_tracks *measured,layout_placement *order) {
    if (has_sibling_order(order->kind)) {
        const uid_node_i *node=uid_node(e->document,id);
        if (!node || !uidLayoutCanPlace(node->type) ||
            (order->kind==XUI_LAYOUT_FLOW &&
             !participates_in_flow((int)uid_num(e->document,id,"layout.flowMode",XUI_FLOW_BLOCK)))) return UID_OK;
        int result=apply_layout_drop(e,id,order);
        if (!result && order->sibling && order->after) order->sibling=id;
        return result;
    }
    layout_placement drop;
    int result=plan_node_drop(e,id,target,x,y,measured,&drop);
    return result ? result : apply_layout_drop(e,id,&drop);
}

static void clear_drop_tracks(uid_editor *e) {
    free(e->drop_tracks.rects);
    e->drop_tracks=(table_layout_tracks){0};
}

static int move_group_into_slot(uid_editor *e,float x,float y,container_drop target) {
    xui_rect_t to=xuiWidgetGetWorldRect(target.to);
    layout_placement order={0};
    int kind=xuiWidgetGetLayoutType(target.to);
    if (has_sibling_order(kind)) {
        order.kind=kind;
        plan_sibling_drop(e,target,e->selected[0],x,y,&order);
    }
    /* The caller owns the single move transaction, including any sibling reordering. */
    for (int i=0;i<e->move_root_count;++i) {
        uid_id id=e->move_roots[i].id;
        int index=e->move_roots[i].index;
        if (index>=e->selection_count || e->selected[index]!=id) return UID_INVALID;
        xui_rect_t geometry=node_rect(e->document,id);
        /* Translate the shared slot origin once in design coordinates. Rounding
           individual screen positions changes sibling spacing at fractional zoom.
           Layout-managed children have no such authored position. */
        int manual=e->move_roots[i].manual;
        xui_rect_t world=e->move_roots[i].world,from=manual ? e->move_roots[i].source : world;
        geometry.fX+=(int)lround((from.fX-to.fX)/e->zoom)-(manual ? 0 : e->starts[index].fX);
        geometry.fY+=(int)lround((from.fY-to.fY)/e->zoom)-(manual ? 0 : e->starts[index].fY);
        int result=uidReparentNode(e->document,id,target.parent,target.slot);
        if (!result) result=change_rect(e,id,geometry);
        if (!result) result=apply_group_layout(e,id,target,x+world.fX-e->move_roots[0].world.fX,
            y+world.fY-e->move_roots[0].world.fY,&e->drop_tracks,&order);
        if (result) return result;
    }
    return UID_OK;
}

static int move_into_slot(uid_editor *e,float x,float y,container_drop target) {
    if (e->selection_count>1) return move_group_into_slot(e,x,y,target);
    uid_id id=e->selected[0];
    layout_placement drop;
    int result=plan_node_drop(e,id,target,x,y,&e->drop_tracks,&drop);
    if (result) return result;
    xui_rect_t from=xuiWidgetGetWorldRect(target.from), to=xuiWidgetGetWorldRect(target.to);
    if (e->drop_preview_count && e->drag_source_slot.fW>0 && e->drag_source_slot.fH>0)
        from=e->drag_source_slot;
    xui_rect_t geometry=node_rect(e->document,id);
    geometry.fX+=(int)lround((from.fX-to.fX)/e->zoom);
    geometry.fY+=(int)lround((from.fY-to.fY)/e->zoom);
    result=uidReparentNode(e->document,id,target.parent,target.slot);
    if (!result) result=change_rect(e,id,geometry);
    return result ? result : apply_layout_drop(e,id,&drop);
}

static int track_table_child(uid_editor *e,layout_child_drag *drag,float x,float y,xui_rect_t bounds) {
    table_layout_tracks *measured=&drag->tracks;
    if (!measured->rects || bounds.fW!=measured->bounds.fW || bounds.fH!=measured->bounds.fH) {
        int result=read_table_tracks(e,drag->host,measured);
        if (result) return result;
        bounds=xuiWidgetGetWorldRect(drag->host);
    }
    const xui_rect_t *rows=measured->rects,*columns=rows+measured->rows;
    int row=nearest_track(rows,measured->rows,y-bounds.fY,0);
    int column=nearest_track(columns,measured->columns,x-bounds.fX,1);
    if (row<0 || column<0) return UID_OK;
    if (drag->span) {
        drag->row=(int)fmin(drag->start_row,measured->rows-1);
        drag->column=(int)fmin(drag->start_column,measured->columns-1);
        drag->row_span=(int)fmax(1,row-drag->row+1);
        drag->column_span=(int)fmax(1,column-drag->column+1);
    } else {
        drag->row=row;
        drag->column=column;
        drag->row_span=(int)fmin(drag->start_row_span,measured->rows-row);
        drag->column_span=(int)fmin(drag->start_column_span,measured->columns-column);
    }
    xui_rect_t first_row=rows[drag->row], last_row=rows[drag->row+drag->row_span-1];
    xui_rect_t first_column=columns[drag->column], last_column=columns[drag->column+drag->column_span-1];
    drag->guide=intersect_rect(visible_rect(drag->host),
        (xui_rect_t){bounds.fX+first_column.fX,bounds.fY+first_row.fY,
                     last_column.fX+last_column.fW-first_column.fX,last_row.fY+last_row.fH-first_row.fY});
    return UID_OK;
}

static int track_dock_size(uid_editor *e,layout_child_drag *drag,float x,float y) {
    xui_widget widget=uidEditorNodeWidget(e,drag->node);
    int height=dock_uses_height(drag->start_dock);
    int original=height ? drag->original.fH : drag->original.fW;
    float delta=height ? y-e->start_y : x-e->start_x;
    if (drag->start_dock==XUI_DOCK_RIGHT || drag->start_dock==XUI_DOCK_BOTTOM) delta=-delta;
    xui_vec2_t preferred=drag->initial_preferred;
    int explicit_preferred=(height ? preferred.fY : preferred.fX)>0;
    int minimum=UID_MIN_CONTROL_SIZE, maximum=explicit_preferred ? 262144 : 4096;
    if (fabsf(delta)>=1) {
        float size=(float)lround((original+delta)/drag->zoom);
        size=fmaxf(minimum,fminf(maximum,size))*drag->zoom;
        if (height) preferred.fY=size;
        else preferred.fX=size;
    }
    if (xuiWidgetSetPreferredSize(widget,preferred)!=XUI_OK || xuiLayout(e->host.xui)!=XUI_OK)
        return UID_ERROR;
    xui_rect_t actual=xuiWidgetGetWorldRect(widget);
    int pixels=height ? actual.fH : actual.fW;
    drag->dock_size=pixels==original ? 0 : (int)fmax(minimum,fmin(maximum,lround(pixels/drag->zoom)));
    return UID_OK;
}

static int track_child_size(uid_editor *e,layout_child_drag *drag,float x,float y) {
    const int vertical=drag->size_axis==LAYOUT_CHILD_HEIGHT;
    const int original=vertical ? drag->original.fH : drag->original.fW;
    const float delta=vertical ? y-e->start_y : x-e->start_x;
    double value=0;
    if (fabsf(delta)>=1) {
        double requested=lround((original+delta)/drag->zoom);
        value=fmax(drag->size_minimum,fmin(drag->size_maximum,requested));
    }
    if (value==drag->size_value) return UID_OK;
    xui_vec2_t preferred=drag->initial_preferred;
    if (value>0) {
        if (vertical) preferred.fY=(float)(value*drag->zoom);
        else preferred.fX=(float)(value*drag->zoom);
    }
    if (xuiWidgetSetPreferredSize(uidEditorNodeWidget(e,drag->node),preferred)!=XUI_OK ||
        xuiLayout(e->host.xui)!=XUI_OK) return UID_ERROR;
    drag->size_value=value;
    return UID_OK;
}

static int track_layout_child(uid_editor *e,const xui_event_t *event) {
    layout_child_drag *drag=&e->arranged_child;
    float x=event->fX,y=event->fY;
    e->current_x=x;
    e->current_y=y;
    drag->guide=(xui_rect_t){0};
    drag->row=-1;
    drag->drop_parent=0;
    drag->placement=(layout_placement){0};
    if (drag->size_axis) return track_child_size(e,drag,x,y);
    if (drag->dock_size_property) return track_dock_size(e,drag,x,y);
    if (fabsf(x-e->start_x)<4 && fabsf(y-e->start_y)<4) return UID_OK;
    if (!drag->span) {
        if (event->iType==XUI_EVENT_POINTER_MOVE) {
            int result=track_section_drop(e,drag->node,x,y);
            if (result) return result;
        }
        if (section_drop_header(e,x,y,drag->node).owner) return UID_OK;
    }
    int inside=visible_at(drag->host,x,y);
    container_drop target=drag->span ? (container_drop){0} : container_drop_at(e,drag->node,x,y);
    if (target.blocked) return UID_OK;
    if (!target.to && inside && drag->kind==XUI_LAYOUT_TABLE)
        return track_table_child(e,drag,x,y,xuiWidgetGetWorldRect(drag->host));
    if (!target.to && inside && drag->kind!=XUI_LAYOUT_DOCK && drag->kind!=XUI_LAYOUT_FLOW) {
        const uid_node_i *node=uid_node(e->document,drag->node);
        if (!node) return UID_INVALID;
        container_drop source={.parent=node->parent,.slot=node->slot,.to=drag->host};
        drag->placement.kind=drag->kind;
        plan_sibling_drop(e,source,drag->node,x,y,&drag->placement);
        drag->guide=drag->placement.guide;
        return UID_OK;
    }
    if (drag->span) return UID_OK;
    int moving=target.to!=NULL;
    if (!moving) {
        const uid_node_i *node=uid_node(e->document,drag->node);
        if (!inside || !node) return UID_OK;
        target=(container_drop){.parent=node->parent,.slot=node->slot,.to=drag->host};
    }
    int result=plan_node_drop(e,drag->node,target,x,y,&e->drop_tracks,&drag->placement);
    if (result) return result;
    drag->guide=drag->placement.guide;
    if (moving) {
        drag->drop_parent=target.parent;
        snprintf(drag->slot,sizeof(drag->slot),"%s",target.slot);
        if (drag->guide.fW<=0 || drag->guide.fH<=0) drag->guide=visible_rect(target.to);
    }
    return UID_OK;
}

static int finish_layout_child(uid_editor *e,const xui_event_t *event) {
    layout_child_drag *drag=&e->arranged_child;
    if (drag->size_axis) {
        e->refresh=1;
        if (!drag->size_value) return UID_OK;
        xui_rect_t current=xuiWidgetGetWorldRect(uidEditorNodeWidget(e,drag->node));
        int vertical=drag->size_axis==LAYOUT_CHILD_HEIGHT;
        if (vertical ? current.fH==drag->original.fH : current.fW==drag->original.fW) return UID_OK;
        return uidSetProperty(e->document,drag->node,vertical ? "layout.preferredHeight" : "layout.preferredWidth",
                              uidNumber(drag->size_value));
    }
    if (drag->dock_size_property) {
        e->refresh=1;
        return drag->dock_size ?
            uidSetProperty(e->document,drag->node,drag->dock_size_property,uidNumber(drag->dock_size)) : UID_OK;
    }
    if (drag->row>=0) {
        if (drag->row==drag->start_row && drag->column==drag->start_column &&
            drag->row_span==drag->start_row_span && drag->column_span==drag->start_column_span) return UID_OK;
        uid_change changes[]={
            {drag->node,"layout.tableCellRow",uidNumber(drag->row)},
            {drag->node,"layout.tableCellColumn",uidNumber(drag->column)},
            {drag->node,"layout.tableCellRowSpan",uidNumber(drag->row_span)},
            {drag->node,"layout.tableCellColumnSpan",uidNumber(drag->column_span)},
        };
        return uidSetProperties(e->document,changes,4);
    }
    if (!drag->drop_parent) {
        if ((drag->placement.kind==XUI_LAYOUT_DOCK && drag->placement.dock!=drag->start_dock &&
             (drag->start_dock || drag->placement.dock!=XUI_DOCK_FILL)) ||
            has_sibling_order(drag->placement.kind))
            return apply_layout_drop(e,drag->node,&drag->placement);
        return UID_OK;
    }
    int result=uidBegin(e->document,"Move into container");
    if (result) return result;
    xui_widget target=slot_widget(e,drag->drop_parent,drag->slot);
    xui_rect_t bounds=xuiWidgetGetWorldRect(target);
    xui_rect_t placement=node_rect(e->document,drag->node);
    placement.fX=(int)lround((drag->original.fX+event->fX-e->start_x-bounds.fX)/e->zoom);
    placement.fY=(int)lround((drag->original.fY+event->fY-e->start_y-bounds.fY)/e->zoom);
    result=uidReparentNode(e->document,drag->node,drag->drop_parent,drag->slot);
    if (!result) result=change_rect(e,drag->node,placement);
    if (!result) result=apply_layout_drop(e,drag->node,&drag->placement);
    if (!result) result=uidCommit(e->document);
    if (result) (void)uidCancel(e->document);
    return result;
}

static int begin_layout_child(uid_editor *e,uid_id id,int action,const xui_event_t *event) {
    xui_widget host=NULL,widget=uidEditorNodeWidget(e,id);
    int sizing=action==LAYOUT_CHILD_WIDTH || action==LAYOUT_CHILD_HEIGHT;
    int kind=sizing ? size_layout_kind(e,id,&host) : layout_child_kind(e,id,&host);
    if (!kind || (action==LAYOUT_CHILD_SPAN && kind!=XUI_LAYOUT_TABLE) ||
        (action==LAYOUT_CHILD_DOCK_SIZE && kind!=XUI_LAYOUT_DOCK)) return 0;
    layout_child_drag drag={.host=host,.node=id,.kind=kind,.span=action==LAYOUT_CHILD_SPAN,.row=-1,.zoom=e->zoom,
        .revision=uidDocumentRevision(e->document),.original=xuiWidgetGetWorldRect(widget),
        .pointer_id=event->iPointerId,.pointer_type=event->iPointerType};
    if (sizing) {
        int vertical=action==LAYOUT_CHILD_HEIGHT;
        xui_layout_t layout=xuiWidgetGetLayout(widget);
        double minimum=(vertical ? layout.fMinHeight : layout.fMinWidth)/e->zoom;
        double maximum=(vertical ? layout.fMaxHeight : layout.fMaxWidth)/e->zoom;
        minimum=uid_num(e->document,id,vertical ? "layout.minHeight" : "layout.minWidth",minimum);
        maximum=uid_num(e->document,id,vertical ? "layout.maxHeight" : "layout.maxWidth",maximum);
        drag.size_axis=action;
        drag.initial_preferred=xuiWidgetGetPreferredSize(widget);
        drag.size_minimum=fmin(262144,fmax(1,minimum));
        drag.size_maximum=maximum>0 ? fmax(drag.size_minimum,fmin(262144,maximum)) : 262144;
    }
    if (kind==XUI_LAYOUT_TABLE &&
        xuiWidgetGetTableCell(widget,&drag.start_row,&drag.start_column,&drag.start_row_span,&drag.start_column_span)!=XUI_OK)
        return 0;
    if (kind==XUI_LAYOUT_DOCK) {
        drag.start_dock=xuiWidgetGetDock(widget);
        if (action==LAYOUT_CHILD_DOCK_SIZE) {
            drag.initial_preferred=xuiWidgetGetPreferredSize(widget);
            if (dock_uses_height(drag.start_dock))
                drag.dock_size_property=drag.initial_preferred.fY>0 ? "layout.preferredHeight" : "height";
            else drag.dock_size_property=drag.initial_preferred.fX>0 ? "layout.preferredWidth" : "width";
        }
    }
    if ((e->selection_count!=1 || e->selected[0]!=id) && uidEditorSelect(e,id,0)!=UID_OK) return 1;
    if (xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,e->overlay)!=XUI_OK) {
        report(e,UID_ERROR);
        return 1;
    }
    e->arranged_child=drag;
    e->drag=DRAG_LAYOUT_CHILD;
    invalidate(e);
    return 1;
}

static void end_layout_child(uid_editor *e) {
    layout_child_drag *drag=&e->arranged_child;
    free(drag->tracks.rects);
    drag->tracks.rects=NULL;
    clear_drop_tracks(e);
    e->drag=0;
    (void)xuiReleasePointerCaptureEx(e->host.xui,drag->pointer_id,drag->pointer_type,e->overlay);
}
static int window_button_at(xui_widget widget, float x, float y) {
    xui_rect_t world=xuiWidgetGetWorldRect(widget);
    x-=world.fX;
    y-=world.fY;
    if (!xuiWindowGetShowTitleBar(widget)) return 0;
    if (xuiWindowGetShowCollapse(widget) && contains_positive(xuiWindowGetCollapseButtonRect(widget),x,y)) return WINDOW_COLLAPSE;
    if (xuiWindowGetShowMaximize(widget) && contains_positive(xuiWindowGetMaximizeButtonRect(widget),x,y)) return WINDOW_MAXIMIZE;
    if (xuiWindowGetShowClose(widget) && contains_positive(xuiWindowGetCloseButtonRect(widget),x,y)) return WINDOW_CLOSE;
    return 0;
}

static uint32_t window_edges_at(uid_editor *e, xui_widget widget, xui_rect_t r, float x, float y) {
    if (!xuiWindowIsResizable(widget) || xuiWindowIsMaximized(widget)) return 0;
    float inset=6;
    (void)xuiWindowGetChrome(widget,NULL,NULL,&inset,NULL);
    inset=fmaxf(2,inset*e->zoom);
    float handle=(r.fW>=18 && r.fH>=18) ? 4 : 0;
    uint32_t edges=xuiWindowGetResizeEdges(widget);
    int axes=manual_resize_axes(widget);
    if (!(axes&RESIZE_WIDTH)) edges&=~(XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_RIGHT);
    if (!(axes&RESIZE_HEIGHT)) edges&=~(XUI_WINDOW_EDGE_TOP|XUI_WINDOW_EDGE_BOTTOM);
    int corner=x>=r.fX+r.fW-handle && y>=r.fY+r.fH-handle &&
        (edges&(XUI_WINDOW_EDGE_RIGHT|XUI_WINDOW_EDGE_BOTTOM))==(XUI_WINDOW_EDGE_RIGHT|XUI_WINDOW_EDGE_BOTTOM);
    if (corner && !xuiWindowIsCollapsed(widget)) return XUI_WINDOW_EDGE_RIGHT|XUI_WINDOW_EDGE_BOTTOM;
    uint32_t hit_edges=0;
    if (inset>0) {
        if (x-r.fX<inset) hit_edges|=XUI_WINDOW_EDGE_LEFT;
        else if (r.fX+r.fW-x<inset) hit_edges|=XUI_WINDOW_EDGE_RIGHT;
        if (y-r.fY<inset) hit_edges|=XUI_WINDOW_EDGE_TOP;
        else if (r.fY+r.fH-y<inset) hit_edges|=XUI_WINDOW_EDGE_BOTTOM;
    }
    if (xuiWindowIsCollapsed(widget)) hit_edges&=XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_RIGHT;
    return hit_edges&edges;
}

static int begin_window_drag(uid_editor *e, uid_id id, const xui_event_t *event) {
    const uid_node_i *node=uid_node(e->document,id);
    if (!node || strcmp(node->type,"xui.window")) return 0;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!widget) return 0;
    (void)uidEditorSelect(e,id,0);
    e->drag_parent=id;
    e->window_action=window_button_at(widget,event->fX,event->fY);
    if (e->window_action) {
        e->drag=DRAG_WINDOW_BUTTON;
        return 1;
    }
    xui_rect_t world=xuiWidgetGetWorldRect(widget);
    e->window_edges=window_edges_at(e,widget,world,event->fX,event->fY);
    int in_title=contains_positive(xuiWindowGetTitleBarRect(widget),event->fX-world.fX,event->fY-world.fY);
    if (!e->window_edges && (!xuiWindowIsMovable(widget) || xuiWindowIsMaximized(widget) ||
        (!in_title && !xuiWindowIsDragAnywhere(widget)))) return 1;
    if (report(e,uidBegin(e->document,e->window_edges ? "Resize window" : "Move window"))!=UID_OK) return 1;
    e->starts[0]=node_rect(e->document,id);
    if (!e->window_edges) record_drag_source_slot(e,id);
    e->drag=DRAG_WINDOW_FRAME;
    return 1;
}

static void begin_selection_resize(uid_editor *e,uint32_t edges) {
    if (report(e,uidBegin(e->document,"Resize"))!=UID_OK) return;
    if (xuiSetPointerCapture(e->host.xui,e->overlay)!=XUI_OK) {
        uidCancel(e->document);
        return;
    }
    e->resize_edges=edges;
    e->drag=1;
    for (int i=0;i<e->selection_count;++i) {
        uid_id id=e->selected[i];
        e->starts[i]=node_rect(e->document,id);
        const uid_node_i *node=uid_node(e->document,id);
        if (node && !strcmp(node->type,"xui.popup")) {
            xui_rect_t current=xuiWidgetGetRect(uidEditorNodeWidget(e,id));
            e->starts[i].fW=current.fW/e->zoom;
            e->starts[i].fH=current.fH/e->zoom;
        }
    }
    invalidate(e);
}

static void resize_rect(uid_editor *e,uid_id id,xui_rect_t *r,uint32_t edges,float dx,float dy) {
    int minw=id==uidDocumentRoot(e->document) ? UID_MIN_FORM_SIZE : UID_MIN_CONTROL_SIZE;
    int minh=minw;
    const uid_node_i *node=uid_node(e->document,id);
    if (node && !strcmp(node->type,"xui.window")) {
        minw=(int)ceil(fmax(8,uid_num(e->document,id,"metrics.minWidth",120)));
        minh=(int)ceil(fmax(8,uid_num(e->document,id,"metrics.minHeight",80)));
    }
    /* Clamp the new size before deriving the origin from the fixed edge. */
    if (edges&(XUI_WINDOW_EDGE_LEFT|XUI_WINDOW_EDGE_RIGHT)) {
        int width=(int)fminf(4096,fmaxf(minw,r->fW+((edges&XUI_WINDOW_EDGE_LEFT) ? -dx : dx)));
        if (edges&XUI_WINDOW_EDGE_LEFT) r->fX+=r->fW-width;
        r->fW=width;
    }
    if (edges&(XUI_WINDOW_EDGE_TOP|XUI_WINDOW_EDGE_BOTTOM)) {
        int height=(int)fminf(4096,fmaxf(minh,r->fH+((edges&XUI_WINDOW_EDGE_TOP) ? -dy : dy)));
        if (edges&XUI_WINDOW_EDGE_TOP) r->fY+=r->fH-height;
        r->fH=height;
    }
}

static int update_window_frame(uid_editor *e, float dx, float dy) {
    if (e->snap) { dx=roundf(dx/8)*8; dy=roundf(dy/8)*8; }
    xui_rect_t r=e->starts[0];
    if (!e->window_edges) {
        r.fX+=(int)dx;
        r.fY+=(int)dy;
    } else resize_rect(e,e->drag_parent,&r,e->window_edges,dx,dy);
    return change_rect(e,e->drag_parent,r);
}

static int activate_window_button(uid_editor *e, float x, float y) {
    uid_id id=e->drag_parent;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!widget || e->window_action!=window_button_at(widget,x,y)) return UID_OK;
    if (e->window_action==WINDOW_COLLAPSE)
        return uidSetProperty(e->document,id,"behavior.collapsed",uidBool(!xuiWindowIsCollapsed(widget)));
    if (e->window_action==WINDOW_MAXIMIZE) {
        uid_change changes[]={{id,"behavior.maximized",uidBool(!xuiWindowIsMaximized(widget) || xuiWindowIsCollapsed(widget))},
                             {id,"behavior.collapsed",uidBool(0)}};
        return uidSetProperties(e->document,changes,2);
    }
    int result=uidSetProperty(e->document,id,"behavior.open",uidBool(0));
    const uid_node_i *node=uid_node(e->document,id);
    if (result==UID_OK && node && node->parent) (void)uidEditorSelect(e,node->parent,0);
    return result;
}

static int display_gesture_active(const uid_editor *e) {
    return e->drag==DRAG_POPUP_LABEL || e->drag==DRAG_PROGRESS || e->drag==DRAG_IMAGE_DESTINATION ||
           e->drag==DRAG_CHART_POINT;
}

static int scalar_values(xui_widget widget,int kind,float values[2]) {
    if (kind==SCALAR_RANGE) return xuiRangeSliderGetValues(widget,&values[0],&values[1]);
    values[0]=kind==SCALAR_SLIDER ? xuiSliderGetValue(widget) : xuiScrollBarGetValue(widget);
    values[1]=0;
    return XUI_OK;
}

static void end_scalar_capture(uid_editor *e) {
    xui_widget widget=e->native_event_target;
    e->native_event_target=NULL;
    e->drag=0;
    if (xuiGetPointerCaptureEx(e->host.xui,e->scalar_drag.pointer,e->scalar_drag.pointer_type)==widget)
        (void)xuiReleasePointerCaptureEx(e->host.xui,e->scalar_drag.pointer,e->scalar_drag.pointer_type,widget);
    if (xuiGetFocusWidget(e->host.xui)==widget)
        (void)xuiSetFocusWidget(e->host.xui,e->overlay);
    e->refresh=1;
}

static int begin_scalar_native(uid_editor *e, uid_id id, const xui_event_t *event) {
    int kind=scalar_kind(uid_node(e->document,id));
    if (!kind) return 0;
    xui_widget widget=uidEditorNodeWidget(e,id);
    if (!visible_at(widget,event->fX,event->fY)) return 0;
    if (!xuiWidgetGetEffectiveEnabled(widget)) return 1;
    int result=UID_OK;
    if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
        result=uidEditorSelect(e,id,0);
    if (!result) result=scalar_values(widget,kind,e->scalar_drag.original);
    if (result) { report(e,result); return 1; }
    e->drag=DRAG_SCALAR_NATIVE;
    e->drag_parent=id;
    e->native_event_target=widget;
    e->scalar_drag.kind=kind;
    e->scalar_drag.revision=uidDocumentRevision(e->document);
    e->scalar_drag.zoom=e->zoom;
    e->scalar_drag.pointer=event->iPointerId;
    e->scalar_drag.pointer_type=event->iPointerType;
    e->scalar_drag.released=0;
    result=dispatch_native_edit(e,event);
    if (result || xuiGetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType)!=widget)
        end_scalar_capture(e);
    if (result) report(e,result);
    invalidate(e);
    return 1;
}

static int finish_scalar_native(uid_editor *e) {
    float values[2];
    int kind=e->scalar_drag.kind;
    int result=scalar_values(e->native_event_target,kind,values);
    end_scalar_capture(e);
    if (result) return result;
    uid_change changes[2];
    int count=0;
    if (values[0]!=e->scalar_drag.original[0])
        changes[count++]=(uid_change){e->drag_parent,kind==SCALAR_RANGE ? "value.start" : "value.value",uidNumber(values[0])};
    if (kind==SCALAR_RANGE && values[1]!=e->scalar_drag.original[1])
        changes[count++]=(uid_change){e->drag_parent,"value.end",uidNumber(values[1])};
    return count ? uidSetProperties(e->document,changes,count) : UID_OK;
}

static int scalar_canvas_input(xui_widget widget, const xui_event_t *event, void *user) {
    (void)widget;
    uid_editor *e=user;
    if (e->drag!=DRAG_SCALAR_NATIVE || event->iPhase!=XUI_EVENT_PHASE_CAPTURE) return XUI_OK;
    if (event->iType==XUI_EVENT_KEY_DOWN && event->iKey==XUI_KEY_ESCAPE) {
        end_scalar_capture(e);
        invalidate(e);
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static int collection_gesture_active(const uid_editor *e) {
    return e->drag==DRAG_TREE_REPARENT || e->drag==DRAG_TREE_DECORATION ||
           e->drag==DRAG_LIST_SELECTION || e->drag==DRAG_TABLE_SELECTION || e->drag==DRAG_SECTION_ROW ||
           display_gesture_active(e);
}

static void cancel_drag(uid_editor *e) {
    if (e->drag==DRAG_TABLE_TRACK) {
        (void)finish_track_drag(e,0);
        return;
    }
    if (e->drag==DRAG_SCALAR_NATIVE) {
        end_scalar_capture(e);
        invalidate(e);
        return;
    }
    int collection_gesture=collection_gesture_active(e);
    if (e->drag==DRAG_CHART_POINT) clear_chart_drag(e);
    xui_widget picker=e->drag==DRAG_PICKER_NATIVE ? e->native_event_target : NULL;
    if (e->drag == 1 || e->drag==DRAG_WINDOW_FRAME)
        uidCancel(e->document);
    if (e->drag==DRAG_TABLE_NATIVE) end_table_capture(e);
    if (e->drag==DRAG_LAYOUT_SPACING)
        xuiReleasePointerCaptureEx(e->host.xui,e->spacing.pointer_id,e->spacing.pointer_type,e->overlay);
    if (e->drag==DRAG_LAYOUT_CHILD) end_layout_child(e);
    if (e->drag==DRAG_DOCK_NATIVE || e->drag==DRAG_SPLIT_NATIVE) {
        xui_widget capture=xuiGetPointerCapture(e->host.xui);
        xui_widget container=uidEditorNodeWidget(e,e->drag_parent);
        for (xui_widget parent=capture;parent;parent=xuiWidgetGetParent(parent)) {
            if (parent!=container && parent!=e->native_event_target) continue;
            xuiReleasePointerCapture(e->host.xui,capture);
            break;
        }
    }
    e->native_event_target=NULL;
    e->drop_preview_count=0;
    clear_drop_tracks(e);
    e->drag = 0;
    e->refresh = 1;
    if (e->picker_node) end_picker(e,design_picker(e,e->picker_node));
    if (picker) xuiReleasePointerCaptureEx(e->host.xui,e->picker_pointer,e->picker_pointer_type,picker);
    else if (collection_gesture)
        xuiReleasePointerCaptureEx(e->host.xui,e->collection_pointer,e->collection_pointer_type,e->overlay);
    else xuiReleasePointerCapture(e->host.xui,e->overlay);
    invalidate(e);
}
enum { MENU_COPY = 1, MENU_CUT, MENU_PASTE, MENU_DELETE, MENU_LIST_SELECT, MENU_LIST_TOGGLE, MENU_LIST_RANGE,
       MENU_INITIAL_SELECT, MENU_INITIAL_CLEAR, MENU_TAB_ORDER, MENU_DOCK_WINDOW, MENU_SECTION,
       MENU_TABLE_DATA, MENU_TABLE_CELL_STYLE, MENU_TABLE_ROW_STYLE, MENU_TABLE_CELL_EDITOR, MENU_TABLE_MERGE,
       MENU_GRAPH_NODE, MENU_GRAPH_PORT, MENU_GRAPH_EDGE, MENU_GRAPH_TYPE, MENU_CHART_ITEM,
       MENU_TIMELINE_LAYER, MENU_TIMELINE_FRAME, MENU_TIMELINE_SPAN, MENU_INVENTORY_SLOT, MENU_INVENTORY_SELECTION,
       MENU_BAR_ITEM, MENU_MESSAGE_ITEM, MENU_BREADCRUMB_ITEM, MENU_BREADCRUMB_SEPARATOR, MENU_TAG_ITEM, MENU_TAG_INPUT,
       MENU_MSGBOX_PART, MENU_FILE_DIALOG_PART, MENU_TOAST_ITEM, MENU_TOAST_TITLE, MENU_TOAST_MESSAGE,
       MENU_POPUP_LABEL, MENU_STEP, MENU_PROGRESS_TRACK, MENU_PROGRESS_FILL, MENU_CANVAS_COMMAND, MENU_IMAGE_ARTWORK,
       MENU_QR_ENCODING, MENU_QR_ICON, MENU_PROPERTY_GRID_ITEM, MENU_SCROLL_VIEWPORT, MENU_SHOW_HIDDEN,
       MENU_ENABLE_DISABLED };

void uidClipboardDestroy(uid_clipboard *clip) {
    if (!clip) return;
    free(clip->json);
    free(clip->source_path);
    free(clip);
}

void uidEditorSetClipboard(uid_editor *e, uid_clipboard **shared, const char *(*source_path)(void *),
                          int (*prepare_paste)(uid_document *, const char *, int *, void *)) {
    e->clipboard = shared ? shared : &e->local_clipboard;
    e->clipboard_source = source_path;
    e->prepare_paste = prepare_paste;
}

static int selection_roots(uid_editor *e, uid_id *roots) {
    int count = 0;
    if (e->selected_part) return 0;
    for (int i = 1; i < uidNodeCount(e->document); ++i) {
        uid_node_info node;
        uidNodeAt(e->document, i, &node);
        if (selected(e, node.id) && !selected_ancestor(e, node.id))
            roots[count++] = node.id;
    }
    return count;
}

static int delete_roots(uid_editor *e, const uid_id *roots, int count, const char *command) {
    int result = uidBegin(e->document, command);
    if (result) return result;
    for (int i = 0; !result && i < count; ++i)
        result = uidDeleteNode(e->document, roots[i]);
    if (!result) result = uidCommit(e->document);
    if (result) (void)uidCancel(e->document);
    return result;
}

static int copy_selection(uid_editor *e, const uid_id *roots, int count, int cut) {
    uid_clipboard *clip = calloc(1, sizeof(*clip));
    if (!clip) return UID_ERROR;
    clip->count = count;
    int result = uid_copy_forest(e->document, roots, count, &clip->json);
    const char *source = e->clipboard_source ? e->clipboard_source(e->host.user) : NULL;
    if (!result && source && !(clip->source_path = uid_dup(source))) result = UID_ERROR;
    if (!result) {
        double left = HUGE_VAL, top = HUGE_VAL;
        for (int i = 0; i < count; ++i) {
            xui_widget widget = uidEditorNodeWidget(e, roots[i]);
            xui_rect_t rect = widget ? xuiWidgetGetWorldRect(widget) : node_rect(e->document, roots[i]);
            double scale = widget ? e->zoom : 1;
            clip->roots[i] = (clipboard_root){roots[i], rect.fX / scale, rect.fY / scale};
            left = fmin(left, clip->roots[i].x);
            top = fmin(top, clip->roots[i].y);
        }
        for (int i = 0; i < count; ++i) {
            clip->roots[i].x -= left;
            clip->roots[i].y -= top;
        }
        if (cut) result = delete_roots(e, roots, count, "Cut controls");
    }
    if (result) {
        uidClipboardDestroy(clip);
        return result;
    }
    uidClipboardDestroy(*e->clipboard);
    *e->clipboard = clip;
    return UID_OK;
}

typedef struct clipboard_target {
    uid_id parent;
    const char *slot;
    double x, y;
} clipboard_target;

static xui_rect_t content_origin(xui_widget host) {
    xui_rect_t world = xuiWidgetGetWorldRect(host);
    xui_rect_t content = xuiWidgetGetContentRect(host);
    world.fX += content.fX;
    world.fY += content.fY;
    return world;
}

static clipboard_target paste_target(uid_editor *e, int at_pointer) {
    clipboard_target target = {uidDocumentRoot(e->document), "content", 24, 24};
    if (at_pointer) {
        container_drop drop=drop_host_at(e,e->menu_x,e->menu_y,0);
        target.parent=drop.parent;
        target.slot=drop.slot;
        if (!drop.to) return target;
        xui_rect_t rect = content_origin(drop.to);
        target.x = (e->menu_x - rect.fX) / e->zoom;
        target.y = (e->menu_y - rect.fY) / e->zoom;
    } else if (e->selected_part) {
        target.parent=e->selected[0];
        int kind=selected_part_kind(e);
        if (kind==OUTLINE_SPLIT_PANE) target.slot=split_slot_name(e,e->selected_part);
        else if (kind==OUTLINE_DOCK_WINDOW) target.slot=dock_slot_name(e,e->selected_part);
        else if (kind>0) target.slot=section_slot_name(e,e->selected_part);
        else target.slot=NULL;
    } else if (e->selection_count) {
        const uid_node_i *node = uid_node(e->document, e->selected[0]);
        if (node && node->parent) {
            target.parent = node->parent;
            target.slot = node->slot;
            xui_widget host = slot_widget(e, target.parent, target.slot);
            xui_widget widget = uidEditorNodeWidget(e, node->id);
            if (host && widget) {
                xui_rect_t bounds = content_origin(host);
                xui_rect_t rect = xuiWidgetGetWorldRect(widget);
                target.x = (rect.fX - bounds.fX) / e->zoom + 16;
                target.y = (rect.fY - bounds.fY) / e->zoom + 16;
            } else {
                target.x = uid_num(e->document, node->id, "x", 0) + 16;
                target.y = uid_num(e->document, node->id, "y", 0) + 16;
            }
        }
    }
    return target;
}

static int paste_selection(uid_editor *e, clipboard_target target) {
    const uid_clipboard *clip = *e->clipboard;
    uid_document *fragment = NULL;
    uid_id created[UID_MAX_NODES];
    int keep_bindings = 1;
    int result = uidDocumentLoad(e->context, clip->json, strlen(clip->json), &fragment);
    if (!result && e->prepare_paste)
        result = e->prepare_paste(fragment, clip->source_path, &keep_bindings, e->host.user);
    /* AddNode can move the node array, which can also own target.slot. */
    char slot[UID_ID_CAPACITY];
    snprintf(slot, sizeof(slot), "%s", target.slot);
    if (!result) {
        xui_widget host=slot_widget(e,target.parent,slot);
        xui_rect_t origin=content_origin(host);
        table_layout_tracks measured={0};
        container_drop destination={.parent=target.parent,.slot=slot,.to=host};
        layout_placement order={0};
        int kind=host ? xuiWidgetGetLayoutType(host) : XUI_LAYOUT_MANUAL;
        if (has_sibling_order(kind)) {
            order.kind=kind;
            plan_sibling_drop(e,destination,0,origin.fX+(float)(target.x*e->zoom),
                              origin.fY+(float)(target.y*e->zoom),&order);
        }
        result = uidBegin(e->document, "Paste controls");
        if (!result) {
            for (int i = 0; !result && i < clip->count; ++i) {
                const clipboard_root *root = &clip->roots[i];
                result = uid_paste_branch(e->document, fragment, root->node, target.parent,
                                          slot, keep_bindings, &created[i]);
                if (result) break;
                double x=target.x+root->x,y=target.y+root->y;
                double left = uid_num(e->document, created[i], "layout.marginLeft", 0);
                double top = uid_num(e->document, created[i], "layout.marginTop", 0);
                uid_change position[] = {
                    {created[i], "x", uidNumber(round(x-left))},
                    {created[i], "y", uidNumber(round(y-top))},
                };
                result = uidSetProperties(e->document, position, 2);
                if (!result) result=apply_group_layout(e,created[i],destination,origin.fX+(float)(x*e->zoom),
                                                       origin.fY+(float)(y*e->zoom),&measured,&order);
            }
            if (!result) result = uidCommit(e->document);
            if (result) (void)uidCancel(e->document);
        }
        free(measured.rects);
    }
    if (fragment) uidDocumentDestroy(fragment);
    if (result) return result;
    memcpy(e->selected, created, (size_t)clip->count * sizeof(*created));
    e->selection_count = clip->count;
    e->selected_part = 0;
    e->refresh = 1;
    invalidate(e);
    return UID_OK;
}

static int clipboard_command(uid_editor *e, int command, int at_pointer) {
    if (e->drag) return UID_BUSY;
    int result = uidEditorFlushPendingEdits(e);
    if (result) return result;
    if (command == MENU_PASTE) {
        if (!*e->clipboard) return UID_OK;
        clipboard_target target = paste_target(e, at_pointer);
        return target.slot ? paste_selection(e, target) : UID_OK;
    }
    uid_id roots[UID_MAX_NODES];
    int count = selection_roots(e, roots);
    if (!count) return UID_OK;
    if (command == MENU_DELETE) return delete_roots(e, roots, count, "Delete controls");
    return copy_selection(e, roots, count, command == MENU_CUT);
}

static xui_widget tab_scope(const uid_editor *e,xui_widget widget) {
    xui_widget root=uidPreviewRoot(e->scene);
    for (xui_widget w=widget;w && w!=root;w=xuiWidgetGetParent(w))
        if (xuiWidgetGetFocusScope(w)) return w;
    return root;
}

static xui_widget next_tab_widget(xui_widget scope,xui_widget widget,int descend) {
    if (descend) {
        xui_widget child=xuiWidgetGetFirstChild(widget);
        if (child) return child;
    }
    for (;widget && widget!=scope;widget=xuiWidgetGetParent(widget)) {
        xui_widget next=xuiWidgetGetNextSibling(widget);
        if (next) return next;
    }
    return NULL;
}

static int authored_tab_path(const uid_document *doc,uid_id id) {
    /* The designer can display disabled and hidden controls so they remain editable. */
    for (const uid_node_i *node=uid_node(doc,id);node;node=uid_node(doc,node->parent))
        if (!uid_num(doc,node->id,"visible",1) || !uid_num(doc,node->id,"enabled",1)) return 0;
    return 1;
}

static int radio_group_option_can_tab(const uid_editor *e,xui_widget option) {
    if (!option || !xuiWidgetGetEffectiveEnabled(option) || !xuiWidgetGetEffectiveVisible(option)) return 0;
    for (int i=0;i<e->scene->count;++i) {
        const uid_instance *item=&e->scene->items[i];
        if (item->widget!=option) continue;
        uid_value focus=uidBool(0),stop=uidBool(0);
        grid_property_value(e,item->id,"common.focusable",&focus);
        grid_property_value(e,item->id,"common.tabStop",&stop);
        return focus.number && stop.number && authored_tab_path(e->document,item->id);
    }
    return xuiWidgetGetFocusable(option);
}

static xui_widget radio_group_tab_entry(const uid_editor *e,uid_id id,xui_widget group) {
    if (uidLayoutHas(e->document,id,"common.tabStop") &&
        !uid_num(e->document,id,"common.tabStop",1)) return NULL;
    xui_widget selected=xuiRadioGroupGetSelectedWidget(group);
    if (radio_group_option_can_tab(e,selected)) return selected;
    for (xui_widget option=NULL;(option=uidSelectionNextMember(group,option));)
        if (radio_group_option_can_tab(e,option)) return option;
    return NULL;
}

static int start_tab_order(uid_editor *e) {
    int result=uidEditorFlushPendingEdits(e);
    if (result) return result;
    uid_id id=e->selection_count ? e->selected[0] : uidDocumentRoot(e->document);
    xui_widget scope=tab_scope(e,uid_scene_common_widget(e->scene,id));
    if (!scope) return UID_INVALID;
    xui_widget widgets[UID_MAX_NODES];
    uid_id ids[UID_MAX_NODES];
    int ranks[UID_MAX_NODES], count=0;
    for (int i=0;i<e->scene->count;++i) {
        uid_id node=e->scene->items[i].id;
        const uid_node_i *model=uid_node(e->document,node);
        if (!model || is_radio_group_option(e->document,model)) continue;
        int radioGroup=uidSelectionKind(model->type)==UID_SELECTION_GROUP;
        xui_widget common=uid_scene_common_widget(e->scene,node);
        xui_widget widget=radioGroup ? radio_group_tab_entry(e,node,common) :
            uidCommonFocusWidget(e->document,node,common);
        if (!xuiWidgetGetEffectiveVisible(widget) || !xuiWidgetGetEffectiveEnabled(widget) ||
            !authored_tab_path(e->document,node)) continue;
        if (!radioGroup) {
            uid_value focus=uidBool(0), stop=uidBool(0);
            grid_property_value(e,node,"common.focusable",&focus);
            grid_property_value(e,node,"common.tabStop",&stop);
            if (!focus.number || !stop.number) continue;
        }
        ids[count]=node;
        widgets[count++]=widget;
    }
    tab_order_edit *order=&e->tab_order;
    order->count=0;
    xui_widget_type window=xuiWindowGetType(e->host.xui), popup=xuiPopupGetType(e->host.xui);
    xui_widget next=NULL;
    for (xui_widget w=scope;w;w=next) {
        xui_widget_type type=xuiWidgetGetType(w);
        /* The canvas embeds these branches. Runtime puts them on the overlay. */
        int detached=w!=scope && (type==window || type==popup);
        next=next_tab_widget(scope,w,!detached);
        if (detached) continue;
        for (int i=0;i<count;++i) {
            if (widgets[i]!=w) continue;
            int rank=xuiWidgetGetTabIndex(w);
            if (rank<=0) rank=INT_MAX;
            int pos=order->count++;
            while (pos>0 && rank<ranks[pos-1]) {
                ranks[pos]=ranks[pos-1];
                order->nodes[pos]=order->nodes[pos-1];
                --pos;
            }
            ranks[pos]=rank;
            order->nodes[pos]=ids[i];
            break;
        }
    }
    if (order->count<2) {
        order->count=0;
        return uid_fail(e->context,UID_INVALID,"当前焦点范围至少需要两个可通过 Tab 到达的控件。");
    }
    memcpy(order->initial,order->nodes,(size_t)order->count*sizeof(*order->nodes));
    order->revision=uidDocumentRevision(e->document);
    order->assigned=0;
    order->cursor=-1;
    (void)xuiSetFocusWidget(e->host.xui,e->overlay);
    invalidate(e);
    return UID_OK;
}

static void assign_tab_stop(uid_editor *e,int index) {
    tab_order_edit *order=&e->tab_order;
    if (index<order->assigned || index>=order->count) return;
    uid_id node=order->nodes[index];
    memmove(&order->nodes[order->assigned+1],&order->nodes[order->assigned],
            (size_t)(index-order->assigned)*sizeof(*order->nodes));
    order->cursor=order->assigned;
    order->nodes[order->assigned++]=node;
    invalidate(e);
}

static void finish_tab_order(uid_editor *e,int apply) {
    tab_order_edit *order=&e->tab_order;
    int count=order->count;
    order->count=0;
    if (apply && order->revision==uidDocumentRevision(e->document) &&
        memcmp(order->initial,order->nodes,(size_t)count*sizeof(*order->nodes))) {
        uid_change changes[UID_MAX_NODES];
        int used=0;
        for (int i=0;i<count;++i)
            if (uid_num(e->document,order->nodes[i],"common.tabIndex",0)!=i+1)
                changes[used++]=(uid_change){order->nodes[i],"common.tabIndex",uidNumber(i+1)};
        if (used) (void)report(e,uidSetProperties(e->document,changes,used));
    }
    invalidate(e);
}

static int tab_order_input(uid_editor *e,const xui_event_t *event) {
    tab_order_edit *order=&e->tab_order;
    if (order->revision!=uidDocumentRevision(e->document)) {
        finish_tab_order(e,0);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType==XUI_EVENT_KEY_DOWN) {
        if (event->iKey==XUI_KEY_ESCAPE || event->iKey==XUI_KEY_ENTER)
            finish_tab_order(e,event->iKey==XUI_KEY_ENTER);
        else if (event->iKey==XUI_KEY_TAB) {
            int backwards=(event->iModifiers&XUI_MOD_SHIFT)!=0;
            order->cursor=order->cursor<0 ? (backwards ? order->count-1 : 0) :
                (order->cursor+order->count+(backwards ? -1 : 1))%order->count;
            invalidate(e);
        } else if (event->iKey==XUI_KEY_SPACE) assign_tab_stop(e,order->cursor);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType==XUI_EVENT_POINTER_DOWN && event->iButton==XUI_POINTER_BUTTON_LEFT) {
        float x=event->fX,y=event->fY;
        /* Badges are painted over the controls, with the last badge on top. */
        for (int i=order->count-1;i>=0;--i) {
            if (contains_positive(tab_badge(e,order->nodes[i]),x,y)) {
                assign_tab_stop(e,i);
                return XUI_EVENT_DISPATCH_STOP;
            }
        }
        uid_id id=hit(e,x,y,0,0);
        for (int i=0;i<order->count;++i) {
            if (order->nodes[i]==id) {
                assign_tab_stop(e,i);
                break;
            }
        }
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType==XUI_EVENT_POINTER_UP || event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK ||
        event->iType==XUI_EVENT_CONTEXT_MENU) return XUI_EVENT_DISPATCH_STOP;
    return XUI_OK;
}

static int edit_graph_member(uid_editor *e,int command)
{
    int result=uidEditorFlushPendingEdits(e);
    if (result || e->menu_revision!=uidDocumentRevision(e->document)) return result;
    uid_id id=e->menu_member_owner;
    if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part) {
        result=uidEditorSelect(e,id,0);
        if (result) return result;
    }
    xui_widget canvas=graph_canvas(e,id);
    xui_flow_graph graph=canvas ? xuiFlowGraphWidgetGetGraph(canvas) : NULL;
    if (!graph) return UID_NOT_FOUND;
    const xui_flow_hit_t hit=e->menu_graph_hit;
    xui_flow_node_info_t node={.iSize=sizeof(node)};
    xui_flow_port_info_t port={.iSize=sizeof(port)};
    xui_flow_edge_info_t edge={.iSize=sizeof(edge)};
    int part=UID_GRAPH_NODES;
    const char *item=NULL,*owner=NULL;
    if (command==MENU_GRAPH_EDGE) {
        if (xuiFlowGraphGetEdge(graph,hit.iEdge,&edge)) return UID_NOT_FOUND;
        item=edge.sId;
        part=UID_GRAPH_EDGES;
    } else {
        if (xuiFlowGraphGetNode(graph,hit.iNode,&node)) return UID_NOT_FOUND;
        item=node.sId;
        if (command==MENU_GRAPH_PORT) {
            if (xuiFlowGraphGetPort(graph,hit.iNode,hit.iPort,&port)) return UID_NOT_FOUND;
            const uid_node_i *control=uid_node(e->document,id);
            int workflow=control && uidGraphIsWorkflow(control->type);
            item=port.sId;
            owner=workflow ? node.sType : node.sId;
            part=workflow ? UID_GRAPH_TYPE_PORTS : UID_GRAPH_PORTS;
        } else if (command==MENU_GRAPH_TYPE) {
            item=node.sType;
            part=UID_GRAPH_TYPES;
        }
    }
    if (!item || !*item) return UID_NOT_FOUND;
    e->graph_item_hint=item;
    e->graph_owner_hint=owner;
    result=edit_property(e,uidGraphPart(part)->key,0);
    e->graph_item_hint=e->graph_owner_hint=NULL;
    return result;
}

static void context_menu_selected(xui_widget menu, int index, int command, void *user) {
    uid_editor *e = user;
    (void)menu;
    (void)index;
    if (command==MENU_SHOW_HIDDEN || command==MENU_ENABLE_DISABLED) {
        e->scene_options^=command==MENU_SHOW_HIDDEN ? UID_SCENE_SHOW_HIDDEN : UID_SCENE_ENABLE_DISABLED;
        e->refresh=1;
        invalidate(e);
    } else if (command==MENU_LIST_SELECT || command==MENU_LIST_TOGGLE || command==MENU_LIST_RANGE) {
        int result=uidEditorFlushPendingEdits(e);
        if (!result && e->menu_revision==uidDocumentRevision(e->document)) {
            uid_id id=hit(e,e->menu_x,e->menu_y,0,0);
            int row=list_row_at(e,id,e->menu_x,e->menu_y);
            uint32_t modifiers=command==MENU_LIST_RANGE ? XUI_MOD_SHIFT : command==MENU_LIST_TOGGLE ? XUI_MOD_CTRL : 0;
            if (row>=0) result=edit_list_selection(e,id,row,modifiers);
        }
        report(e,result);
    } else if (command==MENU_INITIAL_SELECT || command==MENU_INITIAL_CLEAR) {
        int result=uidEditorFlushPendingEdits(e);
        if (!result && e->menu_revision==uidDocumentRevision(e->document)) {
            uid_id id=hit(e,e->menu_x,e->menu_y,0,0);
            int clear=command==MENU_INITIAL_CLEAR;
            int row,column;
            if (table_cell_at(e,id,e->menu_x,e->menu_y,&row,&column)) {
                if (e->selected_part) result=uidEditorSelect(e,id,0);
                if (!result) result=edit_table_selection(e,id,clear ? -1 : row,clear ? -1 : column,0);
            } else {
                row=tree_row_at(e,id,e->menu_x,e->menu_y);
                if (row>=0) result=edit_tree_selection(e,id,clear ? -1 : row,0);
            }
        }
        report(e,result);
    } else if (command==MENU_DOCK_WINDOW || command==MENU_SECTION) {
        if (e->menu_revision==uidDocumentRevision(e->document)) {
            if (command==MENU_DOCK_WINDOW)
                (void)edit_dock_member(e,e->menu_member_owner,e->menu_member_part);
            else
                edit_section_member(e,e->menu_member_owner,e->menu_member_part);
        }
    } else if (command>=MENU_TABLE_DATA && command<=MENU_TABLE_MERGE) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document) || e->menu_table_column<=0) return;
        if (e->selection_count!=1 || e->selected[0]!=e->menu_member_owner || e->selected_part)
            if (uidEditorSelect(e,e->menu_member_owner,0)!=UID_OK) return;
        e->table_cell_row=e->menu_table_row;
        e->table_cell_column=e->menu_table_column;
        static const char *const properties[]={"rows","cellStyles","rowStyles","editorConfigs","merges"};
        (void)edit_property(e,properties[command-MENU_TABLE_DATA],0);
        e->table_cell_column=0;
    } else if (command>=MENU_GRAPH_NODE && command<=MENU_GRAPH_TYPE) {
        (void)edit_graph_member(e,command);
    } else if (command==MENU_CHART_ITEM) {
        int result=uidEditorFlushPendingEdits(e);
        if (!result && e->menu_revision==uidDocumentRevision(e->document))
            (void)edit_chart_item(e,e->menu_member_owner,&e->menu_chart_hit);
        else report(e,result);
    } else if (command>=MENU_TIMELINE_LAYER && command<=MENU_TIMELINE_SPAN) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        e->timeline_hint=&e->menu_timeline_target;
        (void)edit_property(e,uidTimelineKeys[command-MENU_TIMELINE_LAYER],0);
        e->timeline_hint=NULL;
    } else if (command==MENU_INVENTORY_SLOT || command==MENU_INVENTORY_SELECTION) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision==uidDocumentRevision(e->document) && e->menu_inventory_slot>=0)
            (void)edit_inventory_slot(e,e->menu_member_owner,e->menu_inventory_slot,command==MENU_INVENTORY_SELECTION);
    } else if (command==MENU_BAR_ITEM) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document) || e->menu_bar_item<0) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        e->bar_item_hint=e->menu_bar_item+1;
        (void)edit_property(e,"data.items",0);
        e->bar_item_hint=0;
    } else if (command==MENU_MESSAGE_ITEM) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document) || e->menu_message_index<0) return;
        uid_id id=e->menu_member_owner;
        int part=(int)uid_num(e->document,id,"data.sourceMode",UID_MESSAGE_ROWS);
        if (part<UID_MESSAGE_ROWS || part>UID_MESSAGE_FILE) return;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        const uid_message_target message={.index=e->menu_message_index,.id=e->menu_message_id};
        e->message_hint=&message;
        (void)edit_property(e,uidMessageKeys[part],0);
        e->message_hint=NULL;
    } else if (command==MENU_BREADCRUMB_ITEM || command==MENU_BREADCRUMB_SEPARATOR) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        edit_breadcrumb_item(e,e->menu_breadcrumb_item,command==MENU_BREADCRUMB_SEPARATOR);
    } else if (command==MENU_TAG_ITEM || command==MENU_TAG_INPUT) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        if (command==MENU_TAG_ITEM && e->menu_tag_index>=0)
            report(e,tag_edit(e,id,uidEditorNodeWidget(e,id),e->menu_tag_index,0));
        else (void)edit_property(e,command==MENU_TAG_INPUT ? "text.inputText" : "data.tags",0);
    } else if (command==MENU_MSGBOX_PART) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        (void)edit_msgbox_part(e,id,e->menu_msgbox_hit);
    } else if (command==MENU_FILE_DIALOG_PART || command==MENU_PROPERTY_GRID_ITEM) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        if (command==MENU_FILE_DIALOG_PART) edit_file_dialog_part(e,e->menu_file_part,e->menu_file_index);
        else {
            e->property_grid_hint=e->menu_property_grid_item+1;
            (void)edit_property(e,"data.properties",1);
            e->property_grid_hint=0;
        }
    } else if (command==MENU_TOAST_ITEM || command==MENU_TOAST_TITLE || command==MENU_TOAST_MESSAGE) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        if (command==MENU_TOAST_ITEM) edit_toast_row(e,e->menu_toast_fallback ? -1 : e->menu_toast_row);
        else (void)edit_property(e,command==MENU_TOAST_TITLE ? "text.title" : "text.message",0);
    } else if (command==MENU_POPUP_LABEL) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        (void)edit_popup_label(e,e->menu_popup_label);
    } else if (command==MENU_STEP) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        e->step_hint=e->menu_step+1;
        (void)edit_property(e,"data.steps",0);
        e->step_hint=0;
    } else if (command==MENU_PROGRESS_TRACK || command==MENU_PROGRESS_FILL) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        (void)edit_property(e,command==MENU_PROGRESS_TRACK ? "data.trackPatchSource" : "data.fillPatchSource",0);
    } else if (command==MENU_CANVAS_COMMAND || command==MENU_IMAGE_ARTWORK ||
               command==MENU_QR_ENCODING || command==MENU_QR_ICON || command==MENU_SCROLL_VIEWPORT) {
        int result=uidEditorFlushPendingEdits(e);
        if (result) { report(e,result); return; }
        if (e->menu_revision!=uidDocumentRevision(e->document)) return;
        uid_id id=e->menu_member_owner;
        if (e->selection_count!=1 || e->selected[0]!=id || e->selected_part)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        if (command==MENU_CANVAS_COMMAND && e->menu_canvas.index>=0) e->canvas_hint=&e->menu_canvas;
        const char *key=command==MENU_SCROLL_VIEWPORT ? "value.offsetX" :
            command==MENU_CANVAS_COMMAND ? "data.commands" : command==MENU_IMAGE_ARTWORK ? "data.source" :
            command==MENU_QR_ENCODING ? "data.value" : "data.iconSource";
        (void)edit_property(e,key,0);
        e->canvas_hint=NULL;
    } else if (command==MENU_TAB_ORDER) report(e,start_tab_order(e));
    else report(e,clipboard_command(e,command,1));
}

static void select_context_event(xui_widget menu,int index,int command,void *user) {
    (void)menu;
    (void)index;
    uid_editor *e=user;
    if (uidEditorFlushPendingEdits(e) || e->menu_revision!=uidDocumentRevision(e->document)) return;
    uid_id id=e->menu_member_owner;
    uid_node_info node;
    if (uidNodeGet(e->document,id,&node)!=UID_OK) return;
    const uid_control_desc *control=uidFindControl(e->context,node.type);
    if (!control) return;
    if (command==-1) {
        if (e->selection_count!=1 || e->selected[0]!=id)
            if (uidEditorSelect(e,id,0)!=UID_OK) return;
        (void)uidEditorShowEvents(e,1);
    } else if (command>=0 && command<control->event_count) {
        (void)edit_event(e,id,control->events[command].id);
    }
}

static int build_context_events(uid_editor *e,uid_id id,const uid_control_desc *control) {
    if (!e->context_events) {
        xui_menu_desc_t desc={.iSize=sizeof(desc),.pOwner=e->context_menu,.pFont=host_font(e)};
        int result=xuiMenuCreate(e->host.xui,&e->context_events,&desc);
        if (result) return result;
        result=xuiMenuSetSelect(e->context_events,select_context_event,e);
        if (result) {
            xuiWidgetDestroy(e->context_events);
            e->context_events=NULL;
            return result;
        }
    }
    int result=xuiMenuSetFont(e->context_events,host_font(e));
    xui_menu_item_t items[XUI_MENU_ITEM_CAPACITY];
    char *labels[XUI_MENU_ITEM_CAPACITY]={0};
    int more=control->event_count>XUI_MENU_ITEM_CAPACITY;
    int count=more ? XUI_MENU_ITEM_CAPACITY-1 : control->event_count;
    for (int i=0;!result && i<count;++i) {
        const uid_event_desc *event=&control->events[i];
        uid_binding binding={0};
        (void)uidGetBinding(e->document,id,event->id,&binding);
        if (*binding.handler) {
            size_t size=strlen(event->name)+strlen(binding.handler)+4;
            labels[i]=malloc(size);
            if (!labels[i]) { result=UID_ERROR; break; }
            snprintf(labels[i],size,"%s [%s]",event->name,binding.handler);
        }
        items[i]=(xui_menu_item_t){.sText=labels[i] ? labels[i] : event->name,
            .sShortcut=!strcmp(event->id,control->default_event) ? "Ctrl+双击" : NULL,
            .iState=e->host.ensure_handler || (*binding.handler && e->host.show_code) ? XUI_MENU_ITEM_ENABLED : 0,
            .iValue=i};
    }
    if (more) items[count]=(xui_menu_item_t){.sText="查看全部事件",.iState=XUI_MENU_ITEM_ENABLED,.iValue=-1};
    if (!result) result=xuiMenuSetItems(e->context_events,items,count+more);
    for (int i=0;i<count;++i) free(labels[i]);
    return result;
}

static int open_context_menu(uid_editor *e, float x, float y) {
    int result=uidEditorFlushPendingEdits(e);
    if (result) return result;
    if (!e->context_menu) {
        xui_menu_desc_t desc = {.iSize=sizeof(desc), .pOwner=e->overlay, .pFont=host_font(e)};
        result = xuiMenuCreate(e->host.xui, &e->context_menu, &desc);
        if (result) return result;
        result = xuiMenuSetSelect(e->context_menu, context_menu_selected, e);
        if (result) {
            xuiWidgetDestroy(e->context_menu);
            e->context_menu = NULL;
            return result;
        }
    }
    result = xuiMenuSetFont(e->context_menu, host_font(e));
    if (result) return result;
    xuiSetFocusWidget(e->host.xui, e->overlay);
    uid_id node = hit(e, x, y, 0, 0);
    int dock_member=dock_member_at(e,node,x,y);
    const uid_node_i *target=uid_node(e->document,node);
    int kind=target ? uidSectionKind(target->type) : UID_SECTION_NONE;
    int section=section_member_at(e,node,kind,x,y);
    if (!selected(e, node) && (result = uidEditorSelect(e, node, 0))) return result;
    e->menu_x = x;
    e->menu_y = y;
    e->menu_revision=uidDocumentRevision(e->document);
    e->menu_member_owner=node;
    e->menu_member_part=dock_member ? dock_member : section;
    e->menu_table_column=0;
    e->menu_inventory_slot=target && !strcmp(target->type,"xui.inventoryGrid") ?
        inventory_slot(uidEditorNodeWidget(e,node),x,y) : -1;
    int bar=target ? uidBarKind(target->type) : UID_BAR_NONE;
    xui_widget bar_widget=bar ? uidEditorNodeWidget(e,node) : NULL;
    int bar_overflow=0;
    if (bar_widget && bar==UID_BAR_TOOLBAR) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(bar_widget);
        bar_overflow=contains_positive(xuiToolbarGetOverflowRect(bar_widget),x-bounds.fX,y-bounds.fY);
    }
    e->menu_bar_item=bar_overflow ? xuiToolbarGetOverflowFirst(bar_widget) : uidBarVisualItemAt(bar_widget,bar,x,y);
    free(e->menu_message_id);
    e->menu_message_id=NULL;
    e->menu_message_index=-1;
    int message_part=UID_MESSAGE_ROWS;
    if (target && !strcmp(target->type,"xui.messageList")) {
        message_part=(int)uid_num(e->document,node,"data.sourceMode",UID_MESSAGE_ROWS);
        xui_widget widget=uidEditorNodeWidget(e,node);
        e->menu_message_index=widget ? xuiMessageListGetNodeAt(widget,x,y) : -1;
        if (e->menu_message_index>=0 && message_part!=UID_MESSAGE_ROWS) {
            const xui_message_node_t *message=xuiMessageListGetNode(widget,e->menu_message_index);
            if (message && message->sId && *message->sId) {
                e->menu_message_id=uid_dup(message->sId);
                if (!e->menu_message_id) return UID_ERROR;
            }
        }
    }
    xui_widget breadcrumb=target && uidNavigationKind(target->type)==UID_NAV_BREADCRUMB ? uidEditorNodeWidget(e,node) : NULL;
    int breadcrumb_separator=0;
    e->menu_breadcrumb_item=-1;
    if (visible_at(breadcrumb,x,y)) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(breadcrumb);
        e->menu_breadcrumb_item=uidBreadcrumbHit(breadcrumb,x-bounds.fX,y-bounds.fY,&breadcrumb_separator);
        if (breadcrumb_separator) e->menu_breadcrumb_item=-1;
    }
    xui_widget tags=target && uidInputKind(target->type)==UID_INPUT_TAGS ? uidEditorNodeWidget(e,node) : NULL;
    int tag_input=0;
    e->menu_tag_index=-1;
    if (visible_at(tags,x,y)) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(tags);
        e->menu_tag_index=uidTagHit(tags,x-bounds.fX,y-bounds.fY,NULL);
        tag_input=contains_positive(xuiTagInputGetInputRect(tags),x-bounds.fX,y-bounds.fY);
    }
    e->menu_msgbox_hit=target && !strcmp(target->type,"xui.msgBox") ? msgbox_canvas_hit(e,node,x,y) : UID_MSGBOX_HIT_NONE;
    e->menu_file_part=-1;
    xui_widget file_dialog=target && !strcmp(target->type,"xui.fileDialog") ? uidEditorNodeWidget(e,node) : NULL;
    if (visible_at(file_dialog,x,y)) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(file_dialog);
        uid_file_data data;
        if (!file_dialog_hit(e,node,file_dialog,x-bounds.fX,y-bounds.fY,&data,&e->menu_file_part,&e->menu_file_index))
            e->menu_file_part=-1;
        uidFileDataClear(&data);
    }
    xui_widget property_grid=target && !strcmp(target->type,"xui.propertyGrid") ? uidEditorNodeWidget(e,node) : NULL;
    int property_row=property_grid ? propertyGridRowAt(property_grid,x,y) : -1;
    e->menu_property_grid_item=property_row>=0 ? xuiPropertyGridGetVisibleProperty(property_grid,property_row) : -1;
    e->menu_toast_row=-1;
    e->menu_toast_fallback=0;
    xui_widget toast_widget=target && !strcmp(target->type,"xui.toast") ? uidEditorNodeWidget(e,node) : NULL;
    if (visible_at(toast_widget,x,y)) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(toast_widget);
        uid_toast_queue queue;
        int close;
        e->menu_toast_row=toast_canvas_hit(e,node,toast_widget,x-bounds.fX,y-bounds.fY,&queue,&close);
        e->menu_toast_fallback=!queue.count;
        uidToastQueueClear(&queue);
    }
    e->menu_popup=target && !strcmp(target->type,"xui.popup");
    e->menu_popup_label=e->menu_popup ? popup_canvas_label(e,node,x,y,NULL) : -1;
    xui_widget steps=target && !strcmp(target->type,"xui.stepBar") ? uidEditorNodeWidget(e,node) : NULL;
    e->menu_step=-1;
    if (visible_at(steps,x,y)) {
        xui_rect_t bounds=xuiWidgetGetWorldRect(steps);
        e->menu_step=uidStepAt(steps,x-bounds.fX,y-bounds.fY);
    }
    xui_widget drawing=target && !strcmp(target->type,"xui.canvas") ? uidEditorNodeWidget(e,node) : NULL;
    e->menu_canvas=(uid_canvas_target){.index=-1};
    if (drawing && visible_at(xuiCanvasGetViewportWidget(drawing),x,y) &&
        uidCanvasViewportPoint(drawing,x,y,e->zoom,&e->menu_canvas.point)) {
        uid_value value;
        uid_canvas_commands commands={0};
        if (uidGetProperty(e->document,node,"data.commands",&value)==UID_OK &&
            uidCanvasCommandsRead(value.text,&commands)==UID_OK)
            e->menu_canvas.index=uidCanvasHitCommand(drawing,e->document,node,&commands,e->menu_canvas.point,e->zoom,
                e->runtime.asset_path,e->runtime.user);
        uidCanvasCommandsClear(&commands);
    }
    uint32_t edit = !e->selected_part && e->selected[0] != uidDocumentRoot(e->document) ? XUI_MENU_ITEM_ENABLED : 0;
    uint32_t paste = *e->clipboard && paste_target(e, 1).slot ? XUI_MENU_ITEM_ENABLED : 0;
    xui_menu_item_t items[XUI_MENU_ITEM_CAPACITY] = {
        {.sText="复制", .sShortcut="Ctrl+C", .iState=edit, .iValue=MENU_COPY},
        {.sText="剪切", .sShortcut="Ctrl+X", .iState=edit, .iValue=MENU_CUT},
        {.sText="粘贴", .sShortcut="Ctrl+V", .iState=paste, .iValue=MENU_PASTE},
        {.iType=XUI_MENU_ITEM_SEPARATOR},
        {.sText="删除", .sShortcut="Delete", .iState=edit | XUI_MENU_ITEM_DANGER, .iValue=MENU_DELETE},
    };
    int count=5,row=list_row_at(e,node,x,y),column;
    xui_widget graph=graph_canvas(e,node);
    e->menu_graph_hit=(xui_flow_hit_t){.iSize=sizeof(e->menu_graph_hit)};
    if (graph && xuiFlowGraphWidgetHitTest(graph,x,y,&e->menu_graph_hit))
        e->menu_graph_hit.iType=XUI_FLOW_HIT_NONE;
    xui_widget timeline=target && !strcmp(target->type,"xui.timeLineView") ? uidEditorNodeWidget(e,node) : NULL;
    xui_rect_t timeline_bounds=timeline ? xuiWidgetGetWorldRect(timeline) : (xui_rect_t){0};
    if (e->menu_member_part>0) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        const char *caption=dock_member ? "编辑此窗口" : kind==UID_SECTION_ACCORDION ? "编辑此分组" : "编辑此页面";
        items[count++]=(xui_menu_item_t){.sText=caption,.iState=XUI_MENU_ITEM_ENABLED,
            .iValue=dock_member ? MENU_DOCK_WINDOW : MENU_SECTION};
    } else if (e->menu_inventory_slot>=0) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText="编辑此槽位",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_INVENTORY_SLOT};
        items[count++]=(xui_menu_item_t){.sText="设置此槽位的初始选择",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_INVENTORY_SELECTION};
    } else if (e->menu_bar_item>=0) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=bar_overflow ? "编辑溢出条目" : "编辑此条目",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_BAR_ITEM};
    } else if (e->menu_message_index>=0) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=message_part==UID_MESSAGE_ROWS ? "编辑此消息" : "在消息来源中定位",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_MESSAGE_ITEM};
    } else if (breadcrumb) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=e->menu_breadcrumb_item>=0 ? "编辑此路径项" : "编辑路径",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_BREADCRUMB_ITEM};
        if (breadcrumb_separator)
            items[count++]=(xui_menu_item_t){.sText="编辑分隔符",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_BREADCRUMB_SEPARATOR};
    } else if (tags) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=e->menu_tag_index>=0 ? "编辑此标签" : "编辑标签",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TAG_ITEM};
        if (tag_input)
            items[count++]=(xui_menu_item_t){.sText="编辑初始输入",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TAG_INPUT};
    } else if (e->menu_msgbox_hit!=UID_MSGBOX_HIT_NONE) {
        const char *caption=e->menu_msgbox_hit==UID_MSGBOX_HIT_MESSAGE ? "编辑正文" :
            e->menu_msgbox_hit==UID_MSGBOX_HIT_ICON ? "编辑图标" : "编辑此按钮";
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=caption,.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_MSGBOX_PART};
    } else if (e->menu_file_part>=0) {
        const char *const captions[]={"编辑文件类型","编辑此常用位置","编辑此文件条目","编辑此文案",
            "编辑初始目录","编辑初始文件名"};
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=captions[e->menu_file_part],.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_FILE_DIALOG_PART};
    } else if (e->menu_property_grid_item>=0) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText="编辑此属性",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_PROPERTY_GRID_ITEM};
    } else if (e->menu_toast_row>=0) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=e->menu_toast_fallback ? "编辑通知队列" : "编辑此通知",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TOAST_ITEM};
        if (e->menu_toast_fallback) {
            items[count++]=(xui_menu_item_t){.sText="编辑默认标题",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TOAST_TITLE};
            items[count++]=(xui_menu_item_t){.sText="编辑默认正文",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TOAST_MESSAGE};
        }
    } else if (e->menu_popup) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=e->menu_popup_label>=0 ? "编辑此标签" : "编辑内容标签",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_POPUP_LABEL};
    } else if (steps) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=e->menu_step>=0 ? "编辑此步骤" : "编辑步骤",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_STEP};
    } else if (target && (!strcmp(target->type,"xui.scrollFrame") || !strcmp(target->type,"xui.scrollView"))) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText="编辑内容与初始视口",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_SCROLL_VIEWPORT};
    } else if (target && !strcmp(target->type,"xui.progress")) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText="编辑轨道贴图",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_PROGRESS_TRACK};
        items[count++]=(xui_menu_item_t){.sText="编辑填充贴图",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_PROGRESS_FILL};
    } else if (drawing) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=e->menu_canvas.index>=0 ? "编辑此绘制命令" : "编辑绘制命令",
            .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_CANVAS_COMMAND};
    } else if (target && !strcmp(target->type,"xui.image")) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText="编辑图片和显示区域",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_IMAGE_ARTWORK};
    } else if (target && !strcmp(target->type,"xui.qrCode")) {
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText="编辑二维码内容和版本",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_QR_ENCODING};
        items[count++]=(xui_menu_item_t){.sText="编辑中心图标",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_QR_ICON};
    } else if (chart_item_at(e,node,x,y,&e->menu_chart_hit)) {
        const char *label=e->menu_chart_hit.iPart==XUI_CHART_HIT_LEGEND ? "编辑此系列" : "编辑此数据点";
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=label,.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_CHART_ITEM};
    } else if (timeline && uidTimelineTargetAt(timeline,x-timeline_bounds.fX,y-timeline_bounds.fY,&e->menu_timeline_target)) {
        const uid_timeline_target *item=&e->menu_timeline_target;
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        if (item->frame<0)
            items[count++]=(xui_menu_item_t){.sText="编辑此图层",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TIMELINE_LAYER};
        else {
            if (item->span>=0)
                items[count++]=(xui_menu_item_t){.sText="编辑此区段",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TIMELINE_SPAN};
            items[count++]=(xui_menu_item_t){.sText="设置此帧",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TIMELINE_FRAME};
        }
    } else if (e->menu_graph_hit.iType==XUI_FLOW_HIT_NODE || e->menu_graph_hit.iType==XUI_FLOW_HIT_PORT ||
               e->menu_graph_hit.iType==XUI_FLOW_HIT_EDGE) {
        int kind=e->menu_graph_hit.iType;
        int workflow=target && uidGraphIsWorkflow(target->type);
        int command=kind==XUI_FLOW_HIT_PORT ? MENU_GRAPH_PORT : kind==XUI_FLOW_HIT_EDGE ? MENU_GRAPH_EDGE : MENU_GRAPH_NODE;
        const char *label=kind==XUI_FLOW_HIT_PORT ? (workflow ? "编辑类型端口" : "编辑端口") :
                          kind==XUI_FLOW_HIT_EDGE ? "编辑连线" : "编辑节点";
        items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
        items[count++]=(xui_menu_item_t){.sText=label,.iState=XUI_MENU_ITEM_ENABLED,.iValue=command};
        if (workflow && kind==XUI_FLOW_HIT_NODE)
            items[count++]=(xui_menu_item_t){.sText="编辑节点类型",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_GRAPH_TYPE};
    } else if (row>=0) {
        xui_widget list=uidEditorNodeWidget(e,node);
        if (xuiWidgetGetEffectiveEnabled(list) && xuiListViewIsItemEnabled(list,row)) {
            items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
            items[count++]=(xui_menu_item_t){.sText="设为初始选中",.sShortcut="Alt+单击",
                .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_LIST_SELECT};
            items[count++]=(xui_menu_item_t){.sText="切换初始选中",.sShortcut="Ctrl+Alt+单击",
                .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_LIST_TOGGLE};
            if (xuiListViewGetSelectionMode(list)==XUI_SELECTION_RANGE)
                items[count++]=(xui_menu_item_t){.sText="扩展初始选区",.sShortcut="Shift+Alt+单击",
                    .iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_LIST_RANGE};
        }
    } else {
        int tree_row=tree_row_at(e,node,x,y);
        xui_widget tree=tree_row>=0 ? uidEditorNodeWidget(e,node) : NULL;
        xui_widget table=table_cell_at(e,node,x,y,&row,&column) ? table_view_for(e,node) : NULL;
        const xui_table_view_column_t *definition=table ? xuiTableViewGetColumn(table,column) : NULL;
        if (definition && definition->iId>0) {
            e->menu_table_row=row;
            e->menu_table_column=definition->iId;
            items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
            items[count++]=(xui_menu_item_t){.sText="编辑单元格数据",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TABLE_DATA};
            items[count++]=(xui_menu_item_t){.sText="编辑单元格样式",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TABLE_CELL_STYLE};
            if (target && !strcmp(target->type,"xui.tableGrid"))
                items[count++]=(xui_menu_item_t){.sText="配置此单元格编辑器",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TABLE_CELL_EDITOR};
            items[count++]=(xui_menu_item_t){.sText="编辑合并区域",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TABLE_MERGE};
            items[count++]=(xui_menu_item_t){.sText="编辑行样式",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TABLE_ROW_STYLE};
        }
        if ((tree && xuiWidgetGetEffectiveEnabled(tree)) || (table && xuiWidgetGetEffectiveEnabled(table))) {
            uint32_t available=table || xuiTreeViewGetNodeEnabled(tree,tree_row) ? XUI_MENU_ITEM_ENABLED : 0;
            items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
            items[count++]=(xui_menu_item_t){.sText="设为初始选中",.sShortcut="Alt+单击",
                .iState=available,.iValue=MENU_INITIAL_SELECT};
            items[count++]=(xui_menu_item_t){.sText="清除初始选中",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_INITIAL_CLEAR};
        }
    }
    items[count++]=(xui_menu_item_t){.iType=XUI_MENU_ITEM_SEPARATOR};
    const uid_control_desc *control=target ? uidFindControl(e->context,target->type) : NULL;
    if (control && control->event_count && (e->host.ensure_handler || e->host.show_code)) {
        result=build_context_events(e,node,control);
        if (result) return result;
        items[count++]=(xui_menu_item_t){.sText="编辑事件",.iType=XUI_MENU_ITEM_SUBMENU,
            .iState=XUI_MENU_ITEM_ENABLED,.pSubmenu=e->context_events};
    }
    items[count++]=(xui_menu_item_t){.sText="设置 Tab 顺序",.iState=XUI_MENU_ITEM_ENABLED,.iValue=MENU_TAB_ORDER};
    items[count++]=(xui_menu_item_t){.sText="显示启动时隐藏的控件",.iType=XUI_MENU_ITEM_CHECK,
        .iState=XUI_MENU_ITEM_ENABLED | ((e->scene_options&UID_SCENE_SHOW_HIDDEN) ? XUI_MENU_ITEM_CHECKED : 0),
        .iValue=MENU_SHOW_HIDDEN};
    items[count++]=(xui_menu_item_t){.sText="临时启用画布控件",.iType=XUI_MENU_ITEM_CHECK,
        .iState=XUI_MENU_ITEM_ENABLED | ((e->scene_options&UID_SCENE_ENABLE_DISABLED) ? XUI_MENU_ITEM_CHECKED : 0),
        .iValue=MENU_ENABLE_DISABLED};
    result = xuiMenuSetItems(e->context_menu,items,count);
    return result ? result : xuiMenuOpenAt(e->context_menu, e->overlay, x, y);
}

static int canvas_event(xui_widget w, const xui_event_t *event, void *u) {
    uid_editor *e = u;
    uid_id id;
    uid_node_info n;
    int i, r = 0;
    float dx, dy;
    xui_rect_t rect, pr;
    if (event->iPhase != XUI_EVENT_PHASE_TARGET)
        return XUI_OK;
    /* Giving the overlay keyboard focus must keep the artboard viewport in place. */
    if (event->iType == XUI_EVENT_FOCUS && e->scroll)
        return XUI_EVENT_DISPATCH_STOP;
    if (e->tab_order.count) return tab_order_input(e,event);
    if (e->drag==1 && e->resize_edges &&
        (event->iType==XUI_EVENT_POINTER_DOWN || event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK ||
         (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT) ||
         (event->iType==XUI_EVENT_KEY_DOWN && event->iKey!=XUI_KEY_ESCAPE)))
        return XUI_EVENT_DISPATCH_STOP;
    if (event->iType==XUI_EVENT_KEY_DOWN || event->iType==XUI_EVENT_KEY_UP ||
        event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_DOWN ||
        event->iType==XUI_EVENT_POINTER_UP)
        sync_spacing_guides(e,event->iModifiers);
    if (event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_DOWN) {
        e->track_hover_x=event->fX;
        e->track_hover_y=event->fY;
    }
    if (e->drag==DRAG_TABLE_TRACK) {
        table_track_drag *drag=&e->track_drag;
        if (event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK) {
            table_track_guide guide=drag->guide;
            if (event->iButton==XUI_POINTER_BUTTON_LEFT && !drag->changed &&
                event->iPointerId==drag->pointer_id && event->iPointerType==drag->pointer_type &&
                valid_track_drag(e) && contains_positive(guide.handle,event->fX,event->fY)) {
                (void)finish_track_drag(e,1);
                edit_layout_track(e,guide);
            }
            return XUI_EVENT_DISPATCH_STOP;
        }
        if (event->iType==XUI_EVENT_POINTER_DOWN ||
            event->iType==XUI_EVENT_POINTER_WHEEL || event->iType==XUI_EVENT_CONTEXT_MENU)
            return XUI_EVENT_DISPATCH_STOP;
        if (event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_UP ||
            event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) {
            if (event->iPointerId!=drag->pointer_id || event->iPointerType!=drag->pointer_type ||
                (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT))
                return XUI_EVENT_DISPATCH_STOP;
            if (!valid_track_drag(e)) {
                cancel_drag(e);
                return XUI_EVENT_DISPATCH_STOP;
            }
            if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) return XUI_OK;
            int result=resize_table_track(e,event);
            if (result) cancel_drag(e);
            else if (event->iType==XUI_EVENT_POINTER_UP) result=finish_track_drag(e,1);
            if (result) report(e,result);
            invalidate(e);
            return XUI_EVENT_DISPATCH_STOP;
        }
    }
    if (!e->drag && canvas_picker_input(e,event)) return XUI_EVENT_DISPATCH_STOP;
    if ((e->drag==DRAG_PICKER_NATIVE || e->drag==DRAG_SCALAR_NATIVE) && (event->iType==XUI_EVENT_POINTER_DOWN ||
        event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_UP ||
        event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK || event->iType==XUI_EVENT_POINTER_WHEEL))
        return XUI_EVENT_DISPATCH_STOP;
    if (collection_gesture_active(e) && (event->iType==XUI_EVENT_POINTER_DOWN ||
        event->iType==XUI_EVENT_POINTER_DOUBLE_CLICK)) return XUI_EVENT_DISPATCH_STOP;
    if (display_gesture_active(e) && event->iType==XUI_EVENT_POINTER_WHEEL) return XUI_EVENT_DISPATCH_STOP;
    if (collection_gesture_active(e) &&
        (event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_UP ||
         event->iType==XUI_EVENT_POINTER_CAPTURE_LOST)) {
        if (event->iPointerId!=e->collection_pointer || event->iPointerType!=e->collection_pointer_type ||
            (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT))
            return XUI_EVENT_DISPATCH_STOP;
        if (xuiGetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType)!=e->overlay ||
            e->collection_revision!=uidDocumentRevision(e->document) ||
            (display_gesture_active(e) && e->zoom!=e->display_drag_zoom)) {
            cancel_drag(e);
            return XUI_EVENT_DISPATCH_STOP;
        }
        if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) return XUI_OK;
    }
    if (e->drag==DRAG_LAYOUT_SPACING &&
        (event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_UP)) {
        spacing_drag *drag=&e->spacing;
        if (event->iPointerId!=drag->pointer_id || event->iPointerType!=drag->pointer_type ||
            (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT))
            return XUI_EVENT_DISPATCH_STOP;
        if (uidDocumentRevision(e->document)!=drag->revision || e->zoom!=drag->zoom) {
            cancel_drag(e);
            return XUI_EVENT_DISPATCH_STOP;
        }
        int result=track_spacing(e,event);
        if (result) {
            cancel_drag(e);
            report(e,result);
        } else if (event->iType==XUI_EVENT_POINTER_UP) {
            e->drag=0;
            xuiReleasePointerCaptureEx(e->host.xui,drag->pointer_id,drag->pointer_type,w);
            if (drag->value!=drag->initial)
                result=uidSetProperty(e->document,drag->node,spacing_properties[drag->metric].key,
                                      uidNumber(drag->value));
            if (result) { e->refresh=1; report(e,result); }
        }
        invalidate(e);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (e->drag==DRAG_LAYOUT_CHILD &&
        (event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_UP)) {
        layout_child_drag *drag=&e->arranged_child;
        if (event->iPointerId!=drag->pointer_id || event->iPointerType!=drag->pointer_type ||
            (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT))
            return XUI_EVENT_DISPATCH_STOP;
        if (uidDocumentRevision(e->document)!=drag->revision || e->zoom!=drag->zoom ||
            xuiGetPointerCaptureEx(e->host.xui,drag->pointer_id,drag->pointer_type)!=e->overlay) {
            cancel_drag(e);
            return XUI_EVENT_DISPATCH_STOP;
        }
        int result=track_layout_child(e,event);
        if (result) {
            cancel_drag(e);
            report(e,result);
        } else if (event->iType==XUI_EVENT_POINTER_UP) {
            end_layout_child(e);
            report(e,finish_layout_child(e,event));
            if (e->drop_preview_count) e->refresh=1;
            e->drop_preview_count=0;
        }
        invalidate(e);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if ((e->drag==DRAG_DOCK_NATIVE || e->drag==DRAG_SPLIT_NATIVE || e->drag==DRAG_TABLE_NATIVE) &&
        (event->iType==XUI_EVENT_POINTER_MOVE || event->iType==XUI_EVENT_POINTER_UP)) {
        (void)dispatch_native_edit(e,event);
        invalidate(e);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType == XUI_EVENT_POINTER_WHEEL) {
        if (e->drag==DRAG_SECTION_ROW) {
            const uid_node_i *owner=uid_node(e->document,e->drag_parent);
            xui_widget widget=uidEditorNodeWidget(e,e->drag_parent);
            if (owner && !strcmp(owner->type,"xui.tabs") && visible_at(widget,event->fX,event->fY) &&
                e->collection_revision==uidDocumentRevision(e->document)) {
                xui_rect_t world=xuiWidgetGetWorldRect(widget);
                if (contains_positive(xuiTabsGetTabBarRect(widget),event->fX-world.fX,event->fY-world.fY)) {
                    float wheel=event->fWheelX ? event->fWheelX : event->fWheelY;
                    float scroll=xuiTabsGetScroll(widget)-wheel*48*e->zoom;
                    (void)xuiTabsSetScroll(widget,fminf(xuiTabsGetMaxScroll(widget),fmaxf(0,scroll)));
                    e->current_x=event->fX;
                    e->current_y=event->fY;
                    invalidate(e);
                }
            }
            return XUI_EVENT_DISPATCH_STOP;
        }
        return scroll_canvas_content(e,event);
    }
    if (event->iType == XUI_EVENT_POINTER_CAPTURE_LOST && e->drag) {
        if (e->drag==DRAG_LAYOUT_SPACING &&
            (event->iPointerId!=e->spacing.pointer_id || event->iPointerType!=e->spacing.pointer_type))
            return XUI_OK;
        if (e->drag==DRAG_LAYOUT_CHILD &&
            (event->iPointerId!=e->arranged_child.pointer_id || event->iPointerType!=e->arranged_child.pointer_type ||
             xuiGetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType)==e->overlay))
            return XUI_OK;
        cancel_drag(e);
        return XUI_OK;
    }
    if (event->iType == XUI_EVENT_POINTER_DOUBLE_CLICK) {
        if (event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
        table_track_guide guide;
        if (track_guide_at(e,event->fX,event->fY,&guide)) {
            edit_layout_track(e,guide);
            return XUI_EVENT_DISPATCH_STOP;
        }
        id = hit(e, event->fX, event->fY, 0, 0);
        int row,column;
        if (!*e->tool && (event->iModifiers&XUI_MOD_ALT) &&
            (list_row_at(e,id,event->fX,event->fY)>=0 || tree_row_at(e,id,event->fX,event->fY)>=0 ||
             table_cell_at(e,id,event->fX,event->fY,&row,&column) || section_drop_header(e,event->fX,event->fY,0).member))
            return XUI_EVENT_DISPATCH_STOP;
        const uid_node_i *node=uid_node(e->document,id);
        if (node && !strcmp(node->type,"xui.window") &&
            window_button_at(uidEditorNodeWidget(e,id),event->fX,event->fY)) return XUI_EVENT_DISPATCH_STOP;
        if (e->drag)
            cancel_drag(e);
        if (!*e->tool && !(event->iModifiers & (XUI_MOD_CTRL | XUI_MOD_SHIFT | XUI_MOD_ALT)) &&
            (begin_split_native(e,id,event) || select_split_pane_label(e,event->fX,event->fY,1) ||
             table_header_edit(e,id,event) ||
             edit_collection_member(e,id,event))) return XUI_EVENT_DISPATCH_STOP;
        uidEditorSelect(e, id, 0);
        uidEditorEditDefaultEvent(e, id);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType == XUI_EVENT_KEY_DOWN) {
        if (event->iKey == XUI_KEY_ESCAPE) {
            if (e->drag)
                cancel_drag(e);
            else
                uidEditorSetTool(e, NULL);
            return XUI_EVENT_DISPATCH_STOP;
        }
        if (e->drag==DRAG_TABLE_NATIVE || e->drag==DRAG_TABLE_TRACK || e->drag==DRAG_LAYOUT_SPACING || e->drag==DRAG_LAYOUT_CHILD ||
            e->drag==DRAG_PICKER_NATIVE || e->drag==DRAG_LIST_SELECTION || e->drag==DRAG_TABLE_SELECTION ||
            e->drag==DRAG_SECTION_ROW || display_gesture_active(e))
            return XUI_EVENT_DISPATCH_STOP;
        if ((event->iModifiers & XUI_MOD_CTRL) && event->iKey == 'Z') {
            report(e, uidUndo(e->document));
            return XUI_EVENT_DISPATCH_STOP;
        }
        if ((event->iModifiers & XUI_MOD_CTRL) && event->iKey == 'Y') {
            report(e, uidRedo(e->document));
            return XUI_EVENT_DISPATCH_STOP;
        }
        int command = event->iKey == XUI_KEY_DELETE ? MENU_DELETE : 0;
        if ((event->iModifiers & (XUI_MOD_CTRL | XUI_MOD_ALT | XUI_MOD_SHIFT)) == XUI_MOD_CTRL) {
            if (event->iKey == 'C') command = MENU_COPY;
            if (event->iKey == 'X') command = MENU_CUT;
            if (event->iKey == 'V') command = MENU_PASTE;
        }
        if (command) {
            report(e, clipboard_command(e, command, 0));
            return XUI_EVENT_DISPATCH_STOP;
        }
        dx = event->iKey == XUI_KEY_LEFT ? -1 : event->iKey == XUI_KEY_RIGHT ? 1 : 0;
        dy = event->iKey == XUI_KEY_UP ? -1 : event->iKey == XUI_KEY_DOWN ? 1 : 0;
        if (dx || dy) {
            if (e->selected_part) return XUI_EVENT_DISPATCH_STOP;
            if (event->iModifiers & XUI_MOD_SHIFT) {
                dx *= 8;
                dy *= 8;
            }
            if (!uidBegin(e->document, "Nudge selection")) {
                for (i = 0; i < e->selection_count; ++i)
                    if (e->selected[i] != uidDocumentRoot(e->document) &&
                        !selected_ancestor(e, e->selected[i])) {
                        rect = node_rect(e->document, e->selected[i]);
                        rect.fX += (int)dx;
                        rect.fY += (int)dy;
                        if ((r = change_rect(e, e->selected[i], rect)))
                            break;
                    }
                if (r)
                    uidCancel(e->document);
                else
                    uidCommit(e->document);
            }
            return XUI_EVENT_DISPATCH_STOP;
        }
    }
    if (event->iType == XUI_EVENT_CONTEXT_MENU) {
        if (e->drag!=DRAG_SCALAR_NATIVE && e->drag!=DRAG_CHART_POINT)
            report(e, open_context_menu(e, event->fX, event->fY));
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType == XUI_EVENT_POINTER_DOWN && event->iButton == XUI_POINTER_BUTTON_LEFT) {
        if (uidEditorFlushPendingEdits(e))
            return XUI_EVENT_DISPATCH_STOP;
        xuiSetFocusWidget(e->host.xui, w);
        e->start_x = e->current_x = event->fX;
        e->start_y = e->current_y = event->fY;
        e->drag_changed = 0;
        e->resize_edges = 0;
        e->drop_placement=(layout_placement){0};
        if (e->spacing_guides_visible && begin_track_drag(e,event)) return XUI_EVENT_DISPATCH_STOP;
        if (e->spacing_guides_visible && e->selection_count==1 &&
            (e->padding_owner==e->selected[0] || editing_margins(e)) &&
            begin_spacing(e,event))
            return XUI_EVENT_DISPATCH_STOP;
        if (!*e->tool && (event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT))==XUI_MOD_ALT &&
            (begin_popup_label_drag(e,event) || begin_progress_drag(e,event) ||
             begin_image_destination(e,event) || begin_section_reorder(e,event))) {
            if (e->drag==DRAG_PROGRESS) {
                r=move_progress(e,event->fX,event->fY,0);
                if (r) { report(e,r); cancel_drag(e); }
                else invalidate(e);
            }
            return XUI_EVENT_DISPATCH_STOP;
        }
        if (e->spacing_guides_visible && begin_spacing(e,event)) return XUI_EVENT_DISPATCH_STOP;
        if (!(event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT))) {
            uint32_t edges=selection_handle_at(e,event->fX,event->fY);
            if (edges) {
                begin_selection_resize(e,edges);
                return XUI_EVENT_DISPATCH_STOP;
            }
            uid_id corner=span_handle_at(e,event->fX,event->fY);
            if (corner && begin_layout_child(e,corner,LAYOUT_CHILD_SPAN,event)) return XUI_EVENT_DISPATCH_STOP;
            int dock=dock_handle_at(e,event->fX,event->fY);
            if (dock && begin_layout_child(e,e->selected[0],LAYOUT_CHILD_DOCK_SIZE,event)) return XUI_EVENT_DISPATCH_STOP;
            int size=child_size_action_at(e,event->fX,event->fY);
            if (size && begin_layout_child(e,e->selected[0],size,event)) return XUI_EVENT_DISPATCH_STOP;
        }
        if (!(event->iModifiers & (XUI_MOD_CTRL | XUI_MOD_SHIFT | XUI_MOD_ALT)) &&
            section_header(e,hit(e,event->fX,event->fY,0,0),event->fX,event->fY)) return XUI_EVENT_DISPATCH_STOP;
        if (*e->tool) {
            container_drop target=drop_host_at(e,event->fX,event->fY,0);
            e->drag_parent=target.parent;
            e->drag_slot=target.slot;
            if (!e->drag_slot)
                return XUI_EVENT_DISPATCH_STOP;
            if (uidLayoutCanPlace(e->tool)) {
                r=plan_layout_drop(e,target,0,e->start_x,e->start_y,1,1,&e->drop_tracks,&e->drop_placement);
                clear_drop_tracks(e);
                if (r) {
                    report(e,r);
                    return XUI_EVENT_DISPATCH_STOP;
                }
            }
            e->drag = 2;
        } else {
            id = hit(e, event->fX, event->fY, 0, 0);
            if ((event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT))==XUI_MOD_ALT &&
                (begin_scalar_native(e,id,event) || begin_chart_point_drag(e,id,event))) return XUI_EVENT_DISPATCH_STOP;
            if ((event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT))==XUI_MOD_ALT &&
                (beginTerminalSelection(e,id,event) || beginCodeSelection(e,id,event) ||
                 begin_game_drag(e,id,event) || begin_graph_drag(e,id,event))) {
                xuiSetPointerCapture(e->host.xui,w);
                invalidate(e);
                return XUI_EVENT_DISPATCH_STOP;
            }
            if (!(event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT)) &&
                (begin_dock_native(e,id,event) || begin_split_native(e,id,event) ||
                 select_split_pane_label(e,event->fX,event->fY,0) ||
                 table_header_edit(e,id,event))) return XUI_EVENT_DISPATCH_STOP;
            int managed=layout_child_kind(e,id,NULL);
            const uid_node_i *hit_node=uid_node(e->document,id);
            int window_button=hit_node && !strcmp(hit_node->type,"xui.window") &&
                window_button_at(uidEditorNodeWidget(e,id),event->fX,event->fY);
            if (!(event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT)) &&
                (!managed || window_button) &&
                begin_window_drag(e,id,event)) {
                if (e->drag) xuiSetPointerCapture(e->host.xui,w);
                invalidate(e);
                return XUI_EVENT_DISPATCH_STOP;
            }
            int tree_view=hit_node && !strcmp(hit_node->type,"xui.treeView");
            int modifiers=event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT);
            /* Keep the existing one-gesture bottom-right resize before selection. */
            if (!modifiers && hit_node && !selected(e,id) && size_layout_kind(e,id,NULL)==XUI_LAYOUT_MANUAL) {
                xui_widget item=uidEditorNodeWidget(e,id);
                xui_rect_t bounds=xuiWidgetGetWorldRect(item);
                uint32_t edges=manual_edges(e,id,item)&(XUI_WINDOW_EDGE_RIGHT|XUI_WINDOW_EDGE_BOTTOM);
                if (edges && abs(event->fX-(bounds.fX+bounds.fW))<=9 &&
                    abs(event->fY-(bounds.fY+bounds.fH))<=9) {
                    if (uidEditorSelect(e,id,0)==UID_OK) begin_selection_resize(e,edges);
                    return XUI_EVENT_DISPATCH_STOP;
                }
            }
            xui_widget tree=tree_view ? uidEditorNodeWidget(e,id) : NULL;
            int tree_row=-1;
            int decoration=tree && !modifiers ?
                tree_decoration_at(tree,event->fX,event->fY,&tree_row) : 0;
            int tree_gesture=tree && (modifiers&XUI_MOD_ALT) && !(modifiers&XUI_MOD_SHIFT) &&
                (tree_row=tree_row_at(e,id,event->fX,event->fY))>=0;
            int list_row=(modifiers&XUI_MOD_ALT) ? list_row_at(e,id,event->fX,event->fY) : -1;
            int table_row=-1,table_column=-1;
            int table_selection=(modifiers&XUI_MOD_ALT) && !(modifiers&XUI_MOD_SHIFT) &&
                table_cell_at(e,id,event->fX,event->fY,&table_row,&table_column);
            if (decoration || tree_gesture || list_row>=0 || table_selection) {
                if ((e->selection_count!=1 || e->selected[0]!=id || (table_selection && e->selected_part)) &&
                    uidEditorSelect(e,id,0)!=UID_OK)
                    return XUI_EVENT_DISPATCH_STOP;
                if (decoration && (!xuiWidgetGetEffectiveEnabled(tree) || !xuiTreeViewGetNodeEnabled(tree,tree_row)))
                    return XUI_EVENT_DISPATCH_STOP;
                if (list_row>=0) {
                    xui_widget list=uidEditorNodeWidget(e,id);
                    if (!xuiWidgetGetEffectiveEnabled(list) || !xuiListViewIsItemEnabled(list,list_row))
                        return XUI_EVENT_DISPATCH_STOP;
                }
                if (table_selection && !xuiWidgetGetEffectiveEnabled(table_view_for(e,id)))
                    return XUI_EVENT_DISPATCH_STOP;
                if (xuiSetPointerCaptureEx(e->host.xui,event->iPointerId,event->iPointerType,w)!=XUI_OK)
                    return XUI_EVENT_DISPATCH_STOP;
                e->drag_parent=id;
                e->drag_row=table_selection ? table_row : list_row>=0 ? list_row : tree_row;
                e->collection_column=table_column;
                e->collection_revision=uidDocumentRevision(e->document);
                e->collection_pointer=event->iPointerId;
                e->collection_pointer_type=event->iPointerType;
                e->collection_modifiers=event->iModifiers;
                e->tree_decoration=decoration;
                if (table_selection) e->drag=DRAG_TABLE_SELECTION;
                else e->drag=list_row>=0 ? DRAG_LIST_SELECTION : decoration ? DRAG_TREE_DECORATION : DRAG_TREE_REPARENT;
                invalidate(e);
                return XUI_EVENT_DISPATCH_STOP;
            } else if (!(event->iModifiers & (XUI_MOD_CTRL | XUI_MOD_SHIFT | XUI_MOD_ALT)) &&
                       e->selection_count == 1 && e->selected[0] == id &&
                       (e->drag_row = collection_row_at(e,id,event->fX,event->fY,NULL,&i)) >= 0) {
                e->drag_parent = id;
                e->drag=i ? DRAG_TREE_ROW : DRAG_LIST_ROW;
            } else {
                if (managed && !(event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT)) &&
                    (e->selection_count<=1 || !selected(e,id)) && begin_layout_child(e,id,LAYOUT_CHILD_MOVE,event))
                    return XUI_EVENT_DISPATCH_STOP;
                if (event->iModifiers & (XUI_MOD_CTRL | XUI_MOD_SHIFT))
                    uidEditorSelect(e, id, 1);
                else if (e->selected_part || !selected(e, id))
                    uidEditorSelect(e, id, 0);
                if (id == uidDocumentRoot(e->document))
                    e->drag = 3;
                else {
                    /* A plain click never needs the two serialized history
                       snapshots. Keep capture and selection feedback now,
                       open the transaction before the first move instead. */
                    if (!managed && !e->document->before && can_refresh_locally(e) &&
                        e->selected[0]==id && !(event->iModifiers&(XUI_MOD_CTRL|XUI_MOD_SHIFT))) {
                        e->move_revision=uidDocumentRevision(e->document);
                        e->move_node=id;
                        e->drag=DRAG_PENDING_MOVE;
                    } else {
                        if (uidBegin(e->document,"Move selection"))
                            return XUI_EVENT_DISPATCH_STOP;
                        e->drag=1;
                    }
                    if (e->selection_count==1) record_drag_source_slot(e,e->selected[0]);
                    else record_move_roots(e);
                    for (i=0;i<e->selection_count;++i) e->starts[i]=node_rect(e->document,e->selected[i]);
                }
            }
        }
        xuiSetPointerCapture(e->host.xui, w);
        invalidate(e);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType == XUI_EVENT_POINTER_MOVE && e->drag) {
        int old_guide=e->drop_placement.guide.fW>0 || e->drop_preview_count;
        if (e->drag==DRAG_PENDING_MOVE) {
            if (event->fX==e->start_x && event->fY==e->start_y)
                return XUI_EVENT_DISPATCH_STOP;
            if (uidDocumentRevision(e->document)!=e->move_revision ||
                e->selection_count!=1 || e->selected[0]!=e->move_node ||
                report(e,uidBegin(e->document,"Move selection"))!=UID_OK) {
                cancel_drag(e);
                return XUI_EVENT_DISPATCH_STOP;
            }
            e->drag=1;
        }
        e->current_x = event->fX;
        e->current_y = event->fY;
        dx = (event->fX - e->start_x) / e->zoom;
        dy = (event->fY - e->start_y) / e->zoom;
        if (fabsf(dx) + fabsf(dy) > 2)
            e->drag_changed = 1;
        if (e->drag_changed && e->selection_count>0 &&
            ((e->drag==1 && !e->resize_edges) || (e->drag==DRAG_WINDOW_FRAME && !e->window_edges))) {
            r=track_section_drop(e,e->selected[0],event->fX,event->fY);
            if (!r && !section_drop_header(e,event->fX,event->fY,e->selected[0]).owner) {
                container_drop target=container_drop_at(e,e->selected[0],event->fX,event->fY);
                r=plan_node_drop(e,e->selected[0],target,event->fX,event->fY,&e->drop_tracks,&e->drop_placement);
                if (target.to && e->drop_placement.guide.fW<=0)
                    e->drop_placement.guide=visible_rect(target.to);
            } else e->drop_placement=(layout_placement){0};
            if (r) {
                report(e,r);
                cancel_drag(e);
                return XUI_EVENT_DISPATCH_STOP;
            }
        }
        if (e->drag == 1) {
            if (e->snap) {
                dx = roundf(dx / 8) * 8;
                dy = roundf(dy / 8) * 8;
            }
            for (i = 0; i < e->selection_count; ++i) {
                id = e->selected[i];
                if (!e->resize_edges && selected_ancestor(e, id))
                    continue;
                rect = e->starts[i];
                if (e->resize_edges) {
                    if (size_layout_kind(e,id,NULL)!=XUI_LAYOUT_MANUAL) continue;
                    uint32_t edges=e->resize_edges&manual_edges(e,id,uidEditorNodeWidget(e,id));
                    if (!edges) continue;
                    resize_rect(e,id,&rect,edges,dx,dy);
                } else if (id != uidDocumentRoot(e->document)) {
                    rect.fX += (int)dx;
                    rect.fY += (int)dy;
                }
                /* Several high-resolution pointer events can map to one grid
                   cell. Still hit-test drop targets and track the real pointer. */
                if (e->snap && !e->refresh && !old_guide && !e->drop_placement.guide.fW &&
                    id!=uidDocumentRoot(e->document) && can_refresh_locally(e)) {
                    xui_rect_t current=node_rect(e->document,id);
                    if (current.fX==rect.fX && current.fY==rect.fY &&
                        current.fW==rect.fW && current.fH==rect.fH)
                        return XUI_EVENT_DISPATCH_STOP;
                }
                if ((r = change_rect(e, id, rect)))
                    break;
            }
            if (r) {
                report(e, r);
                cancel_drag(e);
            } else
                e->refresh = can_refresh_locally(e) && e->selected[0]!=uidDocumentRoot(e->document) ?
                             REFRESH_BOUNDS : 1;
        } else if (e->drag==DRAG_POPUP_LABEL) {
            r=move_popup_label(e,event->fX,event->fY,0);
            if (r) { report(e,r); cancel_drag(e); }
        } else if (e->drag==DRAG_PROGRESS) {
            r=move_progress(e,event->fX,event->fY,0);
            if (r) { report(e,r); cancel_drag(e); }
        } else if (e->drag==DRAG_IMAGE_DESTINATION) {
            r=move_image_destination(e,event->fX,event->fY,0);
            if (r) { report(e,r); cancel_drag(e); }
        } else if (e->drag==DRAG_CHART_POINT) {
            r=move_chart_point(e,event->fX,event->fY,0);
            if (r) { report(e,r); cancel_drag(e); }
        } else if (e->drag==DRAG_TIMELINE_PLAYHEAD || e->drag==DRAG_TIMELINE_SELECTION) {
            trackTimeline(e,event->fX,event->fY);
        } else if (e->drag==DRAG_TERMINAL_SELECTION) {
            trackTerminalSelection(e,event->fX,event->fY);
        } else if (e->drag==DRAG_CODE_SELECTION) {
            trackCodeSelection(e,event->fX,event->fY);
        } else if (e->drag==DRAG_JOYSTICK) {
            track_joystick(e,event->fX,event->fY);
        } else if (e->drag==DRAG_GRAPH && e->drag_changed) {
            if (track_graph(e,event->fX,event->fY)) cancel_drag(e);
        } else if (e->drag==DRAG_WINDOW_FRAME && e->drag_changed) {
            r=update_window_frame(e,dx,dy);
            if (r) { report(e,r); cancel_drag(e); }
            else e->refresh=1;
        }
        /* The preview's SetRect and the property grid invalidate their own
           bounds. The scroll canvas paints only the fixed form background. */
        if (e->drag==1 && e->refresh==REFRESH_BOUNDS) invalidate_overlay(e);
        else invalidate(e);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (event->iType == XUI_EVENT_POINTER_UP && e->drag) {
        int drag = e->drag;
        /* Pointer capture can deliver a drop over the inactive workspace. */
        if (e->scroll && (drag==1 || drag==2 || drag==DRAG_WINDOW_FRAME) &&
            !contains(xuiWidgetGetWorldRect(w),event->fX,event->fY)) {
            cancel_drag(e);
            return XUI_EVENT_DISPATCH_STOP;
        }
        int collection_gesture=collection_gesture_active(e);
        if (drag==DRAG_TIMELINE_PLAYHEAD || drag==DRAG_TIMELINE_SELECTION)
            trackTimeline(e,event->fX,event->fY);
        if (drag==DRAG_TERMINAL_SELECTION) trackTerminalSelection(e,event->fX,event->fY);
        if (drag==DRAG_CODE_SELECTION) trackCodeSelection(e,event->fX,event->fY);
        if (drag==DRAG_JOYSTICK) track_joystick(e,event->fX,event->fY);
        e->current_x = event->fX;
        e->current_y = event->fY;
        e->drag = 0;
        if (collection_gesture)
            xuiReleasePointerCaptureEx(e->host.xui,e->collection_pointer,e->collection_pointer_type,e->overlay);
        else xuiReleasePointerCapture(e->host.xui,e->overlay);
        if (drag==DRAG_PENDING_MOVE) {
            invalidate_overlay(e);
            return XUI_EVENT_DISPATCH_STOP;
        }
        if (drag == 1 || drag==DRAG_WINDOW_FRAME) {
            int moving=e->drag_changed && e->selection_count>0 &&
                (drag==1 ? !e->resize_edges : !e->window_edges);
            container_drop target=moving ? container_drop_at(e,e->selected[0],event->fX,event->fY) : (container_drop){0};
            if (target.blocked || (moving && section_drop_header(e,event->fX,event->fY,e->selected[0]).owner)) {
                r=uidCancel(e->document);
                e->refresh=1;
            } else {
                if (target.to) r=move_into_slot(e,event->fX,event->fY,target);
                if (r) (void)uidCancel(e->document);
                else {
                    /* Only a same-parent move/resize has already been applied
                       to the live preview. Other observers still see the commit. */
                    e->committing_bounds=drag==1 && !target.to && can_refresh_locally(e);
                    r=uidCommit(e->document);
                    e->committing_bounds=0;
                }
            }
            if (r || target.to || e->drop_preview_count) e->refresh=1;
            e->drop_preview_count=0;
            clear_drop_tracks(e);
            report(e, r);
        }
        else if (drag==DRAG_TREE_ROW) {
            if (e->drag_changed) report(e,reorder_tree_row(e,event->fX,event->fY,0));
        }
        else if (drag==DRAG_TREE_REPARENT) {
            int toggle=(e->collection_modifiers&XUI_MOD_CTRL)!=0;
            if (e->drag_changed) {
                if (!toggle) report(e,reorder_tree_row(e,event->fX,event->fY,1));
            } else {
                uid_id tree=e->drag_parent;
                if (hit(e,event->fX,event->fY,0,0)==tree &&
                    tree_row_at(e,tree,event->fX,event->fY)==e->drag_row)
                    report(e,edit_tree_selection(e,tree,e->drag_row,toggle));
            }
        }
        else if (drag==DRAG_TREE_DECORATION) report(e,toggle_tree_decoration(e,event->fX,event->fY));
        else if (drag==DRAG_LIST_SELECTION) {
            uid_id list=e->drag_parent;
            if (!e->drag_changed && hit(e,event->fX,event->fY,0,0)==list &&
                list_row_at(e,list,event->fX,event->fY)==e->drag_row)
                report(e,edit_list_selection(e,list,e->drag_row,e->collection_modifiers));
        }
        else if (drag==DRAG_TABLE_SELECTION) {
            uid_id table=e->drag_parent;
            int row,column;
            if (!e->drag_changed && hit(e,event->fX,event->fY,0,0)==table &&
                table_cell_at(e,table,event->fX,event->fY,&row,&column) &&
                row==e->drag_row && column==e->collection_column)
                report(e,edit_table_selection(e,table,row,column,e->collection_modifiers&XUI_MOD_CTRL));
        }
        else if (drag==DRAG_LIST_ROW) {
            if (e->drag_changed) report(e,reorder_list_row(e,event->fX,event->fY));
        }
        else if (drag==DRAG_SECTION_ROW) {
            if (e->drag_changed) report(e,reorder_sections(e,event->fX,event->fY));
            e->refresh=1;
        }
        else if (drag==DRAG_POPUP_LABEL) {
            if (e->drag_changed || event->fX!=e->start_x || event->fY!=e->start_y)
                report(e,move_popup_label(e,event->fX,event->fY,1));
            e->refresh=1;
        }
        else if (drag==DRAG_PROGRESS) report(e,move_progress(e,event->fX,event->fY,1));
        else if (drag==DRAG_IMAGE_DESTINATION) report(e,move_image_destination(e,event->fX,event->fY,1));
        else if (drag==DRAG_CHART_POINT) {
            report(e,move_chart_point(e,event->fX,event->fY,1));
            clear_chart_drag(e);
        }
        else if (drag==DRAG_TIMELINE_PLAYHEAD || drag==DRAG_TIMELINE_SELECTION) report(e,finishTimeline(e,drag));
        else if (drag==DRAG_TERMINAL_SELECTION) report(e,finishTerminalSelection(e));
        else if (drag==DRAG_CODE_SELECTION) report(e,finishCodeSelection(e));
        else if (drag==DRAG_JOYSTICK || drag==DRAG_INVENTORY) report(e,finish_game_drag(e,drag,event->fX,event->fY));
        else if (drag==DRAG_GRAPH) report(e,finish_graph(e,event->fX,event->fY));
        else if (drag==DRAG_WINDOW_BUTTON && !e->drag_changed) report(e,activate_window_button(e,event->fX,event->fY));
        else if (drag == 2) {
            xui_widget slot = slot_widget(e, e->drag_parent, e->drag_slot);
            if (!slot)
                return XUI_EVENT_DISPATCH_STOP;
            pr = xuiWidgetGetWorldRect(slot);
            rect = (xui_rect_t){(int)((fminf(e->start_x, event->fX) - pr.fX) / e->zoom),
                                (int)((fminf(e->start_y, event->fY) - pr.fY) / e->zoom),
                                (int)(fabsf(event->fX - e->start_x) / e->zoom),
                                (int)(fabsf(event->fY - e->start_y) / e->zoom)};
            r=uidBegin(e->document,"Draw control");
            if (!r) {
                r = uidAddNode(e->document, e->tool, e->drag_parent, e->drag_slot, &id);
                if (!r) {
                    xui_rect_t initial = node_rect(e->document, id);
                    if (rect.fW < 8)
                        rect.fW = initial.fW;
                    if (rect.fH < 8)
                        rect.fH = initial.fH;
                    r = change_rect(e, id, rect);
                }
                if (!r) r=apply_layout_drop(e,id,&e->drop_placement);
                if (!r) r=uidCommit(e->document);
                if (r) (void)uidCancel(e->document);
                else r=uidEditorSelect(e,id,0);
            }
            report(e,r);
            uidEditorSetTool(e, NULL);
        } else {
            rect = (xui_rect_t){fminf(e->start_x, event->fX), fminf(e->start_y, event->fY),
                                fabsf(event->fX - e->start_x), fabsf(event->fY - e->start_y)};
            e->selection_count = 0;
            e->selected_part = 0;
            for (i = 1; i < uidNodeCount(e->document); ++i) {
                uidNodeAt(e->document, i, &n);
                xui_widget node = uidEditorNodeWidget(e, n.id);
                if (node) {
                    pr = visible_rect(node);
                    if (pr.fW > 0 && pr.fH > 0 && contains(rect, pr.fX, pr.fY) &&
                        contains(rect, pr.fX + pr.fW, pr.fY + pr.fH))
                        e->selected[e->selection_count++] = n.id;
                }
            }
            if (!e->selection_count)
                e->selected[e->selection_count++] = uidDocumentRoot(e->document);
        }
        if (drag!=1 || !can_refresh_locally(e)) e->refresh=1;
        invalidate(e);
        return XUI_EVENT_DISPATCH_STOP;
    }
    return XUI_OK;
}
static void clear_dock_previews(uid_editor *e) {
    for (int i=0;i<e->dock_preview_count;++i) xuiDockPanelStateFree(e->dock_previews[i].authored);
    e->dock_preview_count=0;
}

static void reveal_dock_window(uid_editor *e, uid_id owner, int slot) {
    xui_widget dock=uidEditorNodeWidget(e,owner);
    int index=dock_index_for_id(dock,slot);
    xui_dock_window_info_t info={.iSize=sizeof(info)};
    if (index<0 || xuiDockPanelGetWindowInfo(dock,index,&info)!=XUI_OK) return;
    if (info.iState==XUI_DOCK_PANEL_WINDOW_FLOATING ||
        (info.iState==XUI_DOCK_PANEL_WINDOW_DOCKED && xuiDockPanelGetPaneActiveWindow(dock,info.iPane)==index)) return;
    xvalue *authored=NULL;
    if (xuiDockPanelSaveState(dock,&authored)!=XUI_OK) return;
    int preview=0;
    if (info.iState==XUI_DOCK_PANEL_WINDOW_AUTO_HIDE) {
        preview=xuiDockPanelExpandAutoHideWindow(dock,index)==XUI_OK;
    } else if (info.iState==XUI_DOCK_PANEL_WINDOW_HIDDEN) {
        if (!info.bDockable) (void)xuiDockPanelSetWindowFlags(dock,index,info.bClosable,1);
        if (xuiDockPanelDockWindow(dock,index,info.iLastRegion,XUI_DOCK_PANEL_SIDE_FILL,0,&info.iPane)==XUI_OK) {
            (void)xuiDockPanelSetPaneActiveWindow(dock,info.iPane,index);
            preview=1;
        }
        if (!info.bDockable) (void)xuiDockPanelSetWindowFlags(dock,index,info.bClosable,0);
    } else if (info.iState==XUI_DOCK_PANEL_WINDOW_DOCKED) {
        preview=xuiDockPanelSetPaneActiveWindow(dock,info.iPane,index)==XUI_OK;
    }
    if (preview) e->dock_previews[e->dock_preview_count++]=(dock_preview){owner,authored};
    else xuiDockPanelStateFree(authored);
}

static void reveal_section(xui_widget widget, int kind, int id) {
    if (!widget) return;
    int index=section_index_for_id(widget,kind,id);
    if (index<0) return;
    /* Only the rebuilt design scene is enabled here. The form keeps its authored state. */
    if (kind==UID_SECTION_TABS) {
        if (!xuiWidgetGetEnabled(xuiTabsGetButtonWidget(widget,index))) {
            int enabled[UID_MAX_TABS_PAGES];
            int count=xuiTabsGetItemCount(widget);
            if (count>UID_MAX_TABS_PAGES) return;
            for (int i=0;i<count;++i) enabled[i]=i==index || xuiWidgetGetEnabled(xuiTabsGetButtonWidget(widget,i));
            (void)xuiTabsSetEnabledItems(widget,enabled,count);
        }
        if (xuiTabsGetSelected(widget)!=index) (void)xuiTabsSetSelected(widget,index);
        (void)xuiTabsEnsureVisible(widget,index);
    } else if (kind==UID_SECTION_ACCORDION) {
        if (!xuiAccordionIsSectionEnabled(widget,index)) (void)xuiAccordionSetSectionEnabled(widget,index,1);
        if (!xuiAccordionIsExpanded(widget,index)) (void)xuiAccordionSetExpanded(widget,index,1);
    } else if (kind==UID_SECTION_CAROUSEL) {
        (void)xuiCarouselSetCurrent(widget,index,0);
    }
}

static void reveal_selection_path(uid_editor *e) {
    if (!e->selection_count) return;
    xui_widget focus=xuiGetFocusWidget(e->host.xui);
    const uid_node_i *child=uid_node(e->document,e->selected[0]);
    /* Keep the destination visible after dropping siblings on an inactive page.
       A selection spanning different pages must not switch between them. */
    for (int i=1;i<e->selection_count;++i) {
        const uid_node_i *other=uid_node(e->document,e->selected[i]);
        if (!child || !other || child->parent!=other->parent || strcmp(child->slot,other->slot)) return;
    }
    if (!(e->scene_options&UID_SCENE_SHOW_HIDDEN))
        for (const uid_node_i *ancestor=child;ancestor;ancestor=uid_node(e->document,ancestor->parent))
            if (uid_num(e->document,ancestor->id,"visible",1)==0) return;
    int part_kind=selected_part_kind(e);
    if (part_kind==OUTLINE_DOCK_WINDOW) reveal_dock_window(e,child->id,e->selected_part);
    else if (part_kind>0) reveal_section(uidEditorNodeWidget(e,child->id),part_kind,e->selected_part);
    while (child && child->parent) {
        if ((!strcmp(child->type,"xui.window") || !strcmp(child->type,"xui.popup")) &&
            !uid_num(e->document,child->id,"behavior.open",1))
            (void)xuiWidgetSetVisible(uidEditorNodeWidget(e,child->id),1);
        const uid_node_i *parent=uid_node(e->document,child->parent);
        if (!parent) break;
        if (!strcmp(parent->type,"xui.dockPanel")) reveal_dock_window(e,parent->id,uidDockSlotId(child->slot));
        int kind=uidSectionKind(parent->type), slot=uidSectionSlotId(child->slot);
        if (kind && slot) reveal_section(uidEditorNodeWidget(e,parent->id),kind,slot);
        child=parent;
    }
    if (e->dock_preview_count && focus && xuiGetFocusWidget(e->host.xui)!=focus)
        (void)xuiSetFocusWidget(e->host.xui,focus);
}

static void reveal_table_column(uid_editor *e, int full) {
    xui_widget table=table_view_for(e,e->selected[0]);
    if (!table) return;
    float viewport=xuiTableViewGetViewportRect(table).fW;
    float x=0,y=0,left=0;
    if (viewport<=0 || xuiTableViewGetOffset(table,&x,&y)!=XUI_OK) return;
    for (int i=0;i<xuiTableViewGetColumnCount(table);++i) {
        const xui_table_view_column_t *column=xuiTableViewGetColumn(table,i);
        if (!column || !column->bVisible) continue;
        float width=xuiTableViewGetColumnWidth(table,i);
        if (column->iId==e->selected_part) {
            float right=left+width;
            int outside=right<=x || left>=x+viewport;
            if (full || outside) {
                float target=x;
                if (left<x || (width>viewport && outside)) target=left;
                else if (right>x+viewport) target=width>viewport ? left : right-viewport;
                if (target!=x) (void)xuiTableViewSetOffset(table,target,y);
            }
            return;
        }
        left+=width;
    }
}

static void remember_inventory_scroll(uid_editor *e)
{
    if (!e->scene || e->inventory_scroll_count) return;
    const xui_widget_type type=xuiInventoryGridGetType(e->host.xui);
    for (int i=0;i<e->scene->count;++i) {
        const uid_instance *item=&e->scene->items[i];
        if (xuiWidgetGetType(item->widget)!=type) continue;
        xui_scroll_model_t scroll;
        if (xuiInventoryGridGetScrollSnapshot(item->widget,&scroll)!=XUI_OK) continue;
        int index=e->inventory_scroll_count++;
        e->inventory_scroll[index].id=item->id;
        e->inventory_scroll[index].x=scroll.fScrollX/e->scene->zoom;
        e->inventory_scroll[index].y=scroll.fScrollY/e->scene->zoom;
        e->inventory_scroll[index].current=xuiInventoryGridGetCurrent(item->widget);
    }
}

void uidEditorAfterLayout(uid_editor *e) {
    if (!e || e->refresh) return;
    refresh_track_guides(e);
    /* Selection can rebuild the canvas between the two clicks of a double-click. */
    for (int i=0;i<e->inventory_scroll_count;++i) {
        uid_id id=e->inventory_scroll[i].id;
        const uid_node_i *node=uid_node(e->document,id);
        xui_widget widget=uidEditorNodeWidget(e,id);
        if (node && widget && !strcmp(node->type,"xui.inventoryGrid") &&
            xuiInventoryGridGetCurrent(widget)==e->inventory_scroll[i].current)
            (void)xuiInventoryGridSetScrollOffset(widget,e->inventory_scroll[i].x*e->zoom,e->inventory_scroll[i].y*e->zoom);
    }
    e->inventory_scroll_count=0;
    if (selected_part_kind(e)==OUTLINE_TABLE_COLUMN && (e->table_reveal==TABLE_REVEAL_PENDING || e->reveal_node)) {
        reveal_table_column(e,e->reveal_node!=0);
        e->table_reveal=TABLE_REVEAL_NONE;
    }
    if (!e->reveal_node) return;
    xui_widget widget=uidEditorNodeWidget(e,e->reveal_node);
    if (e->selected_part && e->reveal_node==e->selected[0]) {
        xui_widget part=outline_part_widget(e,widget);
        if (part) widget=part;
    }
    e->reveal_node=0;
    if (widget && e->scroll && xuiWidgetGetEffectiveVisible(widget))
        (void)xuiScrollViewEnsureChildVisible(e->scroll,widget);
}

typedef struct outline_rows {
    xui_tree_view_node_t *nodes;
    outline_part *parts;
    int count, part_count, control_count;
} outline_rows;

static int outline_part_id(uid_editor *e, uid_id owner, int part) {
    for (int i=0;i<e->outline_part_count;++i) {
        const outline_part *old=&e->outline_parts[i];
        if (old->owner==owner && old->part_id==part && !uid_node(e->document,(uid_id)old->tree_id))
            return old->tree_id;
    }
    while (e->next_outline_id>0 && uid_node(e->document,(uid_id)e->next_outline_id)) --e->next_outline_id;
    return e->next_outline_id>0 ? e->next_outline_id-- : 0;
}

static int append_outline_row(const uid_editor *e, outline_rows *rows, int id, int parent, const char *title) {
    int index=rows->count++;
    int exists=xuiTreeViewGetNodeById(e->tree,id)!=NULL;
    rows->nodes[index]=(xui_tree_view_node_t){.iId=id,.iParent=parent<0 ? -1 : rows->nodes[parent].iId,
        .iDepth=parent<0 ? 0 : rows->nodes[parent].iDepth+1,.sText=title,.bEnabled=1,
        .bExpanded=!exists || xuiTreeViewGetNodeExpanded(e->tree,id)};
    if (parent>=0) rows->nodes[parent].bHasChildren=1;
    return index;
}

static int append_outline_control(uid_editor *e, outline_rows *rows, const uid_node_i *node, int parent);

static int append_outline_children(uid_editor *e, outline_rows *rows, uid_id owner, int parent, int kind, int id) {
    for (int i=0;i<e->document->count;++i) {
        const uid_node_i *child=&e->document->nodes[i];
        if (child->parent!=owner) continue;
        if (id) {
            int slot=kind==OUTLINE_SPLIT_PANE ? uidSplitPaneId(child->slot) :
                     kind==OUTLINE_DOCK_WINDOW ? uidDockSlotId(child->slot) : uidSectionSlotId(child->slot);
            if (slot!=id) continue;
        }
        int result=append_outline_control(e,rows,child,parent);
        if (result) return result;
    }
    return UID_OK;
}

static int append_outline_part(uid_editor *e, outline_rows *rows, uid_id owner, int row,
                               int kind, int part, char **title) {
    int id=outline_part_id(e,owner,part);
    if (!id) return UID_LIMIT;
    rows->parts[rows->part_count++]=(outline_part){owner,part,id,*title};
    int index=append_outline_row(e,rows,id,row,**title ? *title : outline_part_label(kind));
    *title=NULL;
    return kind==OUTLINE_TABLE_COLUMN ? UID_OK : append_outline_children(e,rows,owner,index,kind,part);
}

static int append_outline_control(uid_editor *e, outline_rows *rows, const uid_node_i *node, int parent) {
    int row=append_outline_row(e,rows,(int)node->id,parent,node->name);
    ++rows->control_count;
    int kind=outline_kind(node->type);
    if (!kind) return append_outline_children(e,rows,node->id,row,kind,0);
    if (kind==OUTLINE_SPLIT_PANE) {
        uid_split_panes panes;
        int result=uidSplitPanesGet(e->document,node->id,&panes,NULL);
        if (result) return result;
        for (int i=0;!result && i<panes.count;++i)
            result=append_outline_part(e,rows,node->id,row,kind,panes.items[i].id,&panes.items[i].title);
        uidSplitPanesClear(&panes);
        return result;
    }
    if (kind==OUTLINE_DOCK_WINDOW) {
        uid_dock_windows windows;
        int result=read_dock_windows(e->document,node->id,&windows);
        if (result) return result;
        for (int i=0;!result && i<windows.count;++i)
            result=append_outline_part(e,rows,node->id,row,kind,windows.items[i].id,&windows.items[i].title);
        uidDockWindowsClear(&windows);
        return result;
    }
    if (kind==OUTLINE_TABLE_COLUMN) {
        uid_table_columns columns;
        int result=read_table_columns(e->document,node->id,&columns);
        if (result) return result;
        for (int i=0;!result && i<columns.count;++i)
            result=append_outline_part(e,rows,node->id,row,kind,columns.items[i].id,&columns.items[i].title);
        uidTableColumnsClear(&columns);
        return result ? result : append_outline_children(e,rows,node->id,row,kind,0);
    }
    uid_sections sections;
    int result=uidSectionsGet(e->document,node->id,kind,&sections);
    if (result) return result;
    for (int i=0;!result && i<sections.count;++i)
        result=append_outline_part(e,rows,node->id,row,kind,sections.items[i].id,&sections.items[i].title);
    uidSectionsClear(&sections);
    return result;
}

static int refresh_outline(uid_editor *e) {
    const uid_node_i *root=uid_node(e->document,uidDocumentRoot(e->document));
    int controls=e->document->count;
    if (!root || controls<1 || controls>UID_MAX_NODES) return UID_INVALID;
    int capacity=0;
    for (int i=0;i<controls;++i) {
        int kind=outline_kind(e->document->nodes[i].type);
        capacity+=kind==OUTLINE_SPLIT_PANE ? UID_MAX_SPLIT_PANES :
                  kind==OUTLINE_DOCK_WINDOW ? UID_MAX_DOCK_WINDOWS :
                  kind==OUTLINE_TABLE_COLUMN ? UID_MAX_TABLE_COLUMNS : uidSectionLimit(kind);
    }
    outline_rows rows={.nodes=calloc((size_t)(controls+capacity),sizeof(*rows.nodes)),
        .parts=capacity ? calloc((size_t)capacity,sizeof(*rows.parts)) : NULL};
    int result=rows.nodes && (!capacity || rows.parts) ? append_outline_control(e,&rows,root,-1) : UID_ERROR;
    if (!result && rows.control_count!=controls) result=UID_INVALID;
    if (!result && xuiTreeViewSetNodes(e->tree,rows.nodes,rows.count)!=XUI_OK) result=UID_ERROR;
    free(rows.nodes);
    for (int i=0;i<rows.part_count;++i) { free(rows.parts[i].title); rows.parts[i].title=NULL; }
    if (result) { free(rows.parts); return result; }
    free(e->outline_parts);
    e->outline_parts=rows.parts;
    e->outline_part_count=rows.part_count;
    int selected=outline_selection(e);
    if (selected==(int)e->selected[0]) e->selected_part=0;
    (void)xuiTreeViewSetSelected(e->tree,selected);
    if (e->reveal_node || e->selected_part) (void)xuiTreeViewEnsureVisible(e->tree,selected);
    return UID_OK;
}

static void report_selection(uid_editor *e) {
    if (e->reported_count != e->selection_count ||
        memcmp(e->reported_selection, e->selected, (size_t)e->selection_count * sizeof(uid_id))) {
        e->reported_count = e->selection_count;
        memcpy(e->reported_selection, e->selected, (size_t)e->selection_count * sizeof(uid_id));
        if (e->host.selection_changed) {
            ++e->context->callbacks;
            e->host.selection_changed(e, e->selected, e->selection_count, e->host.user);
            --e->context->callbacks;
        }
    }
}

static int refresh_local(uid_editor *e,int bounds) {
    uid_id id=e->selected[0];
    int changed=e->reported_count!=1 || e->reported_selection[0]!=id;
    if (bounds) {
        xui_rect_t r=node_rect(e->document,id);
        int result=xuiWidgetSetRect(uidEditorNodeWidget(e,id),(xui_rect_t){
            lround(r.fX*e->zoom),lround(r.fY*e->zoom),lround(r.fW*e->zoom),lround(r.fH*e->zoom)});
        if (result!=XUI_OK) return result;
    }
    if (changed || e->reveal_node) {
        (void)xuiTreeViewSetSelected(e->tree,(int)id);
        if (e->reveal_node) (void)xuiTreeViewEnsureVisible(e->tree,(int)id);
    }
    if (changed || !bounds) return refresh_grid(e);
    if (!e->events) {
        static const char *keys[]={"x","y","width","height"};
        for (int i=0;i<4;++i) {
            int row=xuiPropertyGridFindProperty(e->grid,keys[i]);
            if (row<0) continue;
            uid_value v;
            char value[48];
            grid_property_value(e,id,keys[i],&v);
            value_text(v,value,sizeof(value));
            int result=xuiPropertyGridSetValue(e->grid,row,value);
            if (result!=XUI_OK) return result;
        }
    }
    return UID_OK;
}

int uidEditorUpdate(uid_editor *e) {
    xui_rect_t rect;
    int i, r;
    if (!e)
        return UID_INVALID;
    if (e->tab_order.count && e->tab_order.revision!=uidDocumentRevision(e->document)) finish_tab_order(e,0);
    sync_spacing_guides(e,xuiInputGetModifiers(e->host.xui));
    if (e->picker_node) {
        int captured=e->drag==DRAG_PICKER_NATIVE;
        if (uidDocumentRevision(e->document)!=e->picker_revision || e->zoom!=e->picker_zoom) {
            if (captured) cancel_drag(e);
            else end_picker(e,design_picker(e,e->picker_node));
        } else if (captured &&
                   xuiGetPointerCaptureEx(e->host.xui,e->picker_pointer,e->picker_pointer_type)==e->native_event_target) {
            return UID_OK;
        } else if (captured && !e->picker_released) {
            cancel_drag(e);
        } else {
            if (captured) {
                e->drag=0;
                e->native_event_target=NULL;
            }
            r=finish_picker_edit(e);
            if (r) { e->refresh=1; report(e,r); }
        }
    }
    if (display_gesture_active(e)) {
        if (uidDocumentRevision(e->document)==e->collection_revision && e->zoom==e->display_drag_zoom &&
            xuiGetPointerCaptureEx(e->host.xui,e->collection_pointer,e->collection_pointer_type)==e->overlay)
            return UID_OK;
        cancel_drag(e);
    }
    if (e->drag==DRAG_SCALAR_NATIVE) {
        if (uidDocumentRevision(e->document)!=e->scalar_drag.revision || e->zoom!=e->scalar_drag.zoom) {
            cancel_drag(e);
        } else if (xuiGetPointerCaptureEx(e->host.xui,e->scalar_drag.pointer,e->scalar_drag.pointer_type)==e->native_event_target) {
            return UID_OK;
        } else if (e->scalar_drag.released) {
            r=finish_scalar_native(e);
            if (r) report(e,r);
        } else {
            cancel_drag(e);
        }
    }
    if (e->drag==DRAG_LAYOUT_SPACING) {
        spacing_drag *drag=&e->spacing;
        if (uidDocumentRevision(e->document)==drag->revision && e->zoom==drag->zoom &&
            xuiGetPointerCaptureEx(e->host.xui,drag->pointer_id,drag->pointer_type)==e->overlay)
            return UID_OK;
        cancel_drag(e);
    }
    if (e->drag==DRAG_TABLE_TRACK) {
        if (valid_track_drag(e)) return UID_OK;
        cancel_drag(e);
    }
    if (e->drag==DRAG_LAYOUT_CHILD) {
        layout_child_drag *drag=&e->arranged_child;
        if (uidDocumentRevision(e->document)==drag->revision && e->zoom==drag->zoom &&
            xuiGetPointerCaptureEx(e->host.xui,drag->pointer_id,drag->pointer_type)==e->overlay)
            return UID_OK;
        cancel_drag(e);
    }
    if (e->drag==DRAG_TABLE_NATIVE) {
        xui_widget table=e->native_event_target;
        if (uidDocumentRevision(e->document)!=e->table_drag_revision || e->zoom!=e->table_drag_zoom) {
            cancel_drag(e);
        } else {
            if (xuiGetPointerCaptureEx(e->host.xui,e->table_pointer_id,e->table_pointer_type)==table) return UID_OK;
            if (!e->table_released) {
                cancel_drag(e);
            } else {
                end_table_capture(e);
            }
            if (e->table_released && xuiTableViewGetColumnResizeCount(table)!=e->native_change_count) {
                r=capture_table_width(e,table);
                if (r) { e->refresh=1; report(e,r); }
            }
        }
    }
    if (e->drag==DRAG_DOCK_NATIVE || e->drag==DRAG_SPLIT_NATIVE) {
        int dock=e->drag==DRAG_DOCK_NATIVE;
        xui_widget container=uidEditorNodeWidget(e,e->drag_parent);
        for (xui_widget capture=xuiGetPointerCapture(e->host.xui);capture;capture=xuiWidgetGetParent(capture))
            if (capture==container || capture==e->native_event_target) return UID_OK;
        xui_widget popup=xuiOverlayTop(e->host.xui);
        if (dock && container && popup &&
            (popup==xuiDockPanelGetOptionMenu(container) || popup==xuiDockPanelGetOverflowMenu(container)))
            return UID_OK;
        e->native_event_target=NULL;
        e->drag=0;
        int changes=container ? (dock ? xuiDockPanelGetChangeCount(container) :
                                 xuiSplitLayoutGetChangeCount(container)) : e->native_change_count;
        if (changes!=e->native_change_count) {
            r=dock ? uidDockCaptureLayout(e->document,e->drag_parent,container,e->zoom) :
                capture_split_sizes(e,container);
            if (r) {
                e->refresh=1;
                report(e,r);
            }
        }
    }
    /* The grid draws its row labels with an explicit font. Keep them tied to
       the IDE default when the host does not supply a dedicated font. */
    xui_font font = host_font(e);
    if (xuiPropertyGridGetFont(e->grid) != font && xuiPropertyGridSetFont(e->grid, font) != XUI_OK)
        return report(e, UID_ERROR);
    if (!e->refresh)
        return UID_OK;
    if (xuiPropertyGridIsEditing(e->grid))
        return UID_OK;
    if (can_refresh_locally(e)) {
        int bounds=e->refresh==REFRESH_BOUNDS;
        e->refresh=0;
        e->syncing=1;
        r=refresh_local(e,bounds);
        e->syncing=0;
        if (!r) {
            report_selection(e);
            if (bounds) invalidate_overlay(e);
            else invalidate(e);
            return UID_OK;
        }
        /* Fall back to the full preview if a native update failed. */
    }
    if (e->picker_node) end_picker(e,design_picker(e,e->picker_node));
    xui_widget focus=xuiGetFocusWidget(e->host.xui);
    e->refresh_focus=focus==e->overlay || focus==e->context_menu || focus==e->context_events ? focus : NULL;
    e->refresh = 0;
    for (i = e->selection_count - 1; i >= 0; --i)
        if (!uid_node(e->document, e->selected[i]))
            memmove(&e->selected[i], &e->selected[i + 1],
                    (size_t)(--e->selection_count - i) * sizeof(uid_id));
    if (!e->selection_count)
        e->selected[e->selection_count++] = uidDocumentRoot(e->document);
    e->stacking_count = 0;
    clear_dock_previews(e);
    clear_drop_tracks(e);
    clear_track_guides(e);
    remember_inventory_scroll(e);
    uid_scene_destroy(e->scene);
    e->scene = NULL;
    int mode=UID_SCENE_DESIGN | e->scene_options;
    r = uid_scene_create(e->context, e->document, e->host.xui, e->canvas, font, &e->runtime,
                         mode, e->zoom, &e->scene);
    if (r)
        return report(e, r);
    /* Keep the pointer target attached while refreshing its preview. Moving
       the overlay cancels capture and breaks double-clicks across frames. */
    r = xuiWidgetRemoveFromParent(e->scene->root);
    if (r == XUI_OK)
        r = xuiWidgetInsertBefore(e->canvas, e->scene->root, e->overlay);
    if (r == XUI_OK && e->scroll)
        r = setup_canvas_scroll(e);
    if (r == XUI_OK)
        r = prepare_preview_stacking(e);
    if (r != XUI_OK)
        return report(e, UID_ERROR);
    reveal_selection_path(e);
    for (i=0;i<e->drop_preview_count;++i) {
        const section_drop_preview *preview=&e->drop_previews[i];
        r=apply_section_drop_preview(uidEditorNodeWidget(e,preview->owner),preview);
        if (r) {
            cancel_drag(e);
            return report(e,r);
        }
    }
    rect = xuiWidgetGetContentRect(e->canvas);
    canvas_layout(e->canvas,rect,e);
    r=uid_scene_open_pickers(e->scene);
    if (r) return report(e,r);
    e->syncing = 1;
    r=refresh_outline(e);
    if (r) {
        e->syncing = 0;
        return report(e, r);
    }
    refresh_grid(e);
    e->table_reveal=selected_part_kind(e)==OUTLINE_TABLE_COLUMN && e->table_reveal!=TABLE_REVEAL_HOLD_SCROLL ?
        TABLE_REVEAL_PENDING : TABLE_REVEAL_NONE;
    e->syncing = 0;
    report_selection(e);
    invalidate(e);
    return UID_OK;
}
static int cache_widget(uid_editor *e, xui_widget *out, xui_widget_cache_render_proc render) {
    xui_cache_policy_t p = {0};
    int r = xuiWidgetCreate(e->host.xui, out);
    if (r)
        return r;
    p.iSize = sizeof(p);
    p.iPolicy = XUI_CACHE_POLICY_SELF;
    p.iFlags = XUI_CACHE_CLEAR_ON_UPDATE;
    r = xuiWidgetSetCachePolicy(*out, &p);
    if (r) {
        xuiWidgetDestroy(*out);
        *out = NULL;
        return r;
    }
    if (render)
        xuiWidgetSetCacheRenderCallback(*out, render, e);
    return UID_OK;
}
int uidEditorCreate(uid_context *c, uid_document *doc, const uid_editor_desc *desc,
                    uid_editor **out) {
    uid_editor *e;
    xui_tree_view_desc_t tree = {0};
    xui_property_grid_desc_t grid = {0};
    xui_label_desc_t label = {0};
    int i, r;
    const uid_control_desc *control;
    if (!c || !doc || doc->context != c || doc->snapshot || doc->views || !desc ||
        desc->size != sizeof(*desc) || desc->version != UID_API_VERSION || !desc->xui ||
        !desc->parent || !out)
        return UID_INVALID;
    *out = NULL;
    if (c->callbacks)
        return UID_BUSY;
    e = calloc(1, sizeof(*e));
    if (!e)
        return UID_ERROR;
    e->context = c;
    e->document = doc;
    e->host = *desc;
    e->clipboard = &e->local_clipboard;
    e->zoom = 1;
    e->tree_node_hint = -1;
    e->msgbox_hint=UID_MSGBOX_HIT_NONE;
    e->snap = 1;
    e->next_outline_id=INT32_MAX;
    e->selected[0] = uidDocumentRoot(doc);
    e->selection_count = 1;
    e->runtime = (uid_runtime_host){.size=sizeof(e->runtime),.user=desc->user,.font=desc->resolve_font,
                                    .asset_path=desc->asset_path};
    xuiGetProxy(desc->xui, &e->proxy);
    r = xuiWidgetCreate(desc->xui, &e->root);
    if (r)
        goto fail;
    r = xuiWidgetAddChild(desc->parent, e->root);
    if (r)
        goto fail;
    xuiWidgetSetLayoutType(e->root, XUI_LAYOUT_MANUAL);
    xuiWidgetSetLayoutChildrenCallback(e->root, root_layout, e);
    xui_widget canvas_parent = e->root;
    if (desc->separate_panels) {
        xui_scroll_view_desc_t scroll = {.iSize=sizeof(scroll),.iPolicyX=XUI_SCROLLBAR_POLICY_AUTO,
            .iPolicyY=XUI_SCROLLBAR_POLICY_AUTO,.iWheelAxis=XUI_WHEEL_AXIS_VERTICAL,.fWheelStep=48};
        r = xuiScrollViewCreate(desc->xui, &e->scroll, &scroll);
        if (!r) r = xuiWidgetAddChild(e->root, e->scroll);
        if (r) goto fail;
        canvas_parent = xuiScrollViewGetContentWidget(e->scroll);
        r = xuiWidgetSetLayoutType(canvas_parent, XUI_LAYOUT_MANUAL);
        if (!r) r = xuiWidgetSetLayoutChildrenCallback(canvas_parent, fill_children, NULL);
        scroll.iPolicyX = XUI_SCROLLBAR_POLICY_HIDDEN;
        if (!r) r = xuiScrollViewCreate(desc->xui, &e->toolbox, &scroll);
        if (!r) e->palette = xuiScrollViewGetContentWidget(e->toolbox);
        if (!r) r = xuiWidgetCreate(desc->xui, &e->inspector);
        if (!r) r = xuiWidgetSetLayoutType(e->palette, XUI_LAYOUT_MANUAL);
        if (!r) r = xuiWidgetSetLayoutType(e->inspector, XUI_LAYOUT_MANUAL);
        if (!r) r = xuiWidgetSetLayoutChildrenCallback(e->palette, panel_layout, e);
        if (!r) r = xuiWidgetSetEventInterest(e->palette, XUI_EVENT_MASK_KEYBOARD, 1);
        if (!r) r = xuiWidgetSetEventHandler(e->palette, XUI_EVENT_KEY_DOWN, toolbox_key, e);
        if (!r) r = xuiWidgetSetLayoutChildrenCallback(e->inspector, panel_layout, e);
        if (r) goto fail;
    }
    r = cache_widget(e, &e->canvas, canvas_paint);
    if (r)
        goto fail;
    xuiWidgetAddChild(canvas_parent, e->canvas);
    xuiWidgetSetLayoutChildrenCallback(e->canvas, canvas_layout, e);
    r=xuiWidgetSetEventInterest(e->canvas,XUI_EVENT_MASK_POINTER | XUI_EVENT_MASK_KEYBOARD | XUI_EVENT_MASK_CAPTURE,1);
    if (r==XUI_OK) r=xuiWidgetSetEventHandler(e->canvas,XUI_EVENT_POINTER_UP,native_pointer_up,e);
    if (r==XUI_OK) r=xuiWidgetSetEventHandler(e->canvas,XUI_EVENT_KEY_DOWN,scalar_canvas_input,e);
    if (r==XUI_OK) r=xuiWidgetSetEventHandler(e->canvas,XUI_EVENT_POINTER_WHEEL,scalar_canvas_input,e);
    if (r!=XUI_OK) goto fail;
    r = cache_widget(e, &e->overlay, overlay_paint);
    if (r)
        goto fail;
    xuiWidgetAddChild(e->canvas, e->overlay);
    xuiWidgetSetFocusable(e->overlay, 1);
    xuiWidgetSetTabStop(e->overlay, 1);
    xuiWidgetSetEventCallback(e->overlay, canvas_event, e);
    xuiWidgetSetCursorQueryCallback(e->overlay,canvas_cursor,e);
    xuiWidgetSetEventInterest(
        e->overlay, XUI_EVENT_MASK_POINTER | XUI_EVENT_MASK_KEYBOARD | XUI_EVENT_MASK_CAPTURE, 1);
    tree.iSize = sizeof(tree);
    tree.pFont = desc->font;
    tree.fItemHeight = 30;
    tree.fIndent = 14;
    tree.fPadding = 5;
    tree.fBorderWidth = 1;
    tree.iScrollbarMode = XUI_SCROLLBAR_MODE_FULL;
    tree.iBackgroundColor = 0xF8FAFDFFu;
    tree.iBorderColor = 0xC4D0DFFFu;
    tree.iSelectedColor = 0x1F65AFFFu;
    tree.iTextColor = 0x233246FFu;
    r = xuiTreeViewCreate(desc->xui, &e->tree, &tree);
    if (r)
        goto fail;
    if (!desc->separate_panels) xuiWidgetAddChild(e->root, e->tree);
    xuiTreeViewSetSelect(e->tree, tree_select, e);
    grid.iSize = sizeof(grid);
    grid.pFont = host_font(e);
    grid.fNameWidth = 118;
    grid.fRowHeight = 30;
    grid.fCategoryHeight = 30;
    grid.iDescriptionMode = XUI_PROPERTY_GRID_DESCRIPTION_BOTH;
    grid.fDescriptionPanelHeight = 94;
    grid.iEditMode = XUI_TABLE_GRID_EDIT_QUICK;
    grid.iScrollbarMode = XUI_SCROLLBAR_MODE_FULL;
    r = xuiPropertyGridCreate(desc->xui, &e->grid, &grid);
    if (r)
        goto fail;
    xuiWidgetAddChild(desc->separate_panels ? e->inspector : e->root, e->grid);
    xuiPropertyGridSetValidate(e->grid, grid_validate, e);
    xuiPropertyGridSetChange(e->grid, grid_change, e);
    xuiPropertyGridSetSelect(e->grid, grid_select, e);
    label.iSize = sizeof(label);
    label.pFont = desc->font;
    label.sText = "Selection";
    label.iTextColor = 0x233246FFu;
    r = xuiLabelCreate(desc->xui, &e->heading, &label);
    if (r)
        goto fail;
    xuiWidgetAddChild(desc->separate_panels ? e->inspector : e->root, e->heading);
#define BUTTON(LABEL, CMD, TYPE)                                                                   \
    if ((r = make_button(e, LABEL, CMD, TYPE, action)))                                            \
    goto fail
    if (!desc->separate_panels) {
        BUTTON("Undo", ACT_UNDO, NULL);
        BUTTON("Redo", ACT_REDO, NULL);
        BUTTON("Align left", ACT_LEFT, NULL);
        BUTTON("Align top", ACT_TOP, NULL);
        BUTTON("Zoom +", ACT_ZOOM_IN, NULL);
        BUTTON("Zoom -", ACT_ZOOM_OUT, NULL);
        BUTTON("Snap: on", ACT_SNAP, NULL);
    }
    BUTTON(desc->separate_panels ? "属性" : "Properties", ACT_PROPERTIES, NULL);
    BUTTON(desc->separate_panels ? "事件" : "Events", ACT_EVENTS, NULL);
    BUTTON(desc->separate_panels ? "重置" : "Reset", ACT_RESET, NULL);
    if (desc->separate_panels && (desc->edit_property || desc->ensure_handler)) {
        BUTTON("编辑全文", ACT_EDIT_TEXT, NULL);
        (void)xuiWidgetSetEnabled(e->edit_text, 0);
    }
    if (e->palette) e->tool_icons = toolbox_icons(&e->proxy);
    BUTTON(desc->separate_panels ? "选择" : "Pointer / select", ACT_POINTER, NULL);
    for (i = 0; i < uidControlCount(c); ++i) {
        control = uidControlAt(c, i);
        if (!(control->flags & UID_ROOT)) {
            BUTTON(control->name, ACT_TOOL, control->id);
            ++e->tool_count;
        }
    }
#undef BUTTON
    if (e->toolbox) {
        r = xuiScrollViewSetContentSize(e->toolbox, 0, (e->tool_count + 1) * TOOL_STEP + 8);
        if (r) goto fail;
    }
    r = uidSubscribe(c, on_notice, e, &e->subscription);
    if (r)
        goto fail;
    ++c->views;
    ++doc->views;
    e->refresh = 1;
    *out = e;
    return UID_OK;
fail:
    uidUnsubscribe(c, e->subscription);
    if (e->toolbox) xuiWidgetDestroy(e->toolbox);
    if (e->tool_icons) e->proxy.surfaceDestroy(&e->proxy, e->tool_icons);
    if (e->inspector) xuiWidgetDestroy(e->inspector);
    if (desc->separate_panels && e->tree) xuiWidgetDestroy(e->tree);
    if (e->root)
        xuiWidgetDestroy(e->root);
    free(e);
    return r;
}
void uidEditorDestroy(uid_editor *e) {
    if (!e)
        return;
    if (e->drag==DRAG_SCALAR_NATIVE) end_scalar_capture(e);
    if (e->drag==DRAG_CHART_POINT) cancel_drag(e);
    if (e->drag==DRAG_TABLE_TRACK) (void)finish_track_drag(e,0);
    if (e->drag==DRAG_LAYOUT_CHILD) end_layout_child(e);
    if (e->drag == 1)
        uidCancel(e->document);
    uidUnsubscribe(e->context, e->subscription);
    clear_drop_tracks(e);
    clear_track_guides(e);
    e->stacking_count = 0;
    clear_dock_previews(e);
    uid_scene_destroy(e->scene);
    if (e->context_menu) xuiWidgetDestroy(e->context_menu);
    if (e->context_events) xuiWidgetDestroy(e->context_events);
    free(e->menu_message_id);
    uidClipboardDestroy(e->local_clipboard);
    if (e->toolbox) xuiWidgetDestroy(e->toolbox);
    if (e->tool_icons) e->proxy.surfaceDestroy(&e->proxy, e->tool_icons);
    if (e->inspector) xuiWidgetDestroy(e->inspector);
    if (e->host.separate_panels && e->tree) xuiWidgetDestroy(e->tree);
    if (e->root)
        xuiWidgetDestroy(e->root);
    --e->document->views;
    --e->context->views;
    free(e->outline_parts);
    free(e);
}
xui_widget uidEditorRoot(const uid_editor *e) {
    return e ? e->root : NULL;
}
xui_widget uidEditorCanvas(const uid_editor *e) {
    return e ? e->overlay : NULL;
}
xui_widget uidEditorPropertyGrid(const uid_editor *e) {
    return e ? e->grid : NULL;
}
xui_widget uidEditorTree(const uid_editor *e) {
    return e ? e->tree : NULL;
}
xui_widget uidEditorToolbox(const uid_editor *e) { return e ? e->toolbox : NULL; }
xui_widget uidEditorInspector(const uid_editor *e) { return e ? e->inspector : NULL; }
xui_widget uidEditorScrollView(const uid_editor *e) { return e ? e->scroll : NULL; }
xui_widget uidEditorNodeWidget(const uid_editor *e, uid_id id) {
    return e ? uidPreviewNodeWidget(e->scene, id) : NULL;
}

int uidEditorCreateBranchPreview(const uid_editor *e, uid_id id, xui_widget parent, uid_preview **out)
{
    if (!out) return UID_INVALID;
    *out=NULL;
    if (!e || !parent || !uid_node(e->document,id) || id==uidDocumentRoot(e->document)) return UID_INVALID;
    char *json=NULL;
    uid_document *branch=NULL;
    uid_snapshot *snapshot=NULL;
    int result=uid_copy_forest(e->document,&id,1,&json);
    if (!result) result=uidDocumentLoad(e->context,json,strlen(json),&branch);
    if (!result) result=uidSnapshotCreate(branch,&snapshot);
    if (!result) result=uid_scene_create(e->context,&snapshot->data,e->host.xui,parent,e->host.font,&e->runtime,
                                        UID_SCENE_DESIGN,1,out);
    free(json);
    if (branch) uidDocumentDestroy(branch);
    if (result) {
        if (snapshot) uidSnapshotDestroy(snapshot);
        return result;
    }
    (*out)->snapshot=snapshot;
    ++e->context->views;
    return UID_OK;
}

xui_widget uidEditorNodeCacheWidget(const uid_editor *e,uid_id id)
{
    return e ? uid_scene_common_widget(e->scene,id) : NULL;
}
