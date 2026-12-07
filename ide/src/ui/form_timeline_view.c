#include "ui/form_timeline_view.h"
#include "designer/uid/uid_timeline.h"
#include "services/ui_font.h"
#include "ui/dialog.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TITLE, LAYER, START, END_LAYER, END, TYPE, CUSTOM, HEIGHT, VISIBLE, LOCKED, SELECTED, COLOR, FIELD_COUNT };
enum { ADD, REMOVE, UP, DOWN, PREVIEW, CANCEL, APPLY, ACTION_COUNT };

struct xide_form_timeline_view {
    xide_app *app;
    uid_document *doc;
    uid_id id;
    uint64_t docId,revision;
    uid_timeline_data data;
    uid_timeline_layout layout;
    char *initialPart;
    unsigned changes;
    int part,index,syncing;
    xui_widget window,preview,previewHost,list,details,status,chooseColor;
    xui_widget fields[FIELD_COUNT],labels[FIELD_COUNT],groups[FIELD_COUNT],actions[ACTION_COUNT];
};

static const char *const frameTypes[]={"空帧","普通帧","关键帧","空白关键帧"};
static const char *const spanTypes[]={"自定义","补间动画","形状","事件","音频","保持"};

static void status(xide_form_timeline_view *view,const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int readFrame(xui_widget widget,int *out)
{
    const char *text=xuiInputGetText(widget);
    if (!text || !*text) return 0;
    char *end;
    errno=0;
    long value=strtol(text,&end,10);
    if (end==text || *end || errno || value<0 || value>INT32_MAX) return 0;
    *out=(int)value;
    return 1;
}

static int readHeight(xui_widget widget,float *out)
{
    const char *text=xuiInputGetText(widget);
    if (!text || !*text) return 0;
    char *end;
    double value=strtod(text,&end);
    if (end==text || *end || !isfinite(value) || value<0 || value>XUI_LAYOUT_UNBOUNDED) return 0;
    *out=(float)value;
    return 1;
}

static int readText(xui_widget widget,char *out,size_t capacity)
{
    const char *text=xuiInputGetText(widget);
    if (!text || strlen(text)>=capacity) return 0;
    memcpy(out,text,strlen(text)+1);
    return 1;
}

static int layerId(xide_form_timeline_view *view,int field)
{
    int index=xuiComboBoxGetSelected(view->fields[field]);
    const uid_timeline_rows *layers=&view->data.parts[UID_TIMELINE_LAYERS];
    return index>=0 && index<layers->count ? layers->items[index].id : 0;
}

static int collect(xide_form_timeline_view *view)
{
    if (view->index<0) return 1;
    int part=view->part;
    uid_timeline_row *dst=&view->data.parts[part].items[view->index];
    uid_timeline_row row=*dst;
    if (view->fields[TITLE]) {
        size_t capacity=part==UID_TIMELINE_LAYERS ? XUI_TIMELINE_NAME_CAPACITY :
            part==UID_TIMELINE_SPANS ? XUI_TIMELINE_LABEL_CAPACITY : sizeof(row.text);
        if (!readText(view->fields[TITLE],row.text,capacity) || (part==UID_TIMELINE_LAYERS && !*row.text)) {
            status(view,"请填写图层名，或缩短当前名称和文字。");
            return 0;
        }
    }
    if (view->fields[LAYER]) {
        row.layer=layerId(view,LAYER);
        row.end_layer=part==UID_TIMELINE_SELECTION ? layerId(view,END_LAYER) : row.layer;
        if (!row.layer || !row.end_layer) { status(view,"请选择图层。"); return 0; }
        if (!readFrame(view->fields[START],&row.start) ||
            (view->fields[END] && !readFrame(view->fields[END],&row.end))) {
            status(view,"请输入大于或等于 0 的整数帧号。");
            return 0;
        }
    }
    if (part==UID_TIMELINE_LAYERS) {
        if (!readHeight(view->fields[HEIGHT],&row.height)) {
            status(view,"请输入有效行高，0 表示沿用默认行高。");
            return 0;
        }
        row.visible=xuiCheckBoxGetChecked(view->fields[VISIBLE]);
        row.locked=xuiCheckBoxGetChecked(view->fields[LOCKED]);
    }
    if (view->fields[TYPE]) {
        row.type=xuiComboBoxGetSelected(view->fields[TYPE]);
        if (row.type<0) { status(view,"请选择类型。"); return 0; }
    }
    if (view->fields[CUSTOM] && !readText(view->fields[CUSTOM],row.custom,sizeof(row.custom))) {
        status(view,"请缩短自定义类型。");
        return 0;
    }
    if (view->fields[SELECTED]) row.selected=xuiCheckBoxGetChecked(view->fields[SELECTED]);
    if (view->fields[COLOR]) {
        row.has_color=xuiCheckBoxGetChecked(view->chooseColor);
        row.color=xuiColorPickerGetColor(view->fields[COLOR]);
    }
    *dst=row;
    return 1;
}

static void revealRow(xide_form_timeline_view *view)
{
    if (view->index<0 || view->part==UID_TIMELINE_MENUS) return;
    const uid_timeline_row *row=&view->data.parts[view->part].items[view->index];
    int layer=uidTimelineLayerIndex(&view->data,view->part==UID_TIMELINE_LAYERS ? row->id : row->layer);
    if (layer>=0) {
        int frame=view->part==UID_TIMELINE_LAYERS ? view->layout.current : row->start;
        if (frame>=view->layout.frame_count) frame=view->layout.frame_count-1;
        (void)xuiTimeLineViewEnsureFrameVisible(view->preview,layer,frame);
    }
}

static int previewData(xide_form_timeline_view *view,int reveal)
{
    float scrollX=0,scrollY=0;
    (void)xuiTimeLineViewGetOffset(view->preview,&scrollX,&scrollY);
    int result=uidTimelineApply(view->preview,&view->data,&view->layout,view->part==UID_TIMELINE_SELECTION);
    if (!result && (scrollX || scrollY)) result=xuiTimeLineViewSetOffset(view->preview,scrollX,scrollY);
    if (!result && reveal) revealRow(view);
    return result;
}

static void previewStatus(xide_form_timeline_view *view,int result)
{
    if (result==XUI_ERROR_OUT_OF_MEMORY && view->part==UID_TIMELINE_SELECTION)
        status(view,"选中的帧太多，请缩小选区或先移除其他选区。");
    else if (result) status(view,"无法刷新时间轴预览。");
    else if (!view->data.parts[UID_TIMELINE_LAYERS].count && view->part!=UID_TIMELINE_LAYERS && view->part!=UID_TIMELINE_MENUS)
        status(view,"请先在图层表单中添加图层。");
    else status(view,"");
}

static void formatRow(xide_form_timeline_view *view,const uid_timeline_row *row,char text[256])
{
    if (view->part==UID_TIMELINE_LAYERS) {
        snprintf(text,256,"%.*s%s%s",XUI_TIMELINE_NAME_CAPACITY-1,row->text,row->visible ? "" : "  · 隐藏",row->locked ? "  · 锁定" : "");
        return;
    }
    if (view->part==UID_TIMELINE_MENUS) {
        for (int i=0;i<UID_TIMELINE_MENU_COUNT;++i)
            if (uidTimelineMenu[i].command==row->id) { snprintf(text,256,"%s",uidTimelineMenu[i].name); return; }
        text[0]=0;
        return;
    }
    int layer=uidTimelineLayerIndex(&view->data,row->layer);
    int last=uidTimelineLayerIndex(&view->data,row->end_layer);
    const uid_timeline_rows *layers=&view->data.parts[UID_TIMELINE_LAYERS];
    const char *name=layer<0 ? "缺少图层" : layers->items[layer].text;
    const char *end=last<0 ? "缺少图层" : layers->items[last].text;
    if (view->part==UID_TIMELINE_FRAMES) snprintf(text,256,"%.*s  ·  %d  ·  %s",XUI_TIMELINE_NAME_CAPACITY-1,name,row->start,frameTypes[row->type]);
    else if (view->part==UID_TIMELINE_SPANS) snprintf(text,256,"%.*s  ·  %d–%d  ·  %s",XUI_TIMELINE_NAME_CAPACITY-1,name,row->start,row->end,spanTypes[row->type]);
    else snprintf(text,256,"%.*s %d → %.*s %d%s",XUI_TIMELINE_NAME_CAPACITY-1,name,row->start,XUI_TIMELINE_NAME_CAPACITY-1,end,row->end,row->selected ? "" : "  · 移除");
}

static void fillFields(xide_form_timeline_view *view)
{
    int hasItem=view->index>=0;
    const uid_timeline_row empty=uidTimelineDefaultRow(view->part);
    const uid_timeline_row *row=hasItem ? &view->data.parts[view->part].items[view->index] : &empty;
    view->syncing=1;
    for (int i=0;i<FIELD_COUNT;++i)
        if (view->fields[i]) (void)xuiWidgetSetEnabled(view->fields[i],hasItem);
    if (view->fields[TITLE]) (void)xuiInputSetText(view->fields[TITLE],row->text);
    if (view->fields[CUSTOM]) (void)xuiInputSetText(view->fields[CUSTOM],row->custom);
    if (view->fields[LAYER]) (void)xuiComboBoxSetSelected(view->fields[LAYER],uidTimelineLayerIndex(&view->data,row->layer));
    if (view->fields[END_LAYER]) (void)xuiComboBoxSetSelected(view->fields[END_LAYER],uidTimelineLayerIndex(&view->data,row->end_layer));
    if (view->fields[TYPE]) (void)xuiComboBoxSetSelected(view->fields[TYPE],row->type);
    if (view->fields[VISIBLE]) (void)xuiCheckBoxSetChecked(view->fields[VISIBLE],row->visible);
    if (view->fields[LOCKED]) (void)xuiCheckBoxSetChecked(view->fields[LOCKED],row->locked);
    if (view->fields[SELECTED]) (void)xuiCheckBoxSetChecked(view->fields[SELECTED],row->selected);
    if (view->fields[COLOR]) {
        (void)xuiCheckBoxSetChecked(view->chooseColor,row->has_color);
        (void)xuiWidgetSetEnabled(view->chooseColor,hasItem);
        (void)xuiWidgetSetEnabled(view->fields[COLOR],hasItem && row->has_color);
        (void)xuiColorPickerSetColor(view->fields[COLOR],row->color);
    }
    const int numberFields[]={START,END,HEIGHT};
    for (int i=0;i<3;++i) {
        int field=numberFields[i];
        if (!view->fields[field]) continue;
        char value[32];
        if (field==HEIGHT) snprintf(value,sizeof(value),"%.9g",row->height);
        else snprintf(value,sizeof(value),"%d",field==START ? row->start : row->end);
        (void)xuiInputSetText(view->fields[field],hasItem ? value : "");
    }
    view->syncing=0;
}

static void refresh(xide_form_timeline_view *view,int reveal)
{
    const uid_timeline_rows *rows=&view->data.parts[view->part];
    size_t count=(size_t)rows->count;
    typedef struct { char text[256]; } row_label;
    row_label *labels=count ? calloc(count,sizeof(*labels)) : NULL;
    const char **entries=count ? calloc(count,sizeof(*entries)) : NULL;
    if (count && (!labels || !entries)) { free(labels); free(entries); status(view,"无法显示时间轴条目。"); return; }
    for (int i=0;i<rows->count;++i) {
        formatRow(view,&rows->items[i],labels[i].text);
        entries[i]=labels[i].text;
    }
    view->syncing=1;
    float scroll=xuiListViewGetScroll(view->list);
    int result=xuiListViewSetItems(view->list,entries,rows->count);
    if (!result) result=xuiListViewSetSelected(view->list,view->index);
    if (!result && scroll>0) result=xuiListViewSetScroll(view->list,scroll);
    if (!result && reveal && view->index>=0) (void)xuiListViewEnsureVisible(view->list,view->index);
    view->syncing=0;
    free(entries);
    free(labels);
    fillFields(view);
    if (view->part!=UID_TIMELINE_MENUS) {
        int add=rows->count<uidTimelinePartLimit(view->part) &&
            (view->part==UID_TIMELINE_LAYERS || view->data.parts[UID_TIMELINE_LAYERS].count>0);
        (void)xuiWidgetSetEnabled(view->actions[ADD],add);
        (void)xuiWidgetSetEnabled(view->actions[REMOVE],view->index>=0);
        (void)xuiWidgetSetEnabled(view->actions[UP],view->index>0);
        (void)xuiWidgetSetEnabled(view->actions[DOWN],view->index>=0 && view->index+1<rows->count);
    }
    if (!result) result=previewData(view,reveal);
    previewStatus(view,result);
}

static void selectRow(xui_widget widget,int index,void *user)
{
    xide_form_timeline_view *view=user;
    if (view->syncing || index<0 || index>=view->data.parts[view->part].count || index==view->index) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->index);
        view->syncing=0;
        return;
    }
    view->index=index;
    refresh(view,1);
}

