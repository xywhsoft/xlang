#ifndef UID_LAYOUT_H
#define UID_LAYOUT_H
#include "uidesign.h"
#include <xui.h>
#include <limits.h>

#define UID_LAYOUT_TRACK_LIMIT 1024
enum { UID_LAYOUT_PLACE = 1, UID_LAYOUT_CONTENT = 2 };
enum { UID_LAYOUT_INTEGER, UID_LAYOUT_FACTOR, UID_LAYOUT_PIXEL, UID_LAYOUT_MAXIMUM, UID_LAYOUT_MARGIN, UID_LAYOUT_PADDING };

#define UID_LAYOUT_FIELDS(F) \
    F(CONTENT,INTEGER,iLayoutType,"layout.type","布局方式",0,0,XUI_LAYOUT_MANUAL_FILL,layoutTypes) \
    F(PLACE,INTEGER,iWidthMode,"layout.widthMode","宽度模式",0,0,2,sizeModes) \
    F(PLACE,INTEGER,iHeightMode,"layout.heightMode","高度模式",0,0,2,sizeModes) \
    F(PLACE,INTEGER,iFlowMode,"layout.flowMode","流式参与方式",0,0,4,flowModes) \
    F(PLACE,INTEGER,iDock,"layout.dock","停靠方向",0,0,5,dockModes) \
    F(PLACE,INTEGER,iOverflow,"layout.overflow","内容溢出",0,0,3,overflowModes) \
    F(PLACE,INTEGER,iAlignX,"layout.alignX","水平对齐",0,0,3,alignModes) \
    F(PLACE,INTEGER,iAlignY,"layout.alignY","垂直对齐",0,0,3,alignModes) \
    F(PLACE,FACTOR,fGrow,"layout.flexGrow","扩展权重",0,0,262144,NULL) \
    F(PLACE,FACTOR,fShrink,"layout.flexShrink","收缩权重",1,0,262144,NULL) \
    F(CONTENT,PIXEL,fGap,"layout.gap","子控件间距",0,0,262144,NULL) \
    F(CONTENT,INTEGER,iGridColumnCount,"layout.gridColumns","网格列数",1,1,UID_LAYOUT_TRACK_LIMIT,NULL) \
    F(CONTENT,PIXEL,fGridItemWidth,"layout.gridItemWidth","网格项宽度",0,0,262144,NULL) \
    F(CONTENT,PIXEL,fGridItemHeight,"layout.gridItemHeight","网格项高度",0,0,262144,NULL) \
    F(PLACE,INTEGER,iLayer,"layout.layer","绘制层",0,0,6,layers) \
    F(PLACE,INTEGER,iZIndex,"layout.zIndex","层内顺序",0,INT_MIN,INT_MAX,NULL) \
    F(PLACE,PIXEL,fPreferredWidth,"layout.preferredWidth","首选宽度",0,0,262144,NULL) \
    F(PLACE,PIXEL,fMinWidth,"layout.minWidth","最小宽度",0,0,262144,NULL) \
    F(PLACE,MAXIMUM,fMaxWidth,"layout.maxWidth","最大宽度（0 为不限制）",0,0,262144,NULL) \
    F(PLACE,PIXEL,fPreferredHeight,"layout.preferredHeight","首选高度",0,0,262144,NULL) \
    F(PLACE,PIXEL,fMinHeight,"layout.minHeight","最小高度",0,0,262144,NULL) \
    F(PLACE,MAXIMUM,fMaxHeight,"layout.maxHeight","最大高度（0 为不限制）",0,0,262144,NULL) \
    F(PLACE,MARGIN,fLeft,"layout.marginLeft","左外边距",0,0,262144,NULL) \
    F(PLACE,MARGIN,fTop,"layout.marginTop","上外边距",0,0,262144,NULL) \
    F(PLACE,MARGIN,fRight,"layout.marginRight","右外边距",0,0,262144,NULL) \
    F(PLACE,MARGIN,fBottom,"layout.marginBottom","下外边距",0,0,262144,NULL) \
    F(CONTENT,PADDING,fLeft,"layout.paddingLeft","左内边距",0,0,262144,NULL) \
    F(CONTENT,PADDING,fTop,"layout.paddingTop","上内边距",0,0,262144,NULL) \
    F(CONTENT,PADDING,fRight,"layout.paddingRight","右内边距",0,0,262144,NULL) \
    F(CONTENT,PADDING,fBottom,"layout.paddingBottom","下内边距",0,0,262144,NULL) \
    F(PLACE,INTEGER,iTableRow,"layout.tableCellRow","单元格行（从 0 开始）",0,0,UID_LAYOUT_TRACK_LIMIT-1,NULL) \
    F(PLACE,INTEGER,iTableRowSpan,"layout.tableCellRowSpan","跨行数",1,1,UID_LAYOUT_TRACK_LIMIT,NULL) \
    F(PLACE,INTEGER,iTableColumn,"layout.tableCellColumn","单元格列（从 0 开始）",0,0,UID_LAYOUT_TRACK_LIMIT-1,NULL) \
    F(PLACE,INTEGER,iTableColumnSpan,"layout.tableCellColumnSpan","跨列数",1,1,UID_LAYOUT_TRACK_LIMIT,NULL)

