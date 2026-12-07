#ifndef UID_BUTTON_H
#define UID_BUTTON_H
#include "uidesign.h"
#include <xui.h>

enum { UID_BUTTON_NORMAL, UID_BUTTON_HOVER, UID_BUTTON_ACTIVE, UID_BUTTON_FOCUS,
       UID_BUTTON_DISABLED, UID_BUTTON_CHECKED, UID_BUTTON_STATES };

#define UID_BUTTON_STATES_FIELDS(F) \
    F(0,"普通","appearance.normalColor",0xF8FBFFFFu,"appearance.borderWidth",1,"appearance.borderColor",0x9EB6D1FFu) \
    F(XUI_WIDGET_STATE_HOVER,"悬停","appearance.hoverColor",0xEAF3FFFFu,"appearance.hoverBorderWidth",1,"appearance.hoverBorderColor",0x7EAADCFFu) \
    F(XUI_WIDGET_STATE_ACTIVE,"按下","appearance.activeColor",0xD9EAFEFFu,"appearance.activeBorderWidth",1,"appearance.activeBorderColor",0x6F98C7FFu) \
    F(XUI_WIDGET_STATE_FOCUS,"焦点","appearance.normalColor",0xF8FBFFFFu,"appearance.focusBorderWidth",2,"appearance.focusColor",0x317ED6FFu) \
    F(XUI_WIDGET_STATE_DISABLED,"禁用","appearance.disabledColor",0xEEF2F7FFu,"appearance.disabledBorderWidth",1,"appearance.disabledBorderColor",0xD6DBE1FFu) \
    F(XUI_BUTTON_STATE_CHECKED,"选中","appearance.checkedColor",0xD9EAFEFFu,"appearance.checkedBorderWidth",1,"appearance.checkedBorderColor",0x317ED6FFu)

typedef struct uid_button_visual {
    uint32_t state;
    const char *label, *fill, *width, *border;
} uid_button_visual;

typedef struct uid_button_patch {
    char *source;
    double crop[4], slice[4];
    uint32_t color;
    int mode;
} uid_button_patch;

typedef struct uid_button_patches {
    uid_button_patch items[UID_BUTTON_STATES];
} uid_button_patches;

const uid_property_desc *uidButtonProperties(int *count);
int uidButtonIsProperty(const char *key);
const uid_button_visual *uidButtonVisuals(void);
int uidButtonVisualAuthored(const uid_document *,uid_id,const uid_button_visual *);
int uidButtonPatchIndex(uint32_t state);
uid_button_patch uidButtonPatchDefault(void);
void uidButtonPatchesClear(uid_button_patches *);
int uidButtonPatchesRead(const char *json,uid_button_patches *);
int uidButtonPatchesWrite(const uid_button_patches *,char **json);
int uidButtonPatchesGet(const uid_document *,uid_id,uid_button_patches *);
xui_rect_t uidButtonSourceRect(const double crop[4]);
xui_nine_patch_t uidButtonNativePatch(const uid_button_patch *,xui_surface);
int uidButtonSelection(const uid_document *,uid_id,int *selectable,int *selected);
int uidButtonApply(xui_widget,const uid_document *,uid_id,float zoom);
#endif