static int selectPreviewRow(xui_widget widget,const xui_event_t *event,void *user)
{
    (void)widget;
    if (event->iPhase!=XUI_EVENT_PHASE_CAPTURE || event->iButton!=XUI_POINTER_BUTTON_LEFT || event->iModifiers)
        return XUI_OK;
    xide_form_timeline_view *view=user;
    xui_rect_t bounds=xuiWidgetGetWorldRect(view->preview);
    uid_timeline_target target;
    if (!uidTimelineTargetAt(view->preview,event->fX-bounds.fX,event->fY-bounds.fY,&target)) return XUI_OK;
    int row=uidTimelineTargetRow(&view->data,view->part,&target);
    if (row<0) return XUI_OK;
    selectRow(view->list,row,view);
    return XUI_EVENT_DISPATCH_STOP;
}

static void changeColorOverride(xui_widget widget,int checked,void *user)
{
    (void)widget;
    xide_form_timeline_view *view=user;
    if (!view->syncing) (void)xuiWidgetSetEnabled(view->fields[COLOR],checked);
}

static int addRow(xide_form_timeline_view *view)
{
    uid_timeline_rows *layers=&view->data.parts[UID_TIMELINE_LAYERS];
    uid_timeline_row row=uidTimelineDefaultRow(view->part);
    if (view->part==UID_TIMELINE_LAYERS) {
        for (row.id=1;uidTimelineLayerIndex(&view->data,row.id)>=0;++row.id) {}
        snprintf(row.text,sizeof(row.text),"图层 %d",row.id);
    } else if (layers->count) {
        row.layer=row.end_layer=layers->items[0].id;
        row.start=row.end=view->layout.current;
        if (view->part==UID_TIMELINE_SPANS) {
            row.type=XUI_TIMELINE_SPAN_MOTION;
            snprintf(row.text,sizeof(row.text),"新区段");
        }
    } else return UID_INVALID;
    uid_timeline_rows *rows=&view->data.parts[view->part];
    int result=uidTimelineRowAppend(rows,view->part,row);
    if (!result) view->index=rows->count-1;
    return result;
}

