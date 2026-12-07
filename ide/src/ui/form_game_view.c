#include "ui/form_game_view.h"
#include "designer/uid/uid_display_fields.h"
#include "designer/uid/uid_common.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "platform/path.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct xide_form_game_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t identity,revision;
    int part,syncing,index,sampling_stick;
    char *directory;
    uid_joystick_input stick;
    char *initialRows;
    float initialX,initialY;
    int initialCurrent;
    uid_inventory_settings inventory;
    uid_inventory_rows rows;
    uid_inventory_selected selected;
    xui_surface *icons;
    int icon_count;
    xui_file_dialog picker;
    xui_widget window,preview,status,details,position,browse,remove,split,cancel,apply;
    xui_widget axes[2],channel_mode,pressed[4],strength[4];
};

static void show_status(xide_form_game_view *view,const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int finish_details(xide_form_game_view *view)
{
    return !view->details || !xuiPropertyGridIsEditing(view->details) ||
        xuiPropertyGridEndEdit(view->details,1)>0;
}

static void update_stick(xide_form_game_view *view)
{
    view->stick.x=xuiNumericInputGetValue(view->axes[0]);
    view->stick.y=xuiNumericInputGetValue(view->axes[1]);
    uid_joystick_input draft=view->stick;
    draft.pressed=0;
    int use_channels=xuiCheckBoxGetChecked(view->channel_mode);
    for (int i=0;i<4;++i) {
        unsigned bit=1u<<i;
        draft.values[i]=xuiNumericInputGetValue(view->strength[i]);
        if (xuiCheckBoxGetChecked(view->pressed[i])) draft.pressed|=bit;
        if (draft.values[i]>0 || (draft.pressed&bit)) draft.present|=bit;
        (void)xuiWidgetSetEnabled(view->strength[i],use_channels);
        (void)xuiWidgetSetEnabled(view->pressed[i],use_channels);
    }
    view->stick=draft;
    if (!use_channels) draft.present=0;
    else if (!draft.present) draft.present=1;
    (void)uidJoystickSetInput(view->preview,&draft);
    xgeRenderRequest();
}

static void stick_number(xui_widget widget,float value,void *user)
{
    (void)value;
    xide_form_game_view *view=user;
    if (view->syncing) return;
    if ((widget==view->axes[0] || widget==view->axes[1]) && xuiCheckBoxGetChecked(view->channel_mode)) {
        view->syncing=1;
        (void)xuiCheckBoxSetChecked(view->channel_mode,0);
        view->syncing=0;
    }
    update_stick(view);
}

static void stick_check(xui_widget widget,int checked,void *user)
{
    (void)widget;
    (void)checked;
    xide_form_game_view *view=user;
    if (!view->syncing) update_stick(view);
}

static void sample_stick(xui_widget widget,const xui_virtual_joystick_state_t *state,void *user)
{
    (void)widget;
    xide_form_game_view *view=user;
    if (view->syncing) return;
    if (state->iSource!=XUI_VIRTUAL_JOYSTICK_SOURCE_POINTER) {
        if (view->sampling_stick) {
            view->sampling_stick=0;
            update_stick(view);
        }
        return;
    }
    view->sampling_stick=1;
    view->syncing=1;
    (void)xuiCheckBoxSetChecked(view->channel_mode,0);
    (void)xuiNumericInputSetValue(view->axes[0],state->fX);
    (void)xuiNumericInputSetValue(view->axes[1],state->fY);
    for (int i=0;i<4;++i) {
        (void)xuiWidgetSetEnabled(view->strength[i],0);
        (void)xuiWidgetSetEnabled(view->pressed[i],0);
    }
    view->syncing=0;
}

static uid_joystick_input joystick_draft(const xide_form_game_view *view)
{
    uid_joystick_input input=view->stick;
    if (!xuiCheckBoxGetChecked(view->channel_mode)) input.present=0;
    else if (!input.present) input.present=1;
    return input;
}

static int apply_stick(xide_form_game_view *view)
{
    for (int i=0;i<2;++i) if (xuiNumericInputCommit(view->axes[i])) return UID_INVALID;
    for (int i=0;i<4;++i) if (xuiNumericInputCommit(view->strength[i])) return UID_INVALID;
    update_stick(view);
    uid_joystick_input input=joystick_draft(view);
    char *json=NULL;
    int result=uidJoystickWrite(&input,&json);
    const uid_change changes[]={{view->node,"data.channels",uidArray(json)},
        {view->node,"value.x",uidNumber(input.x)},{view->node,"value.y",uidNumber(input.y)}};
    if (!result && (input.x!=view->initialX || input.y!=view->initialY || strcmp(json,view->initialRows)))
        result=uidSetProperties(view->model,changes,3);
    uidFree(json);
    return result;
}

static void release_icons(xide_form_game_view *view)
{
    xui_proxy_t *proxy=&view->app->proxy;
    if (proxy->surfaceDestroy) for (int i=0;i<view->icon_count;++i)
        if (view->icons[i]) (void)proxy->surfaceDestroy(proxy,view->icons[i]);
    free(view->icons);
    view->icons=NULL;
    view->icon_count=0;
}

static xui_surface load_preview_image(xide_form_game_view *view,const char *source)
{
    xui_proxy_t *proxy=&view->app->proxy;
    if (!source || !*source || !proxy->surfaceLoadFile || !proxy->surfaceDestroy) return NULL;
    char *path=xidePathResolve(view->directory,source);
    if (!path) return NULL;
    xui_surface surface=NULL;
    xerror *previous=xrtTakeError();
    (void)proxy->surfaceLoadFile(proxy,&surface,path,XUI_SURFACE_ALPHA_PREMULTIPLIED);
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(previous);
    free(path);
    return surface;
}

static void refresh_split_button(xide_form_game_view *view)
{
    if (!view->split) return;
    xui_inventory_slot_t slot={.iSize=sizeof(slot)};
    int available=xuiInventoryGridGetSlot(view->preview,view->index,&slot)==XUI_OK && uidInventoryCanSplit(&slot);
    (void)xuiWidgetSetEnabled(view->split,available);
}

static int reveal_slot(xide_form_game_view *view)
{
    if (view->index<0) return XUI_OK;
    int result=xuiInventoryGridEnsureSlotVisible(view->preview,view->index);
    if (!result && view->part==XIDE_GAME_SLOTS)
        result=xuiInventoryGridSetCurrent(view->preview,view->index,0);
    return result;
}

static int refresh_inventory(xide_form_game_view *view,int reload_icons)
{
    if (reload_icons) {
        int result=xuiInventoryGridClearAll(view->preview);
        if (result) return result;
        release_icons(view);
        xui_proxy_t *proxy=&view->app->proxy;
        if (proxy->surfaceLoadFile && proxy->surfaceDestroy && view->rows.count) {
            view->icons=calloc((size_t)view->rows.count,sizeof(*view->icons));
            if (!view->icons) return UID_ERROR;
            view->icon_count=view->rows.count;
            for (int i=0;i<view->rows.count;++i) view->icons[i]=load_preview_image(view,view->rows.items[i].icon);
        }
    }
    const uid_inventory_settings settings=view->inventory;
    int result=uidInventoryApply(view->preview,&settings,&view->rows,&view->selected,view->icons);
    if (!result) result=reveal_slot(view);
    if (!result) refresh_split_button(view);
    xgeRenderRequest();
    return result;
}

static int field(xui_widget grid,int group,const char *id,const char *label,const char *value,int type)
{
    const xui_property_desc_t property={.sId=id,.sName=label,.sValue=value,.sDefaultValue=value,.iType=type};
    int index=xuiPropertyGridAddProperty(grid,group,&property);
    if (index<0) return UID_ERROR;
    return type==XUI_TABLE_CELL_TYPE_COLOR ? uidCommonConfigureRgba(grid,index) : XUI_OK;
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int refresh_details(xide_form_game_view *view)
{
    xui_widget grid=view->details;
    TRY(xuiPropertyGridClear(grid));
    if (view->index<0) return XUI_OK;
    const int existing=uidInventoryFind(&view->rows,view->index);
    if (view->remove) TRY(xuiWidgetSetEnabled(view->remove,view->part==XIDE_GAME_SELECTION || existing>=0));
    if (view->part==XIDE_GAME_SELECTION) {
        int group=xuiPropertyGridAddCategory(grid,"selection","初始选区",1);
        if (group<0) return group;
        const unsigned flags=existing<0 ? 0 : view->rows.items[existing].slot.iFlags;
        const int unavailable=(flags&(XUI_INVENTORY_SLOT_LOCKED|XUI_INVENTORY_SLOT_DISABLED))!=0;
        const int selectable=!unavailable && view->inventory.layout.iSelectionMode!=XUI_INVENTORY_SELECTION_NONE;
        const int checked=xuiInventoryGridGetSelected(view->preview,view->index)>0;
        const int current=xuiInventoryGridGetCurrent(view->preview)==view->index;
        TRY(field(grid,group,"selected","选中此槽位",checked ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL));
        TRY(field(grid,group,"current","设为当前槽位",current ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL));
        if (!selectable) TRY(xuiPropertyGridSetPropertyFlags(grid,xuiPropertyGridFindProperty(grid,"selected"),XUI_PROPERTY_FLAG_READONLY));
        if (unavailable) TRY(xuiPropertyGridSetPropertyFlags(grid,xuiPropertyGridFindProperty(grid,"current"),XUI_PROPERTY_FLAG_READONLY));
        return XUI_OK;
    }
    const uid_inventory_row draft=uidInventoryDefaultRow(view->index);
    const uid_inventory_row *row=existing>=0 ? &view->rows.items[existing] : &draft;
    const xui_inventory_slot_t *slot=&row->slot;
    int data=xuiPropertyGridAddCategory(grid,"group.content","物品",1);
    int flags=xuiPropertyGridAddCategory(grid,"group.state","状态",0);
    int icon=xuiPropertyGridAddCategory(grid,"group.artwork","图标与裁剪",0);
    int anim=xuiPropertyGridAddCategory(grid,"group.animation","动画外观",0);
    if (data<0 || flags<0 || icon<0 || anim<0) return UID_ERROR;
    TRY(field(grid,data,"text","物品名称",slot->sText,XUI_TABLE_CELL_TYPE_TEXT));
    TRY(field(grid,data,"hotkey","快捷键",slot->sHotkey,XUI_TABLE_CELL_TYPE_TEXT));
    char value[40];
#define INT(FIELD,KEY,LABEL) snprintf(value,sizeof(value),"%d",slot->FIELD); \
    TRY(field(grid,data,KEY,LABEL,value,uidCommonIntegerEditor(0,INT32_MAX)));
    UID_INVENTORY_SLOT_INTS(INT)
#undef INT
#define FLAG(BIT,KEY,LABEL) TRY(field(grid,flags,"flag." KEY,LABEL,slot->iFlags&XUI_INVENTORY_SLOT_##BIT ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL));
    UID_INVENTORY_SLOT_FLAGS(FLAG)
#undef FLAG
    TRY(field(grid,icon,"icon","图标文件",row->icon ? row->icon : "",XUI_TABLE_CELL_TYPE_TEXT));
#define CROP(FIELD,KEY,LABEL) snprintf(value,sizeof(value),"%d",slot->tIconSrc.FIELD); TRY(field(grid,icon,KEY,LABEL,value,XUI_TABLE_CELL_TYPE_INT));
    UID_INVENTORY_SLOT_CROP(CROP)
#undef CROP
#define RATE(FIELD,KEY,LABEL,MIN,MAX) snprintf(value,sizeof(value),"%.8g",slot->FIELD); \
    TRY(field(grid,!strcmp(KEY,"animationScale") ? anim : flags,KEY,LABEL,value,XUI_TABLE_CELL_TYPE_FLOAT));
    UID_INVENTORY_SLOT_RATES(RATE)
#undef RATE
#define COLOR(FIELD,KEY,LABEL) snprintf(value,sizeof(value),"#%08X",slot->FIELD); \
    TRY(field(grid,!strcmp(KEY,"quality") ? data : !strcmp(KEY,"iconTint") ? icon : anim,KEY,LABEL,value,XUI_TABLE_CELL_TYPE_COLOR));
    UID_INVENTORY_SLOT_COLORS(COLOR)
#undef COLOR
    snprintf(value,sizeof(value),"%u",slot->iAnimationFlags);
    return field(grid,anim,"animationFlags","动画标志",value,XUI_TABLE_CELL_TYPE_TEXT);
}

static uid_inventory_row *active_row(xide_form_game_view *view)
{
    int index=uidInventoryFind(&view->rows,view->index);
    if (index>=0) return &view->rows.items[index];
    if (view->index<0 || uidInventoryAppend(&view->rows,uidInventoryDefaultRow(view->index))) return NULL;
    return &view->rows.items[view->rows.count-1];
}

static int copy_slot_text(char *target,size_t capacity,const char *text)
{
    size_t size=strlen(text);
    if (size>=capacity) return UID_LIMIT;
    memcpy(target,text,size+1);
    return UID_OK;
}

static int edit_slot(uid_inventory_row *row,const char *key,const char *text)
{
    xui_inventory_slot_t *slot=&row->slot;
    if (!strcmp(key,"text")) return copy_slot_text(slot->sText,sizeof(slot->sText),text);
    if (!strcmp(key,"hotkey")) return copy_slot_text(slot->sHotkey,sizeof(slot->sHotkey),text);
    if (!strcmp(key,"icon")) {
        char *path=*text ? strdup(text) : NULL;
        if (*text && !path) return UID_ERROR;
        free(row->icon);
        row->icon=path;
        return UID_OK;
    }
#define FLAG(BIT,KEY,LABEL) if (!strcmp(key,"flag." KEY)) { \
        if (!strcmp(text,"true")) slot->iFlags|=XUI_INVENTORY_SLOT_##BIT; \
        else slot->iFlags&=~XUI_INVENTORY_SLOT_##BIT; \
        return UID_OK; \
    }
    UID_INVENTORY_SLOT_FLAGS(FLAG)
#undef FLAG
    char *end;
    if (*text=='#') {
        uint32_t rgba;
        if (!uidCommonParseColor(text,&rgba)) return UID_INVALID;
#define COLOR(FIELD,KEY,LABEL) if (!strcmp(key,KEY)) { slot->FIELD=rgba; return UID_OK; }
        UID_INVENTORY_SLOT_COLORS(COLOR)
#undef COLOR
        return UID_INVALID;
    }
    double value=strtod(text,&end);
    if (end==text || *end || !isfinite(value)) return UID_INVALID;
#define INT(FIELD,KEY,LABEL) if (!strcmp(key,KEY) && value>=0 && value<=INT32_MAX && floor(value)==value) { slot->FIELD=(int)value; return UID_OK; }
    UID_INVENTORY_SLOT_INTS(INT)
#undef INT
#define RATE(FIELD,KEY,LABEL,MIN,MAX) if (!strcmp(key,KEY) && value>=MIN && value<=MAX) { slot->FIELD=(float)value; return UID_OK; }
    UID_INVENTORY_SLOT_RATES(RATE)
#undef RATE
#define CROP(FIELD,KEY,LABEL) if (!strcmp(key,KEY) && value>=0 && value<=32768 && floor(value)==value) { slot->tIconSrc.FIELD=(int)value; return UID_OK; }
    UID_INVENTORY_SLOT_CROP(CROP)
#undef CROP
    if (!strcmp(key,"animationFlags") && value>=0 && value<=UINT32_MAX && floor(value)==value) {
        slot->iAnimationFlags=(uint32_t)value;
        return UID_OK;
    }
    return UID_INVALID;
}

static int validate_inventory(xui_widget grid,int index,const char *key,const char *text,int type,void *user)
{
    (void)grid; (void)index; (void)type;
    xide_form_game_view *view=user;
    if (view->part!=XIDE_GAME_SLOTS || view->syncing) return 1;
#define INT(FIELD,KEY,LABEL) if (!strcmp(key,KEY)) return uidCommonParseInteger(text,0,INT32_MAX,NULL);
    UID_INVENTORY_SLOT_INTS(INT)
#undef INT
#define COLOR(FIELD,KEY,LABEL) if (!strcmp(key,KEY)) return uidCommonParseColor(text,NULL);
    UID_INVENTORY_SLOT_COLORS(COLOR)
#undef COLOR
    if (!strcmp(key,"animationFlags")) return uidCommonParseInteger(text,0,UINT32_MAX,NULL);
    return 1;
}

static void change_inventory(xui_widget grid,int index,const char *key,const char *text,int type,void *user)
{
    (void)grid;
    (void)index;
    (void)type;
    xide_form_game_view *view=user;
    if (view->syncing || view->index<0) return;
    int result=UID_OK;
    int reload=0;
    if (view->part==XIDE_GAME_SELECTION) {
        int checked=!strcmp(text,"true");
        if (!strcmp(key,"current")) view->inventory.current=checked ? view->index : -1;
        else if (!strcmp(key,"selected")) {
            if (checked && view->inventory.layout.iSelectionMode==XUI_INVENTORY_SELECTION_SINGLE) {
                for (int i=0;i<view->selected.count;++i) view->selected.items[i].selected=0;
            } else if (!view->selected.count && view->inventory.current>=0 && view->inventory.current!=view->index) {
                result=uidInventorySelect(&view->selected,view->inventory.current,1);
            }
            if (!result) result=uidInventorySelect(&view->selected,view->index,checked);
        }
    } else {
        int count=view->rows.count;
        uid_inventory_row *row=active_row(view);
        result=row ? edit_slot(row,key,text) : UID_ERROR;
        if (result && view->rows.count!=count) --view->rows.count;
        reload=!strcmp(key,"icon") || view->rows.count!=count;
        if (!result) (void)xuiWidgetSetEnabled(view->remove,1);
    }
    if (!result) result=refresh_inventory(view,reload);
    show_status(view,result ? "无法应用这个值。请检查范围和文字长度。" : "");
}

static void pick_index(xide_form_game_view *view,int index)
{
    if (view->syncing || index<0 || index>=uidInventoryCount(&view->inventory,&view->rows) || !finish_details(view)) return;
    view->index=index;
    view->syncing=1;
    (void)xuiNumericInputSetValue(view->position,(float)index);
    int result=reveal_slot(view);
    if (!result) result=refresh_details(view);
    refresh_split_button(view);
    view->syncing=0;
    show_status(view,result ? "无法显示槽位属性。" : "");
}

static void position_changed(xui_widget widget,float index,void *user)
{
    (void)widget;
    pick_index(user,(int)index);
}

static int inventory_pointer(xui_widget widget,const xui_event_t *event,void *user)
{
    if (event->iType!=XUI_EVENT_POINTER_DOWN || event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    xui_inventory_hit_t hit={.iSize=sizeof(hit)};
    if (xuiInventoryGridHitTest(widget,event->fX,event->fY,&hit)!=XUI_OK || hit.iSlot<0) return XUI_OK;
    pick_index(user,hit.iSlot);
    return XUI_EVENT_DISPATCH_STOP;
}

static void chosen_icon(xide_app *app,const char *path,void *user)
{
    (void)app;
    xide_form_game_view *view=user;
    view->picker=NULL;
    if (!path || !*path || !xideFormGameViewIsOpen(view) || !uidAcceptResult(view->model,view->identity,view->revision)) return;
    uid_inventory_row *row=active_row(view);
    if (!row) { show_status(view,"无法添加槽位。"); return; }
    char *relative=xidePathRelative(view->directory,path);
    int status=edit_slot(row,"icon",relative ? relative : path);
    free(relative);
    if (!status) status=refresh_inventory(view,1);
    if (!status) status=refresh_details(view);
    show_status(view,status ? "无法读取槽位图标。" : "");
}

static void inventory_action(xui_widget widget,void *user)
{
    xide_form_game_view *view=user;
    if (!finish_details(view)) return;
    int result=UID_OK;
    if (widget==view->browse) {
        if (view->index<0) return;
        if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择槽位图标",
            "图片|*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.svg|所有文件|*.*",view->directory,NULL,chosen_icon,view))
            view->picker=xideFileDialogCurrent(view->app);
        else show_status(view,"无法打开图标选择器。");
        return;
    } else if (widget==view->split) {
        uid_inventory_settings settings=view->inventory;
        settings.split_open=1;
        settings.split_slot=view->index;
        result=uidInventoryOpenSplit(view->preview,&settings);
        show_status(view,result ? "无法打开拆分预览。" :
            xuiInventoryGridIsSplitPopupOpen(view->preview) ? "" : "请选择可拆分的堆叠槽位。");
        return;
    } else {
        if (view->part==XIDE_GAME_SELECTION) uidInventoryClearSelected(&view->selected);
        else {
            int index=uidInventoryFind(&view->rows,view->index);
            if (index<0) return;
            free(view->rows.items[index].icon);
            --view->rows.count;
            memmove(view->rows.items+index,view->rows.items+index+1,(size_t)(view->rows.count-index)*sizeof(*view->rows.items));
        }
        result=refresh_inventory(view,1);
        if (!result) result=refresh_details(view);
    }
    show_status(view,result ? "无法完成当前操作。" : "");
}

