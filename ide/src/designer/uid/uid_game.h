#ifndef UID_GAME_H
#define UID_GAME_H

#include "uidesign.h"
#include "xui.h"

#define UID_JOYSTICK_AXES(F) \
    F(fX,"value.x","初始水平轴","数值",0,-1,1) \
    F(fY,"value.y","初始垂直轴","数值",0,-1,1)
#define UID_JOYSTICK_METRICS(F) \
    F(fRadius,"metrics.radius","底盘半径","尺寸",58,0,4096) \
    F(fKnobSize,"metrics.knobSize","摇杆头尺寸","尺寸",34,0,4096) \
    F(fDeadZone,"metrics.deadZone","死区比例","尺寸",0.1,0,1)

#define UID_JOYSTICK_NUMBERS(F) UID_JOYSTICK_AXES(F) UID_JOYSTICK_METRICS(F)

#define UID_JOYSTICK_COLORS(F) \
    F(iBaseColor,"appearance.baseColor","底盘",0xE2EAF3FFu) \
    F(iBaseActiveColor,"appearance.baseActiveColor","活动底盘",0xCFE3FAFFu) \
    F(iKnobColor,"appearance.knobColor","摇杆头",0xFFFFFFFFu) \
    F(iKnobActiveColor,"appearance.knobActiveColor","活动摇杆头",0xF7FBFFFFu) \
    F(iRippleColor,"appearance.rippleColor","波纹",0x317ED633u) \
    F(iFocusColor,"appearance.focusColor","焦点",0x5B9BE8FFu) \
    F(iDisabledColor,"appearance.disabledColor","禁用",0xB7C3D0FFu)

#define UID_JOYSTICK_IMAGES(F) \
    F(BASE,"data.baseSource","底盘图片","base") \
    F(BASE_ACTIVE,"data.baseActiveSource","活动底盘图片","baseActive") \
    F(KNOB,"data.knobSource","摇杆头图片","knob") \
    F(KNOB_ACTIVE,"data.knobActiveSource","活动摇杆头图片","knobActive") \
    F(RIPPLE,"data.rippleSource","波纹图片","ripple")

#define UID_JOYSTICK_CHANNELS "[{\"channel\":1,\"pressed\":true,\"value\":0.65},{\"channel\":2,\"pressed\":true,\"value\":0.25}]"
typedef struct uid_joystick_input {
    float x,y,values[XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT];
    unsigned present,pressed;
} uid_joystick_input;

int uidJoystickRead(const char *json,uid_joystick_input *input);
int uidJoystickWrite(const uid_joystick_input *input,char **out);
int uidJoystickInput(const uid_document *doc,uid_id id,uid_joystick_input *input);
int uidJoystickSetInput(xui_widget widget,const uid_joystick_input *input);
xui_virtual_joystick_desc_t uidJoystickStyle(const uid_document *doc,uid_id id,float zoom);
int uidJoystickConfigure(xui_widget widget,const uid_document *doc,uid_id id,float zoom);
int uidJoystickAsset(const char *key);

#define UID_INVENTORY_MAX_SLOTS 32768
#define UID_INVENTORY_MAX_RECORDS 1024
#define UID_INVENTORY_INITIAL \
    "[{\"index\":0,\"slotId\":1,\"itemId\":1001,\"text\":\"Sword\",\"hotkey\":\"1\"}," \
    "{\"index\":1,\"slotId\":2,\"itemId\":1002,\"text\":\"Potion\",\"hotkey\":\"2\",\"count\":8,\"maxCount\":20,\"quality\":765292287}," \
    "{\"index\":2,\"slotId\":3,\"itemId\":1003,\"text\":\"Shield\",\"hotkey\":\"3\",\"flags\":64,\"quality\":4121306111,\"durability\":0.7}]"
#define UID_INVENTORY_SELECTED "[{\"index\":0,\"selected\":true}]"

