#include "uid_game.h"
#include "uid_internal.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

int uidJoystickAsset(const char *key)
{
#define IMAGE(PART,KEY,LABEL,PREFIX) if (!strcmp(key,KEY)) return XUI_VIRTUAL_JOYSTICK_PART_##PART;
    UID_JOYSTICK_IMAGES(IMAGE)
#undef IMAGE
    return -1;
}

int uidJoystickInput(const uid_document *doc,uid_id id,uid_joystick_input *input)
{
    uid_value value;
    int result=uidGetProperty(doc,id,"data.channels",&value);
    if (!result) result=uidJoystickRead(value.text,input);
    if (!result) {
        input->x=(float)uid_num(doc,id,"value.x",0);
        input->y=(float)uid_num(doc,id,"value.y",0);
    }
    return result;
}

xui_virtual_joystick_desc_t uidJoystickStyle(const uid_document *doc,uid_id id,float zoom)
{
#define COLOR(FIELD,KEY,LABEL,DEFAULT) .FIELD=(uint32_t)uid_num(doc,id,KEY,DEFAULT),
    return (xui_virtual_joystick_desc_t){.iSize=sizeof(xui_virtual_joystick_desc_t),
        .fRadius=fminf(4096,fmaxf(.01f,(float)uid_num(doc,id,"metrics.radius",58)*zoom)),
        .fKnobSize=fminf(4096,fmaxf(.01f,(float)uid_num(doc,id,"metrics.knobSize",34)*zoom)),
        .fDeadZone=(float)uid_num(doc,id,"metrics.deadZone",.1),
        .bUseBuiltinAtlas=uid_num(doc,id,"behavior.useBuiltinAtlas",1)!=0,
        UID_JOYSTICK_COLORS(COLOR)};
#undef COLOR
}

#define TRY(CALL) do { int result_=(CALL); if (result_!=XUI_OK) return result_; } while (0)
int uidJoystickSetInput(xui_widget widget,const uid_joystick_input *input)
{
    TRY(xuiVirtualJoystickClearChannels(widget,0));
    if (!input->present) return xuiVirtualJoystickSetValue(widget,input->x,input->y,0);
    for (int i=0;i<XUI_VIRTUAL_JOYSTICK_CHANNEL_COUNT;++i)
        if (input->present&(1u<<i))
            TRY(xuiVirtualJoystickSetChannel(widget,i,(input->pressed&(1u<<i))!=0,input->values[i],0));
    return XUI_OK;
}

int uidJoystickConfigure(xui_widget widget,const uid_document *doc,uid_id id,float zoom)
{
    xui_virtual_joystick_desc_t style=uidJoystickStyle(doc,id,zoom);
    TRY(xuiVirtualJoystickSetMetrics(widget,style.fRadius,style.fKnobSize,style.fDeadZone));
    TRY(xuiVirtualJoystickUseBuiltinAtlas(widget,style.bUseBuiltinAtlas));
    TRY(xuiVirtualJoystickSetColors(widget,style.iBaseColor,style.iBaseActiveColor,
        style.iKnobColor,style.iKnobActiveColor,style.iRippleColor,style.iFocusColor,style.iDisabledColor));
    uid_joystick_input input;
    TRY(uidJoystickInput(doc,id,&input));
    return uidJoystickSetInput(widget,&input);
}

uid_inventory_settings uidInventorySettings(const uid_document *doc,uid_id id,float zoom)
{
#define N(KEY,DEFAULT) uid_num(doc,id,KEY,DEFAULT)
#define METRIC(FIELD,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) .FIELD=fminf(4096,(float)N(KEY,DEFAULT)*zoom),
#define COLOR(FIELD,KEY,LABEL,DEFAULT) .FIELD=(uint32_t)N(KEY,DEFAULT),
#define BUTTON(FIELD,KEY,LABEL,DEFAULT) .FIELD=(int)N(KEY,DEFAULT),
    uid_inventory_settings settings={
        .layout={.iSize=sizeof(xui_inventory_grid_layout_t),.iColumns=(int)N("metrics.columns",0),
            .iSelectionMode=(int)N("behavior.selectionMode",XUI_INVENTORY_SELECTION_SINGLE),UID_INVENTORY_METRICS(METRIC)},
        .colors={.iSize=sizeof(xui_inventory_grid_colors_t),UID_INVENTORY_COLORS(COLOR)},
        .gamepad={.iSize=sizeof(xui_inventory_gamepad_profile_t),UID_INVENTORY_BUTTONS(BUTTON)},
        .count=(int)N("data.slotCount",24),.current=(int)N("data.current",0),.tooltip=N("behavior.tooltipVisible",1)!=0,
        .split_open=N("behavior.previewSplitOpen",0)!=0,.split_slot=(int)N("value.previewSplitSlot",1),
        .split_x=(float)N("value.previewSplitX",0)*zoom,.split_y=(float)N("value.previewSplitY",0)*zoom
    };
#define FLAG(BIT,KEY,LABEL,DEFAULT) if (N(KEY,DEFAULT)) settings.gamepad.iFlags|=XUI_INVENTORY_GAMEPAD_##BIT;
    UID_INVENTORY_GAMEPAD_FLAGS(FLAG)
#undef FLAG
#undef BUTTON
#undef COLOR
#undef METRIC
#undef N
    return settings;
}

uid_inventory_row uidInventoryDefaultRow(int index)
{
    return (uid_inventory_row){.index=index,.slot={.iSize=sizeof(xui_inventory_slot_t),
        .iSlotId=index+1,.iItemId=index+1001,.iCount=1,.iMaxCount=1,.iQualityColor=0x317ED6FFu,
        .iIconTint=0xFFFFFFFFu,.fDurabilityRate=1,.fAnimationScale=1,.iAnimationTint=0xFFFFFFFFu}};
}

