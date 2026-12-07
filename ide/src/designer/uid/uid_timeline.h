#ifndef UID_TIMELINE_H
#define UID_TIMELINE_H

#include "uidesign.h"
#include "xui.h"

enum { UID_TIMELINE_LAYERS, UID_TIMELINE_FRAMES, UID_TIMELINE_SPANS, UID_TIMELINE_SELECTION,
       UID_TIMELINE_MENUS, UID_TIMELINE_PART_COUNT };
#define UID_TIMELINE_LAYER_ROWS \
    "[{\"id\":1,\"name\":\"Layer 1\",\"height\":24,\"color\":1251009279}," \
    "{\"id\":2,\"name\":\"Layer 2\",\"height\":24,\"color\":3595065087}]"
#define UID_TIMELINE_FRAME_ROWS \
    "[{\"layer\":1,\"frame\":0,\"type\":2},{\"layer\":1,\"frame\":24,\"type\":2},{\"layer\":2,\"frame\":12,\"type\":2}]"
#define UID_TIMELINE_SPAN_ROWS \
    "[{\"layer\":1,\"start\":4,\"end\":22,\"type\":1,\"label\":\"Move\",\"color\":830396159}," \
    "{\"layer\":2,\"start\":12,\"end\":38,\"type\":3,\"label\":\"Event\",\"color\":3595065087}]"
#define UID_TIMELINE_SELECTION_ROWS "[{\"layer\":1,\"start\":24},{\"layer\":2,\"start\":12}]"

#define UID_TIMELINE_NUMBERS(F) \
    F("data.frameCount","总帧数","数据",120,1,INT32_MAX) \
    F("data.currentFrame","初始播放头（从 0 开始）","数据",24,0,INT32_MAX) \
    F("value.frameRate","帧率","数据",24,0,XUI_LAYOUT_UNBOUNDED) \
    F("value.offsetX","初始水平偏移","视口",0,0,XUI_LAYOUT_UNBOUNDED) \
    F("value.offsetY","初始垂直偏移","视口",0,0,XUI_LAYOUT_UNBOUNDED) \
    F("metrics.layerHeaderWidth","图层栏宽度","尺寸",110,0,XUI_LAYOUT_UNBOUNDED) \
    F("metrics.frameWidth","帧宽度","尺寸",16,0,XUI_LAYOUT_UNBOUNDED) \
    F("metrics.minFrameWidth","最小帧宽度","尺寸",8,0,XUI_LAYOUT_UNBOUNDED) \
    F("metrics.maxFrameWidth","最大帧宽度","尺寸",64,0,XUI_LAYOUT_UNBOUNDED) \
    F("metrics.rowHeight","默认图层行高","尺寸",24,0,XUI_LAYOUT_UNBOUNDED) \
    F("metrics.rulerHeight","标尺高度","尺寸",24,0,XUI_LAYOUT_UNBOUNDED)

#define UID_TIMELINE_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景","timelineview.background.color",0xFFFFFFFFu) \
    F(iCornerColor,"appearance.cornerColor","左上角","timelineview.corner.color",0xEEF5FCFFu) \
    F(iRulerColor,"appearance.rulerColor","标尺","timelineview.ruler.color",0xEAF1F8FFu) \
    F(iLayerColor,"appearance.layerColor","图层行","timelineview.layer.color",0xF7FAFEFFu) \
    F(iLayerAltColor,"appearance.layerAltColor","交替图层行","timelineview.layer.alt_color",0xF1F6FCFFu) \
    F(iGridColor,"appearance.gridColor","网格","timelineview.grid.color",0xD0DBE8FFu) \
    F(iGridStrongColor,"appearance.gridStrongColor","主网格线","timelineview.grid.strong_color",0xB4C4D8FFu) \
    F(iTextColor,"appearance.textColor","文字","timelineview.text.color",0x233246FFu) \
    F(iMutedTextColor,"appearance.mutedTextColor","次要文字","timelineview.text.muted_color",0x6B7F95FFu) \
    F(iSelectedColor,"appearance.selectedColor","选区","timelineview.selection.color",0xD9EAFEFFu) \
    F(iHoverColor,"appearance.hoverColor","悬停","timelineview.hover.color",0xEAF3FFFFu) \
    F(iCurrentColor,"appearance.currentColor","播放头","timelineview.current.color",0xD64856FFu) \
    F(iFrameColor,"appearance.frameColor","帧背景","timelineview.frame.color",0xFFFFFFFFu) \
    F(iKeyFrameColor,"appearance.keyFrameColor","关键帧","timelineview.frame.key_color",0x317ED6FFu) \
    F(iBlankKeyFrameColor,"appearance.blankKeyFrameColor","空白关键帧","timelineview.frame.blank_key_color",0xFFFFFFFFu) \
    F(iSpanColor,"appearance.spanColor","区段","timelineview.span.color",0x317ED6B4u) \
    F(iSpanTextColor,"appearance.spanTextColor","区段文字","timelineview.span.text_color",0xFFFFFFFFu) \
    F(iIconColor,"appearance.iconColor","图标","timelineview.icon.color",0x52657AFFu) \
    F(iHiddenIconColor,"appearance.hiddenIconColor","隐藏图标","timelineview.icon.hidden_color",0x8C9AAFFFu) \
    F(iLockedIconColor,"appearance.lockedIconColor","锁定图标","timelineview.icon.locked_color",0xD64856FFu) \
    F(iBorderColor,"appearance.borderColor","边框","timelineview.border.color",0x9EB6D1FFu) \
    F(iFocusColor,"appearance.focusColor","焦点","timelineview.focus.color",0x5B9BE8FFu) \
    F(iDisabledColor,"appearance.disabledColor","禁用","timelineview.disabled.color",0x8C9AAFFFu) \
    F(iTrackColor,"appearance.trackColor","滚动轨道","timelineview.scrollbar.track_color",0xE4EBF3FFu) \
    F(iThumbColor,"appearance.thumbColor","滚动滑块","timelineview.scrollbar.thumb_color",0xAAB8C8FFu) \
    F(iScrollbarHoverColor,"appearance.scrollbarHoverColor","悬停滚动条","timelineview.scrollbar.hover_color",0x8EA6C0FFu) \
    F(iScrollbarActiveColor,"appearance.scrollbarActiveColor","按下滚动条","timelineview.scrollbar.active_color",0x6F89A6FFu) \
    F(iScrollbarFocusColor,"appearance.scrollbarFocusColor","滚动条焦点","timelineview.scrollbar.focus_color",0x5B9BE8FFu) \
    F(iScrollbarDisabledColor,"appearance.scrollbarDisabledColor","禁用滚动条","timelineview.scrollbar.disabled_color",0xCED7E2FFu)