enum {
#define FIELD(PART,KIND,MEMBER,KEY,NAME,DEFAULT,MIN,MAX,CHOICES) UID_LAYOUT_FIELD_##KIND##_##MEMBER,
    UID_LAYOUT_FIELDS(FIELD)
#undef FIELD
    UID_LAYOUT_FIELD_COUNT
};

typedef struct uid_layout_track {
    int index, mode;
    double value, minimum, maximum, weight;
} uid_layout_track;

typedef struct uid_layout_axis {
    int count;
    uid_layout_track *items;
} uid_layout_axis;
typedef struct uid_layout_cell_move {
    uid_id child;
    int index, span;
} uid_layout_cell_move;

typedef struct uid_layout_settings {
    uint64_t active;
    double values[UID_LAYOUT_FIELD_COUNT];
    int place, content, host_overflow, table, rows, columns;
    uid_layout_axis axes[2];
} uid_layout_settings;

typedef struct uid_layout_slot_choice {
    int id;
    char label[128];
} uid_layout_slot_choice;

typedef struct uid_slot_move {
    int from, to;
} uid_slot_move;

int uidApplyContainerSlots(uid_document *, uid_id, const uid_change *, int count,
                           const uid_slot_move *, int move_count);

const uid_property_desc *uidLayoutProperties(int *count);
int uidLayoutIsProperty(const char *key);
int uidLayoutIsSlot(const char *key);
int uidLayoutSlotIndex(const uid_document *, uid_id, const char *key, int *index);
int uidLayoutMoveSlot(uid_document *, uid_id, const char *key, int index);
int uidLayoutValidateSlot(const uid_document *, uid_id, const char *key, int index);
int uidLayoutSlotChoices(const uid_document *, uid_id, const char *key,
                         uid_layout_slot_choice choices[UID_MAX_DOCK_WINDOWS], int *selected_id);
int uidLayoutSlotIndexForId(const uid_document *, uid_id, const char *key, int id);
int uidLayoutHas(const uid_document *, uid_id, const char *key);
int uidLayoutVisible(const uid_document *, uid_id, const char *key);
int uidLayoutCanHost(const char *type);
int uidLayoutCanPlace(const char *type);
int uidLayoutTracksRead(const char *json, uid_layout_axis *);
int uidLayoutTracksWrite(const uid_layout_axis *, char **json);
void uidLayoutTracksClear(uid_layout_axis *);
uid_layout_track uidLayoutTrackDefault(int index);
int uidLayoutAxis(const char *key);
int uidLayoutGetAxis(const uid_document *,uid_id,int column,int *count,uid_layout_axis *);
int uidLayoutGetLegacyTrack(const uid_document *,uid_id,int column,uid_layout_track *);
/* A null configuration keeps the existing track collection. */
int uidLayoutSetAxis(uid_document *,uid_id,int column,int count,const char *json,int resetLegacy);
int uidLayoutSetAxisWithChildren(uid_document *,uid_id,int column,int count,const char *json,int resetLegacy,
                                 const uid_layout_cell_move *,int move_count);
int uidLayoutLoad(const uid_document *, uid_id, uid_layout_settings *);
void uidLayoutClear(uid_layout_settings *);
int uidLayoutApply(xui_widget, const uid_layout_settings *, float zoom, int part);
#endif