static void removeRow(xide_form_timeline_view *view)
{
    uid_timeline_rows *rows=&view->data.parts[view->part];
    int index=view->index;
    int layer=rows->items[index].id;
    --rows->count;
    memmove(rows->items+index,rows->items+index+1,(size_t)(rows->count-index)*sizeof(*rows->items));
    if (view->index>=rows->count) view->index=rows->count-1;
    if (view->part!=UID_TIMELINE_LAYERS) return;
    for (int part=UID_TIMELINE_FRAMES;part<=UID_TIMELINE_SELECTION;++part) {
        uid_timeline_rows *associated=&view->data.parts[part];
        int kept=0;
        for (int i=0;i<associated->count;++i) {
            const uid_timeline_row *row=&associated->items[i];
            if (row->layer==layer || (part==UID_TIMELINE_SELECTION && row->end_layer==layer)) continue;
            if (kept!=i) associated->items[kept]=*row;
            ++kept;
        }
        if (kept!=associated->count) { view->changes|=1u<<part; associated->count=kept; }
    }
}

static void apply(xide_form_timeline_view *view)
{
    if (!uidAcceptResult(view->doc,view->docId,view->revision)) {
        status(view,"窗体已更新，请重新打开时间轴表单。");
        return;
    }
    int result=previewData(view,0);
    if (result) { previewStatus(view,result); return; }
    unsigned changes=view->changes;
    char *json=NULL;
    result=uidTimelineWrite(&view->data.parts[view->part],view->part,&json);
    if (!result && !strcmp(json,view->initialPart)) changes&=~(1u<<view->part);
    uidFree(json);
    if (!result && changes) result=uidTimelineStoreParts(view->doc,view->id,&view->data,changes);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法保存时间轴修改。");
}