static int apply_inventory(xide_form_game_view *view)
{
    char *json=NULL;
    int result;
    if (view->part==XIDE_GAME_SLOTS) {
        result=uidInventoryWrite(&view->rows,&json);
        if (!result && strcmp(json,view->initialRows))
            result=uidSetProperty(view->model,view->node,"data.slots",uidArray(json));
    } else {
        result=uidInventoryWriteSelected(&view->selected,&json);
        const uid_change changes[]={{view->node,"data.current",uidNumber(view->inventory.current)},
                                    {view->node,"data.selectedSlots",uidArray(json)}};
        if (!result && (view->inventory.current!=view->initialCurrent || strcmp(json,view->initialRows)))
            result=uidSetProperties(view->model,changes,2);
    }
    uidFree(json);
    return result;
}

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_game_view *view=user;
    if (view->part!=XIDE_GAME_JOYSTICK) (void)xuiInventoryGridCloseSplitPopup(view->preview);
    (void)xideDialogSetOpen(view->window,0);
}

static void apply(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_game_view *view=user;
    if (!uidAcceptResult(view->model,view->identity,view->revision)) {
        show_status(view,"窗体已更新，请重新打开属性编辑器。");
        return;
    }
    if (!finish_details(view)) return;
    int result=view->part==XIDE_GAME_JOYSTICK ? apply_stick(view) : apply_inventory(view);
    if (result) show_status(view,"无法保存当前设置。");
    else cancel(NULL,view);
}