#define UID_TIMELINE_MENU_COMMANDS(F) \
    F(XUI_TIMELINE_MENU_LAYER_RENAME,"rename","重命名图层") \
    F(XUI_TIMELINE_MENU_LAYER_SHOW_HIDE,"visible","显示或隐藏图层") \
    F(XUI_TIMELINE_MENU_LAYER_LOCK_UNLOCK,"locked","锁定或解锁图层") \
    F(XUI_TIMELINE_MENU_LAYER_ADD,"addLayer","添加图层") \
    F(XUI_TIMELINE_MENU_LAYER_DELETE,"deleteLayer","删除图层") \
    F(XUI_TIMELINE_MENU_LAYER_MOVE_UP,"moveUp","上移图层") \
    F(XUI_TIMELINE_MENU_LAYER_MOVE_DOWN,"moveDown","下移图层") \
    F(XUI_TIMELINE_MENU_FRAME_INSERT,"insertFrame","插入普通帧") \
    F(XUI_TIMELINE_MENU_FRAME_KEY,"insertKeyframe","插入关键帧") \
    F(XUI_TIMELINE_MENU_FRAME_BLANK_KEY,"insertBlankKeyframe","插入空白关键帧") \
    F(XUI_TIMELINE_MENU_FRAME_CLEAR,"clearKeyframe","清除关键帧") \
    F(XUI_TIMELINE_MENU_SPAN_CREATE,"createSpan","创建区段") \
    F(XUI_TIMELINE_MENU_SPAN_CREATE_FROM_SELECTION,"createSpanFromSelection","从选区创建区段") \
    F(XUI_TIMELINE_MENU_SPAN_CLEAR,"clearSpan","清除区段")

#define UID_TIMELINE_MENU_COUNT 14
typedef struct uid_timeline_row {
    int id,layer,end_layer,start,end,type;
    int visible,locked,selected,has_color;
    float height;
    uint32_t color;
    char text[512];
    char custom[XUI_TIMELINE_TYPE_CAPACITY];
} uid_timeline_row;

typedef struct uid_timeline_rows {
    uid_timeline_row *items;
    int count,capacity;
} uid_timeline_rows;

typedef struct uid_timeline_data {
    uid_timeline_rows parts[UID_TIMELINE_PART_COUNT];
} uid_timeline_data;

typedef struct uid_timeline_target {
    int layer,frame,span; /* Native layer and frame, authored span row. */
} uid_timeline_target;

typedef struct uid_timeline_layout {
    int frame_count,current,scrollbar,visibility,lock;
    float rate,header,frame,min_frame,max_frame,row,ruler,offset_x,offset_y,zoom;
    xui_timeline_view_colors_t colors;
} uid_timeline_layout;

typedef struct uid_timeline_menu { int command; const char *key,*name; } uid_timeline_menu;

extern const char *const uidTimelineKeys[UID_TIMELINE_PART_COUNT];
extern const uid_timeline_menu uidTimelineMenu[UID_TIMELINE_MENU_COUNT];
int uidTimelinePartLimit(int part);
uid_timeline_row uidTimelineDefaultRow(int part);
int uidTimelineRowAppend(uid_timeline_rows *rows,int part,uid_timeline_row row);
void uidTimelineRowsClear(uid_timeline_rows *rows);
void uidTimelineDataClear(uid_timeline_data *data);
int uidTimelineRead(const char *json,int part,uid_timeline_rows *rows);
int uidTimelineWrite(const uid_timeline_rows *rows,int part,char **out);
int uidTimelineReadData(const uid_document *doc,uid_id id,uid_timeline_data *data);
int uidTimelineLayerIndex(const uid_timeline_data *data,int layer_id);
int uidTimelineTargetAt(xui_widget widget,float localX,float localY,uid_timeline_target *target);
int uidTimelineTargetRow(const uid_timeline_data *data,int part,const uid_timeline_target *target);
uid_timeline_layout uidTimelineLayout(const uid_document *doc,uid_id id,float zoom);
float uidTimelineLayerHeight(const uid_timeline_row *row,const uid_timeline_layout *layout);
int uidTimelineCreate(xui_context context,xui_font font,xui_widget *out);
int uidTimelineApply(xui_widget widget,const uid_timeline_data *data,const uid_timeline_layout *layout,int strict_selection);
int uidTimelineStoreParts(uid_document *doc,uid_id id,const uid_timeline_data *data,unsigned mask);

#endif