static void action(xui_widget widget,void *user)
{
    xide_form_timeline_view *view=user;
    int button=0;
    while (button<ACTION_COUNT && view->actions[button]!=widget) ++button;
    if (button==ACTION_COUNT) return;
    if (button==CANCEL) { (void)xideDialogSetOpen(view->window,0); return; }
    if (button!=REMOVE && !collect(view)) return;
    if (button==APPLY) { apply(view); return; }
    if (button==ADD) {
        if (addRow(view)) { status(view,"无法添加时间轴条目。"); return; }
    } else if (button==REMOVE && view->index>=0) removeRow(view);
    else if ((button==UP || button==DOWN) && view->index>=0) {
        uid_timeline_rows *rows=&view->data.parts[view->part];
        int from=view->index,next=from+(button==UP ? -1 : 1);
        if (next<0 || next>=rows->count) return;
        uid_timeline_row row=rows->items[from];
        rows->items[from]=rows->items[next];
        rows->items[next]=row;
        view->index=next;
    }
    refresh(view,1);
}

#define TRY(call) do { int result=(call); if (result) return result; } while (0)

static int addField(xide_form_timeline_view *view,int field,const char *title)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    xui_widget widget=view->fields[field];
    TRY(xuiWidgetSetAccessibleName(widget,title));
    TRY(xuiWidgetSetSizeMode(widget,XUI_SIZE_FILL,XUI_SIZE_FILL));
    TRY(xuiWidgetCreate(context,&view->groups[field]));
    xui_widget group=view->groups[field];
    TRY(xuiWidgetSetLayoutType(group,XUI_LAYOUT_ROW));
    TRY(xuiWidgetSetSizeMode(group,XUI_SIZE_FILL,XUI_SIZE_FIXED));
    TRY(xuiWidgetSetPreferredSize(group,(xui_vec2_t){0,xideUiHeight(view->app,30)}));
    if (field!=VISIBLE && field!=LOCKED && field!=SELECTED && field!=COLOR) {
        xui_label_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=title};
        TRY(xuiLabelCreate(context,&view->labels[field],&desc));
        xui_widget label=view->labels[field];
        TRY(xuiWidgetSetSizeMode(label,XUI_SIZE_FIXED,XUI_SIZE_FILL));
        TRY(xuiWidgetSetPreferredSize(label,(xui_vec2_t){xideUiHeight(view->app,101),0}));
        TRY(xuiWidgetAddChild(group,label));
    }
    if (field==COLOR) {
        TRY(xuiWidgetSetSizeMode(view->chooseColor,XUI_SIZE_FIXED,XUI_SIZE_FILL));
        TRY(xuiWidgetSetPreferredSize(view->chooseColor,(xui_vec2_t){xideUiHeight(view->app,101),0}));
        TRY(xuiWidgetAddChild(group,view->chooseColor));
    }
    TRY(xuiWidgetAddChild(group,widget));
    return xuiWidgetAddChild(view->details,group);
}