static int button(xide_form_game_view *view,xui_widget *out,const char *label,xui_widget_action_proc action)
{
    const xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=label};
    TRY(xuiButtonCreate(view->app->context,out,&desc));
    return xuiButtonSetClick(*out,action,view);
}

static int editor_number(xide_form_game_view *view,xui_widget *out,const char *name,float min,float max,float value,int digits)
{
    const xui_numeric_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,
        .fMin=min,.fMax=max,.fValue=value,.fStep=digits ? .05f : 1,.iPrecision=digits,.bInteger=digits==0};
    TRY(xuiNumericInputCreate(view->app->context,out,&desc));
    return xuiWidgetSetAccessibleName(*out,name);
}

static int build_stick(xide_form_game_view *view)
{
    TRY(uidJoystickInput(view->model,view->node,&view->stick));
    xui_virtual_joystick_desc_t desc=uidJoystickStyle(view->model,view->node,1);
    TRY(xuiVirtualJoystickCreate(view->app->context,&view->preview,&desc));
    int parts=XUI_VIRTUAL_JOYSTICK_PART_RIPPLE+1;
    view->icons=calloc((size_t)parts,sizeof(*view->icons));
    if (!view->icons) return UID_ERROR;
    view->icon_count=parts;
    for (int part=0;part<parts;++part) {
        const uid_artwork_fields *fields=uidArtworkFields(UID_ARTWORK_JOYSTICK_BASE+part);
        uid_value source;
        TRY(uidGetProperty(view->model,view->node,fields->source,&source));
        view->icons[part]=load_preview_image(view,source.text);
        if (!view->icons[part]) continue;
        int crop[4];
        for (int i=0;i<4;++i) {
            uid_value value;
            TRY(uidGetProperty(view->model,view->node,fields->crop[i],&value));
            crop[i]=(int)lround(value.number);
        }
        xui_rect_t rect=crop[2] && crop[3] ? (xui_rect_t){crop[0],crop[1],crop[2],crop[3]} : (xui_rect_t){0};
        TRY(xuiVirtualJoystickSetSurface(view->preview,part,view->icons[part],rect));
    }
    TRY(xuiWidgetSetAccessibleName(view->preview,"摇杆原生预览"));
    TRY(xuiVirtualJoystickSetChange(view->preview,sample_stick,view));
    TRY(xideDialogFormBlock(view->window,view->preview,215,1));
    const xui_checkbox_desc_t mode={.iSize=sizeof(mode),.pFont=view->app->uiFont,
        .sText="使用方向通道",.bChecked=view->stick.present!=0,.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(view->app->context,&view->channel_mode,&mode));
    TRY(xuiCheckBoxSetChange(view->channel_mode,stick_check,view));
    TRY(xideDialogFormBlock(view->window,view->channel_mode,30,0));
    TRY(editor_number(view,&view->axes[0],"水平轴",-1,1,view->stick.x,3));
    TRY(editor_number(view,&view->axes[1],"垂直轴",-1,1,view->stick.y,3));
    for (int i=0;i<2;++i) {
        TRY(xuiNumericInputSetChange(view->axes[i],stick_number,view));
        TRY(xideDialogFormField(view->window,i==0 ? "水平轴" : "垂直轴",view->axes[i],NULL,NULL));
    }
    const char *const names[]={"左","右","上","下"};
    for (int i=0;i<4;++i) {
        const xui_checkbox_desc_t channel={.iSize=sizeof(channel),.pFont=view->app->uiFont,
            .sText=names[i],.bChecked=(view->stick.pressed&(1u<<i))!=0,.bUseBuiltinAtlas=1};
        TRY(xuiCheckBoxCreate(view->app->context,&view->pressed[i],&channel));
        TRY(xuiCheckBoxSetChange(view->pressed[i],stick_check,view));
        TRY(editor_number(view,&view->strength[i],names[i],0,1,view->stick.values[i],3));
        TRY(xuiNumericInputSetChange(view->strength[i],stick_number,view));
        const xui_widget controls[]={view->pressed[i],view->strength[i]};
        TRY(xideDialogFormRow(view->window,controls,2,29,0));
    }
    update_stick(view);
    uid_joystick_input initial=joystick_draft(view);
    view->initialX=initial.x;
    view->initialY=initial.y;
    return uidJoystickWrite(&initial,&view->initialRows);
}