#define UID_INVENTORY_METRICS(F) \
    F(fSlotSize,"metrics.slotSize","槽位尺寸","尺寸",42,1,4096) \
    F(fSlotGap,"metrics.slotGap","槽位间距","尺寸",6,0,4096) \
    F(fPadding,"metrics.padding","外边距","尺寸",8,0,4096) \
    F(fIconPadding,"metrics.iconPadding","图标内边距","尺寸",5,0,4096) \
    F(fBorderWidth,"metrics.borderWidth","边框宽度","尺寸",1,0,4096) \
    F(fWheelStep,"metrics.wheelStep","滚轮步长","尺寸",48,0,4096) \
    F(fDragThreshold,"metrics.dragThreshold","拖动阈值","尺寸",4,0,4096)

#define UID_INVENTORY_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景",0x17202BFFu) \
    F(iSlotColor,"appearance.slotColor","槽位",0x253245FFu) \
    F(iEmptyColor,"appearance.emptyColor","空槽位",0x1C2634FFu) \
    F(iHoverColor,"appearance.hoverColor","悬停",0x33445AFFu) \
    F(iActiveColor,"appearance.activeColor","活动槽位",0x3B5270FFu) \
    F(iSelectedColor,"appearance.selectedColor","选中",0x317ED6FFu) \
    F(iDisabledColor,"appearance.disabledColor","禁用",0x2E3743FFu) \
    F(iLockedColor,"appearance.lockedColor","锁定",0x50373EFFu) \
    F(iBorderColor,"appearance.borderColor","槽位边框",0x52657AFFu) \
    F(iQualityColor,"appearance.qualityColor","默认品质",0xF5A623FFu) \
    F(iFocusColor,"appearance.focusColor","焦点",0x5B9BE8FFu) \
    F(iTextColor,"appearance.textColor","名称文字",0xFFFFFFFFu) \
    F(iMutedTextColor,"appearance.mutedTextColor","次要文字",0xACBACBFFu) \
    F(iCountColor,"appearance.countColor","数量文字",0xFFFFFFFFu) \
    F(iHotkeyColor,"appearance.hotkeyColor","快捷键文字",0xC4CFDEFFu) \
    F(iCooldownColor,"appearance.cooldownColor","冷却遮罩",0x00000070u) \
    F(iDurabilityColor,"appearance.durabilityColor","耐久条",0x2D9D6EFFu) \
    F(iDragColor,"appearance.dragColor","拖动预览",0x317ED678u) \
    F(iDropColor,"appearance.dropColor","放置目标",0x2D9D6E78u)

#define UID_INVENTORY_GAMEPAD_FLAGS(F) \
    F(WRAP_ROWS,"gamepad.wrapRows","行内循环",0) \
    F(WRAP_COLUMNS,"gamepad.wrapColumns","列内循环",0) \
    F(SKIP_DISABLED,"gamepad.skipDisabled","跳过禁用槽位",1) \
    F(SELECT_ON_MOVE,"gamepad.selectOnMove","移动时选中",1) \
    F(MULTI_SELECT_MODIFIERS,"gamepad.multiSelectModifiers","多选修饰键",0)

#define UID_INVENTORY_BUTTONS(F) \
    F(iAcceptButton,"gamepad.acceptButton","确认",5) \
    F(iCancelButton,"gamepad.cancelButton","取消",6) \
    F(iContextButton,"gamepad.contextButton","上下文菜单",7) \
    F(iLeftButton,"gamepad.leftButton","左",1) \
    F(iRightButton,"gamepad.rightButton","右",2) \
    F(iUpButton,"gamepad.upButton","上",3) \
    F(iDownButton,"gamepad.downButton","下",4) \
    F(iPageUpButton,"gamepad.pageUpButton","上一页",8) \
    F(iPageDownButton,"gamepad.pageDownButton","下一页",9) \
    F(iHomeButton,"gamepad.homeButton","到开头",10) \
    F(iEndButton,"gamepad.endButton","到末尾",11)