static int addCheck(xide_form_timeline_view *view,int field,const char *label)
{
    xui_checkbox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=label,
        .fIndicatorSize=16,.fGap=8,.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(view->app->context,&view->fields[field],&desc));
    return addField(view,field,label);
}

static int addColor(xide_form_timeline_view *view)
{
    xui_checkbox_desc_t choice={.iSize=sizeof(choice),.pFont=view->app->uiFont,.sText="指定颜色",
        .fIndicatorSize=16,.fGap=8,.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(view->app->context,&view->chooseColor,&choice));
    TRY(xuiCheckBoxSetChange(view->chooseColor,changeColorOverride,view));
    xui_color_picker_desc_t color={.iSize=sizeof(color),.pFont=view->app->uiFont,.bAlphaEnabled=1};
    TRY(xuiColorPickerCreate(view->app->context,&view->fields[COLOR],&color));
    return addField(view,COLOR,"颜色");
}

static int addText(xide_form_timeline_view *view,int field,const char *label,const char *placeholder)
{
    xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sPlaceholder=placeholder};
    TRY(xuiInputCreate(view->app->context,&view->fields[field],&desc));
    return addField(view,field,label);
}

static int addChoice(xide_form_timeline_view *view,int field,const char *label,const char *const *items,int count)
{
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.iSelected=-1};
    TRY(xuiComboBoxCreate(view->app->context,&view->fields[field],&desc));
    if (count) TRY(xuiComboBoxSetItems(view->fields[field],(const char**)items,count));
    return addField(view,field,label);
}