static int build_inventory(xide_form_game_view *view)
{
    TRY(uidInventoryLoad(view->model,view->node,&view->rows,&view->selected));
    view->inventory=uidInventorySettings(view->model,view->node,1);
    view->initialCurrent=view->inventory.current;
    TRY(view->part==XIDE_GAME_SLOTS ? uidInventoryWrite(&view->rows,&view->initialRows) :
        uidInventoryWriteSelected(&view->selected,&view->initialRows));
    int count=uidInventoryCount(&view->inventory,&view->rows);
    if (view->index>=count) return UID_NOT_FOUND;
    if (view->index<0) view->index=view->inventory.current>=0 && view->inventory.current<count ?
        view->inventory.current : count ? 0 : -1;
    const xui_inventory_grid_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    TRY(xuiInventoryGridCreate(view->app->context,&view->preview,&desc));
    TRY(xuiWidgetSetEventHandler(view->preview,XUI_EVENT_POINTER_DOWN,inventory_pointer,view));
    TRY(xuiWidgetSetAccessibleName(view->preview,"背包原生预览"));
    TRY(editor_number(view,&view->position,"槽位索引",0,count>0 ? count-1 : 0,view->index<0 ? 0 : view->index,0));
    TRY(xuiNumericInputSetChange(view->position,position_changed,view));
    TRY(xideDialogFormField(view->window,"槽位索引",view->position,NULL,NULL));
    const xui_property_grid_desc_t grid={.iSize=sizeof(grid),.pFont=view->app->uiFont};
    TRY(xuiPropertyGridCreate(view->app->context,&view->details,&grid));
    xuiPropertyGridSetValidate(view->details,validate_inventory,view);
    TRY(xuiPropertyGridSetChange(view->details,change_inventory,view));
    TRY(xuiPropertyGridSetEditMode(view->details,XUI_TABLE_GRID_EDIT_QUICK));
    const xui_widget panes[]={view->preview,view->details};
    TRY(xideDialogFormRow(view->window,panes,2,434,1));
    TRY(button(view,&view->remove,view->part==XIDE_GAME_SLOTS ? "清空槽位" : "恢复自动选择",inventory_action));
    if (view->part==XIDE_GAME_SLOTS) {
        TRY(button(view,&view->browse,"选择图标",inventory_action));
        TRY(button(view,&view->split,"预览拆分",inventory_action));
        const xui_widget actions[]={view->browse,view->remove,view->split};
        TRY(xideDialogFormRow(view->window,actions,3,30,0));
    } else TRY(xideDialogFormBlock(view->window,view->remove,30,0));
    TRY(refresh_inventory(view,1));
    return refresh_details(view);
}