#define UID_INVENTORY_SLOT_FLAGS(F) \
    F(EMPTY,"empty","空槽位") F(DISABLED,"disabled","禁用") F(LOCKED,"locked","锁定") \
    F(SELECTED,"selected","选中标记") F(HIGHLIGHT,"highlight","高亮") F(NEW,"new","新品") \
    F(EQUIPPED,"equipped","已装备") F(COOLDOWN,"cooldown","显示冷却") \
    F(DURABILITY,"durability","显示耐久") F(ANIMATION,"animation","动画标记") \
    F(COOLDOWN_RADIAL,"radial","圆形冷却遮罩")

#define UID_INVENTORY_SLOT_INTS(F) \
    F(iSlotId,"slotId","槽位 ID") F(iItemId,"itemId","物品 ID") \
    F(iCount,"count","数量") F(iMaxCount,"maxCount","堆叠上限") \
    F(iSlotType,"slotType","槽位类型") F(iItemType,"itemType","物品类型")

#define UID_INVENTORY_SLOT_COLORS(F) \
    F(iQualityColor,"quality","品质颜色") F(iIconTint,"iconTint","图标着色") \
    F(iAnimationTint,"animationTint","动画着色")

#define UID_INVENTORY_SLOT_RATES(F) \
    F(fCooldownRate,"cooldown","冷却比例",0,1) F(fDurabilityRate,"durability","耐久比例",0,1) \
    F(fAnimationScale,"animationScale","动画缩放",0,4096)

#define UID_INVENTORY_SLOT_CROP(F) \
    F(fX,"iconX","裁剪 X") F(fY,"iconY","裁剪 Y") F(fW,"iconW","裁剪宽度") F(fH,"iconH","裁剪高度")

typedef struct uid_inventory_row {
    int index;
    xui_inventory_slot_t slot;
    char *icon;
} uid_inventory_row;

typedef struct uid_inventory_rows {
    uid_inventory_row *items;
    int count,capacity;
} uid_inventory_rows;

typedef struct uid_inventory_selection {
    int index,selected;
} uid_inventory_selection;

typedef struct uid_inventory_selected {
    uid_inventory_selection *items;
    int count,capacity;
} uid_inventory_selected;

typedef struct uid_inventory_settings {
    xui_inventory_grid_layout_t layout;
    xui_inventory_grid_colors_t colors;
    xui_inventory_gamepad_profile_t gamepad;
    int count,current,tooltip,split_open,split_slot;
    float split_x,split_y;
} uid_inventory_settings;

uid_inventory_settings uidInventorySettings(const uid_document *doc,uid_id id,float zoom);
uid_inventory_row uidInventoryDefaultRow(int index);
int uidInventoryAppend(uid_inventory_rows *rows,uid_inventory_row row);
void uidInventoryClear(uid_inventory_rows *rows);
int uidInventoryFind(const uid_inventory_rows *rows,int index);
int uidInventorySelect(uid_inventory_selected *rows,int index,int selected);
void uidInventoryClearSelected(uid_inventory_selected *rows);
int uidInventoryRead(const char *json,uid_inventory_rows *rows);
int uidInventoryWrite(const uid_inventory_rows *rows,char **out);
int uidInventoryReadSelected(const char *json,uid_inventory_selected *selected);
int uidInventoryWriteSelected(const uid_inventory_selected *selected,char **out);
int uidInventoryLoad(const uid_document *doc,uid_id id,uid_inventory_rows *rows,uid_inventory_selected *selected);
int uidInventoryCount(const uid_inventory_settings *settings,const uid_inventory_rows *rows);
int uidInventoryApply(xui_widget widget,const uid_inventory_settings *settings,const uid_inventory_rows *rows,
                      const uid_inventory_selected *selected,const xui_surface *icons);
int uidInventoryCanSplit(const xui_inventory_slot_t *slot);
int uidInventoryOpenSplit(xui_widget widget,const uid_inventory_settings *settings);

#endif