static int buildFields(xide_form_timeline_view *view)
{
    int part=view->part;
    if (part==UID_TIMELINE_MENUS)
        return addText(view,TITLE,"菜单文字","留空使用默认文字");
    if (part==UID_TIMELINE_LAYERS) {
        TRY(addText(view,TITLE,"图层名称",NULL));
        TRY(addText(view,HEIGHT,"图层行高","0 表示默认"));
        TRY(addCheck(view,VISIBLE,"图层可见"));
        TRY(addCheck(view,LOCKED,"锁定图层"));
        return addColor(view);
    }
    TRY(addChoice(view,LAYER,part==UID_TIMELINE_SELECTION ? "起始图层" : "所属图层",NULL,0));
    TRY(addText(view,START,part==UID_TIMELINE_FRAMES ? "帧号" : "起始帧",NULL));
    if (part==UID_TIMELINE_FRAMES) return addChoice(view,TYPE,"帧类型",frameTypes,4);
    if (part==UID_TIMELINE_SELECTION) TRY(addChoice(view,END_LAYER,"结束图层",NULL,0));
    TRY(addText(view,END,"结束帧",NULL));
    if (part==UID_TIMELINE_SELECTION) return addCheck(view,SELECTED,"加入选区（取消勾选时移除）");
    TRY(addChoice(view,TYPE,"区段类型",spanTypes,6));
    TRY(addText(view,TITLE,"区段标签",NULL));
    TRY(addText(view,CUSTOM,"自定义类型",NULL));
    return addColor(view);
}

static int build(xide_form_timeline_view *view)
{
    const char *const titles[]={"时间轴图层","时间轴帧","时间轴区段","时间轴选区","时间轴右键菜单"};
    xide_app *app=view->app;
    xui_context context=app->context;
    xui_font font=app->uiFont;
    TRY(xideDialogCreate(app,&view->window,titles[view->part],842,648,16));
    TRY(xideDialogFormBegin(view->window,752,588));
    TRY(uidTimelineCreate(context,font,&view->preview));
    TRY(xuiWidgetSetAccessibleName(view->preview,"原生时间轴预览"));
    if (view->part<=UID_TIMELINE_SPANS) {
        /* Capture preview clicks before the timeline and its scroll children handle them. */
        TRY(xuiWidgetCreate(context,&view->previewHost));
        TRY(xuiWidgetSetLayoutType(view->previewHost,XUI_LAYOUT_COLUMN));
        TRY(xuiWidgetAddChild(view->previewHost,view->preview));
        TRY(xuiWidgetSetSizeMode(view->preview,XUI_SIZE_FILL,XUI_SIZE_FILL));
        TRY(xuiWidgetSetEventHandler(view->previewHost,XUI_EVENT_POINTER_DOWN,selectPreviewRow,view));
    }
    TRY(xideDialogFormBlock(view->window,view->previewHost ? view->previewHost : view->preview,208,1));
    TRY(xuiListViewCreate(context,&view->list,NULL));
    if (font) TRY(xuiListViewSetFont(view->list,font));
    TRY(xuiWidgetSetAccessibleName(view->list,"时间轴条目"));
    TRY(xuiListViewSetSelect(view->list,selectRow,view));
    TRY(xuiWidgetCreate(context,&view->details));
    TRY(xuiWidgetSetLayoutType(view->details,XUI_LAYOUT_COLUMN));
    TRY(buildFields(view));
    const xui_widget panes[]={view->list,view->details};
    TRY(xideDialogFormRow(view->window,panes,2,226,1));
    const char *const add[]={"添加图层","添加帧","添加区段","添加选区",""};
    const char *const buttons[]={add[view->part],view->part==UID_TIMELINE_LAYERS ? "删除图层及其内容" : "删除",
        "上移","下移","预览修改","取消","应用"};
    for (int i=0;i<ACTION_COUNT;++i) {
        if (view->part==UID_TIMELINE_MENUS && i<PREVIEW) continue;
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=buttons[i]};
        TRY(xuiButtonCreate(context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],action,view));
    }
    if (view->part!=UID_TIMELINE_MENUS) TRY(xideDialogFormRow(view->window,view->actions,4,30,0));
    TRY(xideDialogFormRow(view->window,view->actions+PREVIEW,1,30,0));
    xui_label_desc_t desc={.iSize=sizeof(desc),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&desc));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