static int build(xide_form_game_view *view)
{
    int joystick=view->part==XIDE_GAME_JOYSTICK;
    const char *title=joystick ? "摇杆方向与初始位置" : view->part==XIDE_GAME_SLOTS ? "背包槽位与物品" : "背包初始选区";
    TRY(xideDialogCreate(view->app,&view->window,title,joystick ? 600 : 1010,690,14));
    TRY(xideDialogSetCancel(view->window,cancel,view));
    TRY(xideDialogFormBegin(view->window,joystick ? 545 : 955,620));
    TRY(joystick ? build_stick(view) : build_inventory(view));
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=view->app->uiFont,
        .sText=joystick ? "修改轴值或拖动预览会切换到轴输入。" : "在预览中点选槽位，编辑右侧属性。"};
    TRY(xuiLabelCreate(view->app->context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    TRY(button(view,&view->cancel,"取消",cancel));
    TRY(button(view,&view->apply,"应用",apply));
    const xui_widget buttons[]={view->cancel,view->apply};
    TRY(xideDialogFormActions(view->window,buttons,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormGameViewOpen(xide_form_game_view **owner,xide_app *app,uid_document *model,uid_id node,
                         int part,const char *form_path,xui_widget focus,int slot)
{
    if (xideFormGameViewIsOpen(*owner)) return UID_BUSY;
    xideFormGameViewDestroy(*owner);
    *owner=NULL;
    xide_form_game_view *view=calloc(1,sizeof(*view));
    if (!view) return UID_ERROR;
    view->app=app;
    view->model=model;
    view->node=node;
    view->part=part;
    view->index=slot;
    view->identity=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->directory=xidePathDirectory(form_path);
    int result=view->directory ? build(view) : UID_ERROR;
    if (!result) result=xideDialogSetFocusRestore(view->window,focus);
    if (!result) result=xideDialogSetOpen(view->window,1);
    if (!result && part!=XIDE_GAME_JOYSTICK) (void)reveal_slot(view);
    if (result) xideFormGameViewDestroy(view);
    else *owner=view;
    return result;
}

int xideFormGameViewIsOpen(const xide_form_game_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormGameViewDestroy(xide_form_game_view *view)
{
    if (!view) return;
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    const xui_widget widgets[]={view->preview,view->status,view->details,view->position,view->browse,view->remove,
        view->split,view->cancel,view->apply,view->channel_mode,view->axes[0],view->axes[1],
        view->pressed[0],view->pressed[1],view->pressed[2],view->pressed[3],
        view->strength[0],view->strength[1],view->strength[2],view->strength[3]};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    xideDialogDestroy(view->window);
    release_icons(view);
    uidInventoryClear(&view->rows);
    uidInventoryClearSelected(&view->selected);
    uidFree(view->initialRows);
    free(view->directory);
    free(view);
}
