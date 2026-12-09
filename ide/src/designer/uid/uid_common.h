#ifndef UID_COMMON_H
#define UID_COMMON_H
#include "uidesign.h"
#include <xui.h>

/* Keep the full collection saved by the standalone UIDesign inspector. */
#define UID_COMMON_ROW_LIMIT 128
enum { UID_COMMON_CLASSES, UID_COMMON_STYLES, UID_COMMON_CACHE };

#define UID_COMMON_INPUT(F) \
    F("common.hitTestVisible","参与命中测试",UID_BOOL,1,0,1,HitTestVisible,1,0) \
    F("common.focusable","允许获得焦点",UID_BOOL,0,0,1,Focusable,1,1) \
    F("common.tabStop","允许 Tab 导航",UID_BOOL,0,0,1,TabStop,0,1) \
    F("common.tabIndex","Tab 顺序",UID_NUMBER,0,0,INT_MAX,TabIndex,1,1) \
    F("common.focusScope","独立焦点范围",UID_BOOL,0,0,1,FocusScope,0,0) \
    F("common.dragEnabled","允许接收拖动事件",UID_BOOL,0,0,1,DragEnabled,0,0)

#define UID_CACHE_FIELDS(F) \
    F("cache.policy",iPolicy,int,c_int,uidNumber) \
    F("cache.clearColor",iClearColor,uint32_t,c_uint,uidColor) \
    F("cache.tileWidth",iTileWidth,int,c_int,uidNumber) \
    F("cache.tileHeight",iTileHeight,int,c_int,uidNumber) \
    F("cache.maxBytes",iMaxBytes,size_t,c_size,uidNumber)

#define UID_CACHE_FLAGS(F) \
    F("cache.updateAllStates",XUI_CACHE_UPDATE_ALL_STATES) \
    F("cache.clearOnUpdate",XUI_CACHE_CLEAR_ON_UPDATE) \
    F("cache.pinned",XUI_CACHE_PINNED)

typedef struct uid_common_row {
    char *name, *text;
    int type, index;
    double number;
    uint32_t flags;
} uid_common_row;
typedef struct uid_common_rows {
    uid_common_row items[UID_COMMON_ROW_LIMIT];
    int count;
} uid_common_rows;
typedef struct uid_cache_flag_overrides {
    uint32_t mask;
    uint32_t values;
} uid_cache_flag_overrides;

const uid_property_desc *uidCommonProperties(int *count);
int uidCommonParseColor(const char *text,uint32_t *rgba);
int uidCommonParseInteger(const char *text,int64_t minimum,int64_t maximum,int64_t *value);
int uidCommonIntegerEditor(double minimum,double maximum);
int uidCommonConfigureRgba(xui_widget grid,int property);
int uidCommonIsProperty(const char *key);
int uidCommonIsFont(const char *key);
int uidCommonRowsKind(const char *key);
int uidCommonRowsRead(const char *json,int kind,uid_common_rows *);
int uidCommonRowsWrite(const uid_common_rows *,int kind,char **json);
void uidCommonRowsClear(uid_common_rows *);
int uidCommonUses(const uid_document *,uid_id);
int uidCommonHasTooltip(const uid_document *,uid_id);
xui_tooltip_desc_t uidCommonTooltip(const uid_document *,uid_id,float zoom);
int uidCommonHasCache(const uid_document *,uid_id);
uid_cache_flag_overrides uidCommonCacheFlags(const uid_document *,uid_id);
int uidCommonCacheProperty(xui_widget,const char *key,uid_value *);
int uidCommonCacheCount(const uid_document *,uid_id,const uid_common_rows *,int nativeCount);
int uidCommonHasFocus(const uid_document *,uid_id);
int uidCommonUsesSplitDividers(const uid_document *,uid_id);
const char *uidCommonFocusAccessor(const uid_document *,uid_id);
xui_widget uidCommonFocusWidget(const uid_document *,uid_id,xui_widget);
int uidCommonApplyStyles(xui_widget,const uid_document *,uid_id,
                         const xui_style_property_t *previewStyles,int previewCount);
int uidCommonApply(xui_widget,const uid_document *,uid_id,float zoom,int design,
                   const xui_style_property_t *previewStyles,int previewCount);
int uidCommonFontSupported(const char *type);
int uidCommonFontAuthored(const uid_document *,uid_id);
unsigned uidCommonFontFormat(const uid_document *,uid_id);
int uidCommonSetFont(xui_widget,const char *type,xui_font);
#endif