int uidInventoryFind(const uid_inventory_rows *rows,int index)
{
    for (int i=0;i<rows->count;++i) if (rows->items[i].index==index) return i;
    return -1;
}

int uidInventoryAppend(uid_inventory_rows *rows,uid_inventory_row row)
{
    if (rows->count==UID_INVENTORY_MAX_RECORDS) return UID_LIMIT;
    if (uidInventoryFind(rows,row.index)>=0) return UID_CONFLICT;
    if (rows->capacity==rows->count) {
        int capacity=rows->capacity ? rows->capacity*2 : 8;
        uid_inventory_row *items=realloc(rows->items,(size_t)capacity*sizeof(*items));
        if (!items) return UID_ERROR;
        rows->items=items;
        rows->capacity=capacity;
    }
    rows->items[rows->count++]=row;
    return UID_OK;
}

void uidInventoryClear(uid_inventory_rows *rows)
{
    for (int i=0;i<rows->count;++i) free(rows->items[i].icon);
    free(rows->items);
    *rows=(uid_inventory_rows){0};
}

int uidInventorySelect(uid_inventory_selected *rows,int index,int selected)
{
    for (int i=0;i<rows->count;++i) {
        if (rows->items[i].index!=index) continue;
        rows->items[i].selected=!!selected;
        return UID_OK;
    }
    if (rows->count==UID_INVENTORY_MAX_RECORDS) return UID_LIMIT;
    if (rows->capacity==rows->count) {
        int capacity=rows->capacity ? rows->capacity*2 : 8;
        uid_inventory_selection *items=realloc(rows->items,(size_t)capacity*sizeof(*items));
        if (!items) return UID_ERROR;
        rows->items=items;
        rows->capacity=capacity;
    }
    rows->items[rows->count++]=(uid_inventory_selection){index,!!selected};
    return UID_OK;
}

void uidInventoryClearSelected(uid_inventory_selected *rows)
{
    free(rows->items);
    *rows=(uid_inventory_selected){0};
}

int uidInventoryLoad(const uid_document *doc,uid_id id,uid_inventory_rows *rows,uid_inventory_selected *selected)
{
    uid_value value;
    *rows=(uid_inventory_rows){0};
    *selected=(uid_inventory_selected){0};
    int result=uidGetProperty(doc,id,"data.slots",&value);
    if (!result) result=uidInventoryRead(value.text,rows);
    if (!result) result=uidGetProperty(doc,id,"data.selectedSlots",&value);
    if (!result) result=uidInventoryReadSelected(value.text,selected);
    if (result) uidInventoryClear(rows);
    return result;
}

int uidInventoryCount(const uid_inventory_settings *settings,const uid_inventory_rows *rows)
{
    int count=settings->count;
    for (int i=0;i<rows->count;++i) if (rows->items[i].index>=count) count=rows->items[i].index+1;
    return count;
}

int uidInventoryApply(xui_widget widget,const uid_inventory_settings *settings,const uid_inventory_rows *rows,
                      const uid_inventory_selected *selected,const xui_surface *icons)
{
    int count=uidInventoryCount(settings,rows);
    TRY(xuiInventoryGridCloseSplitPopup(widget));
    TRY(xuiInventoryGridSetLayout(widget,&settings->layout));
    TRY(xuiInventoryGridSetColors(widget,&settings->colors));
    TRY(xuiInventoryGridSetSlotCount(widget,count));
    TRY(xuiInventoryGridClearAll(widget));
    for (int i=0;i<rows->count;++i) {
        xui_inventory_slot_t slot=rows->items[i].slot;
        if (slot.iAnimationFlags || slot.iAnimationTint!=0xFFFFFFFFu || slot.fAnimationScale!=1)
            slot.iFlags|=XUI_INVENTORY_SLOT_ANIMATION;
        slot.pIcon=icons ? icons[i] : NULL;
        TRY(xuiInventoryGridSetSlot(widget,rows->items[i].index,&slot));
    }
    TRY(xuiInventoryGridClearSelection(widget));
    if (settings->layout.iSelectionMode!=XUI_INVENTORY_SELECTION_NONE) {
        if (selected->count) {
            for (int i=0;i<selected->count;++i) if (selected->items[i].index<count)
                (void)xuiInventoryGridSetSelected(widget,selected->items[i].index,selected->items[i].selected,0);
        } else if (settings->current>=0 && settings->current<count) {
            (void)xuiInventoryGridSetSelected(widget,settings->current,1,0);
        }
    }
    (void)xuiInventoryGridSetCurrent(widget,settings->current<count ? settings->current : -1,0);
    TRY(xuiInventoryGridSetTooltipVisible(widget,settings->tooltip));
    return xuiInventoryGridSetGamepadProfile(widget,&settings->gamepad);
}

int uidInventoryCanSplit(const xui_inventory_slot_t *slot)
{
    return slot->iCount>1 && !(slot->iFlags&
        (XUI_INVENTORY_SLOT_EMPTY|XUI_INVENTORY_SLOT_DISABLED|XUI_INVENTORY_SLOT_LOCKED));
}

int uidInventoryOpenSplit(xui_widget widget,const uid_inventory_settings *settings)
{
    xui_inventory_slot_t slot={.iSize=sizeof(slot)};
    if (!settings->split_open || settings->split_slot<0 ||
        xuiInventoryGridGetSlot(widget,settings->split_slot,&slot)!=XUI_OK || !uidInventoryCanSplit(&slot))
        return XUI_OK;
    return xuiInventoryGridOpenSplitPopup(widget,settings->split_slot,settings->split_x,settings->split_y);
}
#undef TRY