static int prepareControls(xide_form_timeline_view *view)
{
    if (view->part==UID_TIMELINE_MENUS) {
        uid_timeline_rows *rows=&view->data.parts[UID_TIMELINE_MENUS];
        uid_timeline_rows ordered={0};
        int result=UID_OK;
        for (int i=0;!result && i<UID_TIMELINE_MENU_COUNT;++i) {
            uid_timeline_row row={.id=uidTimelineMenu[i].command};
            for (int j=0;j<rows->count;++j) if (rows->items[j].id==row.id) { row=rows->items[j]; break; }
            result=uidTimelineRowAppend(&ordered,UID_TIMELINE_MENUS,row);
        }
        if (result) { uidTimelineRowsClear(&ordered); return result; }
        uidTimelineRowsClear(rows);
        *rows=ordered;
    }
    if (view->fields[LAYER]) {
        const uid_timeline_rows *layers=&view->data.parts[UID_TIMELINE_LAYERS];
        const char *options[XUI_TIMELINE_LAYER_CAPACITY];
        for (int i=0;i<layers->count;++i) options[i]=layers->items[i].text;
        int result=xuiComboBoxSetItems(view->fields[LAYER],options,layers->count);
        if (!result && view->fields[END_LAYER])
            result=xuiComboBoxSetItems(view->fields[END_LAYER],options,layers->count);
        if (result) return result;
    }
    return UID_OK;
}

int xideFormTimelineViewOpen(xide_form_timeline_view **owner,xide_app *app,uid_document *doc,
                             uid_id id,int part,xui_widget focus,const uid_timeline_target *target)
{
    xide_form_timeline_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->part=part;
        if (build(view)!=XUI_OK) { xideFormTimelineViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormTimelineViewIsOpen(view)) return UID_BUSY;
    uidTimelineDataClear(&view->data);
    int result=uidTimelineReadData(doc,id,&view->data);
    if (result) return result;
    view->doc=doc;
    view->id=id;
    view->docId=uidDocumentId(doc);
    view->revision=uidDocumentRevision(doc);
    view->changes=1u<<part;
    view->layout=uidTimelineLayout(doc,id,1);
    result=prepareControls(view);
    uidFree(view->initialPart);
    view->initialPart=NULL;
    if (!result) result=uidTimelineWrite(&view->data.parts[part],part,&view->initialPart);
    if (result) return result;
    uid_timeline_rows *rows=&view->data.parts[part];
    view->index=rows->count ? 0 : -1;
    if (target) {
        view->index=uidTimelineTargetRow(&view->data,part,target);
        const uid_timeline_rows *layers=&view->data.parts[UID_TIMELINE_LAYERS];
        if (view->index<0 && part==UID_TIMELINE_FRAMES && target->layer>=0 && target->layer<layers->count &&
            target->frame>=0 && target->frame<view->layout.frame_count) {
            uid_timeline_row row=uidTimelineDefaultRow(part);
            row.layer=layers->items[target->layer].id;
            row.start=target->frame;
            result=uidTimelineRowAppend(rows,part,row);
            if (result) return result;
            view->index=rows->count-1;
        }
        if (view->index<0) return UID_NOT_FOUND;
    }
    (void)xuiTimeLineViewSetOffset(view->preview,0,0);
    refresh(view,0);
    (void)xideDialogSetFocusRestore(view->window,focus);
    result=xideDialogSetOpen(view->window,1);
    if (!result && target) {
        (void)xuiListViewEnsureVisible(view->list,view->index);
        revealRow(view);
    }
    return result;
}

int xideFormTimelineViewIsOpen(const xide_form_timeline_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

static void destroyOrphan(xui_widget widget)
{
    if (widget && !xuiWidgetGetParent(widget)) (void)xuiWidgetDestroy(widget);
}

void xideFormTimelineViewDestroy(xide_form_timeline_view *view)
{
    if (!view) return;
    destroyOrphan(view->chooseColor);
    for (int i=0;i<FIELD_COUNT;++i) {
        destroyOrphan(view->fields[i]);
        destroyOrphan(view->labels[i]);
        destroyOrphan(view->groups[i]);
    }
    for (int i=0;i<ACTION_COUNT;++i) destroyOrphan(view->actions[i]);
    destroyOrphan(view->details);
    destroyOrphan(view->list);
    destroyOrphan(view->preview);
    destroyOrphan(view->previewHost);
    destroyOrphan(view->status);
    if (view->window) xideDialogDestroy(view->window);
    uidTimelineDataClear(&view->data);
    uidFree(view->initialPart);
    free(view);
}
