#include "ui/form_common_view.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "platform/path.h"
#include "xrt.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { FONT=UID_COMMON_CACHE+1, TOOLTIP, ADD, REMOVE, BROWSE, UPDATE, CANCEL, APPLY, BUTTONS };
enum { TIP_TEXT, TIP_ANCHOR, TIP_FOLLOW, TIP_DELAY, TIP_OFFSET_X, TIP_OFFSET_Y, TIP_CUSTOM,
       TIP_X, TIP_Y, TIP_WIDTH, TIP_HEIGHT, TIP_FIELDS };
static const char *const tooltip_keys[TIP_FIELDS]={
    "common.tooltipText","common.tooltipAnchor","common.tooltipFollowCursor","common.tooltipDelay",
    "common.tooltipOffsetX","common.tooltipOffsetY","common.tooltipCustomAnchor",
    "common.tooltipAnchorX","common.tooltipAnchorY","common.tooltipAnchorW","common.tooltipAnchorH"
};
static const char *style_types[]={"空值","整数","小数","颜色","布尔值","文字","样式标记"};
static const char *font_types[]={"自动识别","TTF","XRF"};
static const char *flag_names[]={"布局","样式","缓存","绘制","控件树"};
static const char *flag_keys[]={"layout","style","cache","render","tree"};

typedef struct tooltip_anchor_drag {
    uint64_t pointer;
    int pointer_type, active, moved, x, y;
    xui_rect_t rect;
} tooltip_anchor_drag;

struct xide_form_common_view {
    xide_app *app;
    uid_document *doc;
    uid_id node;
    uint64_t identity,revision;
    const char *key;
    char *directory,*initialRows;
    int kind,selected,syncing,textReady;
    int cacheCount;
    uint32_t cacheIds[UID_COMMON_ROW_LIMIT];
    uid_common_rows rows;
    xui_file_dialog picker;
    xui_font font;
    tooltip_anchor_drag anchor_drag;
    xui_widget window,status,list,grid,types,source,name,size,preview,anchor_guide,buttons[BUTTONS];
};

static void message(xide_form_common_view *v,const char *text)
{
    (void)xuiLabelSetText(v->status,text);
    xgeRenderRequest();
}

static const char *field_value(xide_form_common_view *v,const char *key)
{
    const char *text=xuiPropertyGridGetValue(v->grid,xuiPropertyGridFindProperty(v->grid,key));
    return text ? text : "";
}

static int flag(const char *text)
{
    return !strcmp(text,"1") || !_stricmp(text,"true") || !_stricmp(text,"yes");
}

static int read_number(const char *text,double *number)
{
    char *end;
    *number=strtod(text,&end);
    return end!=text && !*end && isfinite(*number);
}

static int text_style(int type)
{
    return type==XUI_STYLE_VALUE_STRING || type==XUI_STYLE_VALUE_TOKEN;
}

static int tooltip_values(xide_form_common_view *v,uid_value values[TIP_FIELDS])
{
    const char *text=xuiTextEditGetText(v->source);
    int anchor=xuiComboBoxGetSelected(v->types);
    if (!text || anchor<XUI_TOOLTIP_ANCHOR_WIDGET_BOTTOM || anchor>XUI_TOOLTIP_ANCHOR_CURSOR) return 0;
    values[TIP_TEXT]=uidString(text);
    values[TIP_ANCHOR]=uidNumber(anchor);
    for (int i=TIP_FOLLOW;i<TIP_FIELDS;++i) {
        const char *value=field_value(v,tooltip_keys[i]);
        if (i==TIP_FOLLOW || i==TIP_CUSTOM) values[i]=uidBool(flag(value));
        else {
            double number;
            if (!read_number(value,&number)) return 0;
            values[i]=uidNumber(number);
        }
    }
    return 1;
}

static xui_rect_t tooltip_rect(const uid_value values[TIP_FIELDS])
{
    const double limit=262144;
    return (xui_rect_t){
        (int)lround(fmax(-limit,fmin(limit,values[TIP_X].number))),
        (int)lround(fmax(-limit,fmin(limit,values[TIP_Y].number))),
        (int)lround(fmax(0,fmin(limit,values[TIP_WIDTH].number))),
        (int)lround(fmax(0,fmin(limit,values[TIP_HEIGHT].number)))};
}

static int tooltip_preview(xui_context context,xui_widget widget,xui_tooltip_reply_t *reply,void *user)
{
    (void)context;
    xide_form_common_view *v=user;
    uid_value values[TIP_FIELDS];
    if (v->anchor_drag.active || !tooltip_values(v,values) || !*values[TIP_TEXT].text) return XUI_OK;
    xui_tooltip_placement_t tip=xuiTooltipPlacementDefault();
    tip.iAnchor=(int)values[TIP_ANCHOR].number;
    tip.bFollowCursor=values[TIP_FOLLOW].number!=0;
    tip.bCustomAnchorRect=values[TIP_CUSTOM].number!=0;
    tip.fDelay=(float)values[TIP_DELAY].number;
    tip.fOffsetX=(float)values[TIP_OFFSET_X].number;
    tip.fOffsetY=(float)values[TIP_OFFSET_Y].number;
    if (tip.bCustomAnchorRect) {
        xui_rect_t sample=xuiWidgetGetWorldRect(widget);
        tip.tAnchorRect=tooltip_rect(values);
        tip.tAnchorRect.fX+=sample.fX;
        tip.tAnchorRect.fY+=sample.fY;
    }
    return xuiTooltipReplySetText(reply,(xstrview){values[TIP_TEXT].text,strlen(values[TIP_TEXT].text)},&tip);
}

static void refresh_tooltip_anchor(xide_form_common_view *v)
{
    (void)xuiWidgetInvalidate(v->anchor_guide,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
    xgeRenderRequest();
}

static void tooltip_setting_changed(xui_widget widget,int index,const char *key,const char *text,int type,void *user)
{
    (void)widget; (void)index; (void)key; (void)text; (void)type;
    refresh_tooltip_anchor(user);
}

static int paint_tooltip_anchor(xui_widget widget,xui_draw_context draw,uint32_t state,void *user)
{
    (void)state;
    xide_form_common_view *v=user;
    uid_value values[TIP_FIELDS];
    if (!tooltip_values(v,values) || !values[TIP_CUSTOM].number) return XUI_OK;
    int drafting=v->anchor_drag.active && v->anchor_drag.moved;
    xui_rect_t rect=drafting ? v->anchor_drag.rect : tooltip_rect(values);
    xui_rect_t origin=xuiWidgetGetWorldRect(widget), sample=xuiWidgetGetWorldRect(v->preview);
    rect.fX+=sample.fX-origin.fX;
    rect.fY+=sample.fY-origin.fY;
    xui_proxy proxy=&v->app->proxy;
    uint32_t color=drafting ? 0xC87929FFu : 0x1974D2FFu;
    if (rect.fW>0 && rect.fH>0) return proxy->drawRectStroke(proxy,draw,rect,2,color);
    return proxy->drawRectFill(proxy,draw,(xui_rect_t){rect.fX-2,rect.fY-2,4,4},color);
}

static int layout_tooltip_sample(xui_widget widget,xui_rect_t content,void *user)
{
    xide_form_common_view *v=user;
    int result=xuiWidgetArrangeChild(widget,v->preview,(xui_rect_t){content.fX+42,content.fY+78,170,52});
    return result ? result : xuiWidgetArrangeChild(widget,v->anchor_guide,content);
}

static void stop_tooltip_drag(xide_form_common_view *v)
{
    tooltip_anchor_drag *drag=&v->anchor_drag;
    if (!drag->active) return;
    drag->active=0;
    (void)xuiReleasePointerCaptureEx(v->app->context,drag->pointer,drag->pointer_type,v->list);
    refresh_tooltip_anchor(v);
}

static int cancel_tooltip_drag(xui_widget widget,const xui_event_t *event,void *user)
{
    (void)widget;
    xide_form_common_view *v=user;
    if (!v->anchor_drag.active || event->iKey!=XUI_KEY_ESCAPE) return XUI_OK;
    stop_tooltip_drag(v);
    return XUI_EVENT_DISPATCH_STOP;
}

static int draw_tooltip_anchor(xui_widget widget,const xui_event_t *event,void *user)
{
    xide_form_common_view *v=user;
    tooltip_anchor_drag *drag=&v->anchor_drag;
    if (event->iPhase==XUI_EVENT_PHASE_BUBBLE) return XUI_OK;
    if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) {
        if (drag->active && drag->pointer==event->iPointerId && drag->pointer_type==event->iPointerType)
            stop_tooltip_drag(v);
        return XUI_OK;
    }
    xui_rect_t preview=xuiWidgetGetWorldRect(widget), sample=xuiWidgetGetWorldRect(v->preview);
    int x=(int)fmaxf(preview.fX,fminf(event->fX,preview.fX+preview.fW))-sample.fX;
    int y=(int)fmaxf(preview.fY,fminf(event->fY,preview.fY+preview.fH))-sample.fY;
    if (event->iType==XUI_EVENT_POINTER_DOWN) {
        if (event->iButton!=XUI_POINTER_BUTTON_LEFT || drag->active ||
            !flag(field_value(v,tooltip_keys[TIP_CUSTOM]))) return XUI_OK;
        if (xuiPropertyGridIsEditing(v->grid) && xuiPropertyGridEndEdit(v->grid,1)<=0)
            return XUI_EVENT_DISPATCH_STOP;
        if (xuiSetFocusWidget(v->app->context,v->preview)!=XUI_OK ||
            xuiSetPointerCaptureEx(v->app->context,event->iPointerId,event->iPointerType,widget)!=XUI_OK)
            return XUI_EVENT_DISPATCH_STOP;
        *drag=(tooltip_anchor_drag){.active=1,.pointer=event->iPointerId,.pointer_type=event->iPointerType,.x=x,.y=y};
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (!drag->active || drag->pointer!=event->iPointerId || drag->pointer_type!=event->iPointerType ||
        (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT)) return XUI_OK;
    int width=abs(x-drag->x), height=abs(y-drag->y);
    if (width>=3 || height>=3) drag->moved=1;
    drag->rect=(xui_rect_t){x<drag->x ? x : drag->x,y<drag->y ? y : drag->y,
        width ? width : 1,height ? height : 1};
    if (event->iType==XUI_EVENT_POINTER_UP) {
        xui_rect_t rect=drag->moved ? drag->rect : (xui_rect_t){drag->x,drag->y,0,0};
        const int coordinates[]={rect.fX,rect.fY,rect.fW,rect.fH};
        int fields=drag->moved ? 4 : 2;
        stop_tooltip_drag(v);
        for (int i=0;i<fields;++i) {
            int property=xuiPropertyGridFindProperty(v->grid,tooltip_keys[TIP_X+i]);
            if (xuiPropertyGridSetInt(v->grid,property,coordinates[i])!=XUI_OK) {
                message(v,"无法更新锚定矩形。");
                break;
            }
        }
    }
    refresh_tooltip_anchor(v);
    return XUI_EVENT_DISPATCH_STOP;
}

static int collect(xide_form_common_view *v)
{
    if (v->selected<0) return 1;
    if (xuiPropertyGridIsEditing(v->grid) && xuiPropertyGridEndEdit(v->grid,1)<=0) return 0;
    uid_common_row *row=&v->rows.items[v->selected];
    uid_common_row next={.type=row->type};
    if (v->kind==UID_COMMON_CACHE) {
        double index;
        if (!read_number(field_value(v,"index"),&index) || index<0 || index>=INT_MAX ||
            trunc(index)!=index || !read_number(field_value(v,"id"),&next.number) ||
            next.number<0 || next.number>UINT32_MAX || trunc(next.number)!=next.number) return 0;
        next.index=(int)index;
    } else {
        const char *name=field_value(v,"name");
        if (!*name || strlen(name)>63) return 0;
        if (v->kind==UID_COMMON_CLASSES && strpbrk(name,",; \r\n\t")) return 0;
        const char *text=field_value(v,"value");
        if (v->kind==UID_COMMON_STYLES) {
            if (text_style(next.type)) {
                const char *value=v->textReady ? xuiTextEditGetText(v->source) : NULL;
                if (!value || !(next.text=_strdup(value))) return 0;
            } else if (next.type==XUI_STYLE_VALUE_BOOL) next.number=flag(text);
            else if (next.type==XUI_STYLE_VALUE_COLOR) {
                uint32_t rgba;
                if (!uidCommonParseColor(text,&rgba)) return 0;
                next.number=rgba;
            } else if (next.type!=XUI_STYLE_VALUE_NONE) {
                if (!read_number(text,&next.number)) return 0;
                if (next.type==XUI_STYLE_VALUE_INT &&
                    (next.number<INT32_MIN || next.number>INT32_MAX || trunc(next.number)!=next.number)) return 0;
            }
            for (int i=0;i<5;++i) if (flag(field_value(v,flag_keys[i]))) next.flags|=1u<<i;
        }
        if (!(next.name=_strdup(name))) { free(next.text); return 0; }
    }
    free(row->name);
    free(row->text);
    *row=next;
    return 1;
}

static void field(xide_form_common_view *v,int category,const char *key,const char *label,const char *value,int type)
{
    xui_property_desc_t desc={.sId=key,.sName=label,.sValue=value,.sDefaultValue=value,.iType=type};
    int index=xuiPropertyGridAddProperty(v->grid,category,&desc);
    if (index>=0 && type==XUI_TABLE_CELL_TYPE_COLOR)
        (void)uidCommonConfigureRgba(v->grid,index);
}

static void reload(xide_form_common_view *v)
{
    v->syncing=1;
    char slots[UID_COMMON_ROW_LIMIT][44];
    const char *names[UID_COMMON_ROW_LIMIT];
    for (int i=0;i<v->rows.count;++i) {
        const uid_common_row *row=&v->rows.items[i];
        if (v->kind==UID_COMMON_CACHE) {
            snprintf(slots[i],sizeof(slots[i]),"槽位 %d · %.0f",row->index,row->number);
            names[i]=slots[i];
        } else names[i]=row->name;
    }
    (void)xuiListViewSetItems(v->list,names,v->rows.count);
    (void)xuiListViewSetSelected(v->list,v->selected);
    if (v->selected>=0) (void)xuiListViewEnsureVisible(v->list,v->selected);
    (void)xuiPropertyGridClear(v->grid);
    (void)xuiWidgetSetEnabled(v->buttons[REMOVE],v->selected>=0);
    (void)xuiWidgetSetEnabled(v->buttons[ADD],v->rows.count<UID_COMMON_ROW_LIMIT);
    if (v->types) (void)xuiWidgetSetEnabled(v->types,v->selected>=0);
    if (v->kind==UID_COMMON_STYLES) {
        const uid_common_row *row=v->selected>=0 ? &v->rows.items[v->selected] : NULL;
        v->textReady=row && text_style(row->type) && xuiTextEditSetText(v->source,row->text)==XUI_OK;
        (void)xuiWidgetSetVisible(v->source,v->textReady);
    }
    if (v->selected>=0) {
        const uid_common_row *r=&v->rows.items[v->selected];
        int category=xuiPropertyGridAddCategory(v->grid,"entry","条目",1);
        char text[64];
        if (v->kind==UID_COMMON_CACHE) {
            snprintf(text,sizeof(text),"%d",r->index);
            field(v,category,"index","槽位索引（从 0 开始）",text,XUI_TABLE_CELL_TYPE_TEXT);
            snprintf(text,sizeof(text),"%.0f",r->number);
            field(v,category,"id","状态 ID",text,XUI_TABLE_CELL_TYPE_TEXT);
        } else {
            field(v,category,"name",v->kind==UID_COMMON_CLASSES ? "类名称" : "属性名称",r->name,XUI_TABLE_CELL_TYPE_TEXT);
            if (v->kind==UID_COMMON_STYLES) {
                (void)xuiComboBoxSetSelected(v->types,r->type);
                if (r->type==XUI_STYLE_VALUE_BOOL)
                    field(v,category,"value","值",r->number ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL);
                else if (r->type==XUI_STYLE_VALUE_COLOR) {
                    snprintf(text,sizeof(text),"#%08X",(unsigned)r->number);
                    field(v,category,"value","值",text,XUI_TABLE_CELL_TYPE_COLOR);
                } else if (r->type==XUI_STYLE_VALUE_INT) {
                    snprintf(text,sizeof(text),"%.0f",r->number);
                    field(v,category,"value","值",text,XUI_TABLE_CELL_TYPE_TEXT);
                } else if (r->type==XUI_STYLE_VALUE_FLOAT) {
                    snprintf(text,sizeof(text),"%.17g",r->number);
                    field(v,category,"value","值",text,XUI_TABLE_CELL_TYPE_FLOAT);
                }
                category=xuiPropertyGridAddCategory(v->grid,"refresh","属性变更时刷新",1);
                for (int i=0;i<5;++i)
                    field(v,category,flag_keys[i],flag_names[i],r->flags&(1u<<i) ? "true" : "false",XUI_TABLE_CELL_TYPE_BOOL);
            }
        }
    }
    v->syncing=0;
    xgeRenderRequest();
}

static void select_row(xui_widget widget,int index,void *user)
{
    (void)widget;
    xide_form_common_view *v=user;
    if (v->syncing || index<0 || index==v->selected || index>=v->rows.count) return;
    if (!collect(v)) {
        v->syncing=1;
        (void)xuiListViewSetSelected(v->list,v->selected);
        v->syncing=0;
        message(v,"请检查当前条目。");
        return;
    }
    v->selected=index;
    reload(v);
}

static void selected_type(xui_widget widget,int index,int value,void *user)
{
    (void)widget; (void)value;
    xide_form_common_view *v=user;
    if (v->syncing || v->selected<0 || index<0 || index>XUI_STYLE_VALUE_TOKEN) return;
    uid_common_row *row=&v->rows.items[v->selected];
    if (row->type==index) return;
    if (!collect(v)) { reload(v); message(v,"请检查当前条目。"); return; }
    row->type=index;
    row->number=0;
    free(row->text);
    row->text=NULL;
    reload(v);
}

static void font_preview(xide_form_common_view *v)
{
    const char *path=xuiInputGetText(v->source);
    const char *name=xuiInputGetText(v->name);
    xui_font font=v->app->uiFont,new_font=NULL;
    int found=0;
    if (*path && v->app->proxy.fontLoadFile && v->app->proxy.fontDestroy) {
        char *full=xidePathResolve(v->directory,path);
        int format=xuiComboBoxGetSelected(v->types);
        const char *ext=strrchr(path,'.');
        unsigned flags=format==1 ? XUI_FONT_FORMAT_TTF : format==2 ? XUI_FONT_FORMAT_XRF :
            ext && !_stricmp(ext,".xrf") ? XUI_FONT_FORMAT_XRF : XUI_FONT_FORMAT_TTF;
        xerror *prior=xrtTakeError();
        int result=full ? v->app->proxy.fontLoadFile(&v->app->proxy,&new_font,full,
            xuiNumericInputGetValue(v->size),flags) : XUI_ERROR_INVALID_ARGUMENT;
        if (result && new_font) {
            v->app->proxy.fontDestroy(&v->app->proxy,new_font);
            new_font=NULL;
        }
        xrtErrorFree(xrtTakeError());
        xrtSetErrorTake(prior);
        free(full);
        if (new_font) { font=new_font; found=1; }
    } else if (!*path && *name) {
        xui_font registered=xuiFindFont(v->app->context,name);
        if (registered) { font=registered; found=1; }
    }
    if (xuiLabelSetFont(v->preview,font)!=XUI_OK) {
        if (new_font) v->app->proxy.fontDestroy(&v->app->proxy,new_font);
        message(v,"无法更新字体预览。");
        return;
    }
    if (v->font && v->app->proxy.fontDestroy) v->app->proxy.fontDestroy(&v->app->proxy,v->font);
    v->font=new_font;
    message(v,(*path || *name) && !found ? "未找到所选字体，当前显示默认字体。" : "");
}

static void font_size_changed(xui_widget widget,float size,void *user)
{
    (void)widget;
    (void)size;
    xide_form_common_view *v=user;
    if (xideFormCommonViewIsOpen(v) && *xuiInputGetText(v->source)) font_preview(v);
}

static void font_format_changed(xui_widget widget,int index,int value,void *user)
{
    (void)widget;
    (void)index;
    (void)value;
    xide_form_common_view *v=user;
    if (xideFormCommonViewIsOpen(v) && *xuiInputGetText(v->source)) font_preview(v);
}

static void font_source_changed(xui_widget widget,const char *text,void *user)
{
    (void)text;
    xide_form_common_view *v=user;
    if (!xideFormCommonViewIsOpen(v)) return;
    if (!*xuiInputGetText(v->source)) font_preview(v);
    else if (widget==v->source) message(v,"点击“刷新预览”以加载输入的字体文件。");
}

static void picked(xide_app *app,const char *path,void *user)
{
    (void)app;
    xide_form_common_view *v=user;
    v->picker=NULL;
    if (!path || !xideFormCommonViewIsOpen(v)) return;
    char *local=xidePathRelative(v->directory,path);
    (void)xuiInputSetText(v->source,local ? local : path);
    free(local);
    font_preview(v);
}

static int apply_draft(xide_form_common_view *v)
{
    if (v->kind==TOOLTIP) {
        if (xuiPropertyGridIsEditing(v->grid) && xuiPropertyGridEndEdit(v->grid,1)<=0) return UID_INVALID;
        uid_value values[TIP_FIELDS];
        uid_change changes[TIP_FIELDS];
        if (!tooltip_values(v,values)) return UID_INVALID;
        int count=0;
        for (int i=0;i<TIP_FIELDS;++i) {
            uid_value initial;
            int result=uidGetProperty(v->doc,v->node,tooltip_keys[i],&initial);
            if (result) return result;
            if (i==TIP_TEXT ? strcmp(values[i].text,initial.text)!=0 : values[i].number!=initial.number)
                changes[count++]=(uid_change){v->node,tooltip_keys[i],values[i]};
        }
        return count ? uidSetProperties(v->doc,changes,count) : UID_OK;
    }
    if (v->kind==FONT) {
        if (xuiNumericInputCommit(v->size)) return UID_INVALID;
        uid_change changes[]={
            {v->node,"font.path",uidString(xuiInputGetText(v->source))},
            {v->node,"font.name",uidString(xuiInputGetText(v->name))},
            {v->node,"font.size",uidNumber(xuiNumericInputGetValue(v->size))},
            {v->node,"font.format",uidNumber(xuiComboBoxGetSelected(v->types))}
        };
        int count=0;
        for (size_t i=0;i<sizeof(changes)/sizeof(*changes);++i) {
            uid_value initial;
            int result=uidGetProperty(v->doc,v->node,changes[i].property,&initial);
            if (result) return result;
            const uid_value next=changes[i].value;
            /* XUI returns the file font size as a float. Compare at the editor's precision. */
            if (next.kind==UID_STRING ? strcmp(next.text,initial.text)!=0 : next.number!=(float)initial.number)
                changes[count++]=changes[i];
        }
        return count ? uidSetProperties(v->doc,changes,count) : UID_OK;
    }
    if (!collect(v)) return UID_INVALID;
    if (v->kind==UID_COMMON_CACHE) {
        for (int i=1;i<v->rows.count;++i)
            for (int j=0;j<i;++j)
                if (v->rows.items[i].index==v->rows.items[j].index ||
                    v->rows.items[i].number==v->rows.items[j].number) return UID_CONFLICT;
    }
    char *json=NULL;
    int result=uidCommonRowsWrite(&v->rows,v->kind,&json);
    if (!result && strcmp(json,v->initialRows)) result=uidSetProperty(v->doc,v->node,v->key,uidArray(json));
    uidFree(json);
    return result;
}

static void close_view(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_common_view *v=user;
    stop_tooltip_drag(v);
    (void)xideDialogSetOpen(v->window,0);
}

static void action(xui_widget widget,void *user)
{
    xide_form_common_view *v=user;
    if (widget==v->buttons[APPLY]) {
        if (!uidAcceptResult(v->doc,v->identity,v->revision)) message(v,"窗体已变化，请重新打开属性编辑器。");
        else {
            int result=apply_draft(v);
            if (result==UID_CONFLICT && v->kind==UID_COMMON_CACHE)
                message(v,"槽位索引和已配置的状态 ID 均不能重复。");
            else if (result) message(v,"请检查名称、类型和值。");
            else close_view(widget,v);
        }
        return;
    }
    if (widget==v->buttons[BROWSE]) {
        const char *path=xuiInputGetText(v->source);
        char *initial=*path ? xidePathResolve(v->directory,path) : NULL;
        if (xideFileDialogChoose(v->app,v->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择字体",
            "字体文件|*.ttf;*.xrf|TTF|*.ttf|XRF|*.xrf",initial ? initial : v->directory,NULL,picked,v))
            v->picker=xideFileDialogCurrent(v->app);
        free(initial);
        return;
    }
    if (widget==v->buttons[UPDATE]) {
        if (xuiNumericInputCommit(v->size)==XUI_OK) font_preview(v);
        return;
    }
    if (widget==v->buttons[REMOVE] && v->selected>=0) {
        if (xuiPropertyGridIsEditing(v->grid)) (void)xuiPropertyGridEndEdit(v->grid,0);
        free(v->rows.items[v->selected].name);
        free(v->rows.items[v->selected].text);
        --v->rows.count;
        memmove(v->rows.items+v->selected,v->rows.items+v->selected+1,
            (size_t)(v->rows.count-v->selected)*sizeof(*v->rows.items));
        if (v->selected>=v->rows.count) v->selected=v->rows.count-1;
    } else if (widget==v->buttons[ADD] && v->rows.count<UID_COMMON_ROW_LIMIT) {
        if (!collect(v)) { message(v,"请检查当前条目。"); return; }
        uid_common_row r={0};
        if (v->kind==UID_COMMON_CACHE) {
            unsigned char used[UID_COMMON_ROW_LIMIT]={0};
            for (int i=0;i<v->rows.count;++i) {
                int index=v->rows.items[i].index;
                if (index<UID_COMMON_ROW_LIMIT) used[index]=1;
            }
            while (used[r.index]) ++r.index;
            uint32_t id=r.index<v->cacheCount ? v->cacheIds[r.index] : (uint32_t)r.index;
            for (int i=0;i<v->rows.count;) {
                if (v->rows.items[i].number==id) { ++id; i=0; }
                else ++i;
            }
            r.number=id;
        } else {
            char name[40];
            snprintf(name,sizeof(name),v->kind==UID_COMMON_STYLES ? "text.color" : "style%d",v->rows.count+1);
            r.name=_strdup(name);
            if (!r.name) { message(v,"无法新增条目。"); return; }
            r.type=v->kind==UID_COMMON_STYLES ? XUI_STYLE_VALUE_COLOR : XUI_STYLE_VALUE_NONE;
            r.number=0x233246FFu;
        }
        v->selected=v->rows.count;
        v->rows.items[v->rows.count++]=r;
    }
    reload(v);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int button(xide_form_common_view *v,int index,const char *title,xui_widget_action_proc fn)
{
    xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=v->app->uiFont,.sText=title};
    TRY(xuiButtonCreate(v->app->context,&v->buttons[index],&desc));
    return xuiButtonSetClick(v->buttons[index],fn,v);
}

static int build_font(xide_form_common_view *v)
{
    uid_value file,name,format,size;
    TRY(uidGetProperty(v->doc,v->node,"font.path",&file));
    TRY(uidGetProperty(v->doc,v->node,"font.name",&name));
    TRY(uidGetProperty(v->doc,v->node,"font.format",&format));
    TRY(uidGetProperty(v->doc,v->node,"font.size",&size));
    xui_context x=v->app->context;
    xui_font font=v->app->uiFont;
    xui_input_desc_t input={.iSize=sizeof(input),.pFont=font,.sText=file.text,.iMaxLength=UID_MAX_TEXT};
    TRY(xuiInputCreate(x,&v->source,&input));
    TRY(xuiWidgetSetAccessibleName(v->source,"字体文件"));
    input.sText=name.text;
    TRY(xuiInputCreate(x,&v->name,&input));
    TRY(xuiWidgetSetAccessibleName(v->name,"注册字体名称"));
    TRY(button(v,BROWSE,"浏览…",action));
    TRY(xideDialogFormField(v->window,"字体文件",v->source,v->buttons[BROWSE],NULL));
    TRY(xideDialogFormField(v->window,"注册字体名称",v->name,NULL,NULL));
    const xui_numeric_input_desc_t num={.iSize=sizeof(num),.pFont=font,.fMin=1,.fMax=512,
        .fValue=(float)size.number,.fStep=1,.iPrecision=1};
    TRY(xuiNumericInputCreate(x,&v->size,&num));
    TRY(xuiWidgetSetAccessibleName(v->size,"文件字号"));
    TRY(xideDialogFormField(v->window,"文件字号",v->size,NULL,NULL));
    const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font,.arrItems=font_types,.iItemCount=3,.iSelected=(int)format.number};
    TRY(xuiComboBoxCreate(x,&v->types,&combo));
    TRY(xideDialogFormField(v->window,"文件格式",v->types,NULL,NULL));
    uid_value caption;
    const char *text="字体预览 · Aa 123 中文";
    if (uidGetProperty(v->doc,v->node,"text",&caption)==UID_OK && caption.kind==UID_STRING && *caption.text)
        text=caption.text;
    const xui_label_desc_t sample={.iSize=sizeof(sample),.pFont=font,.sText=text};
    TRY(xuiLabelCreate(x,&v->preview,&sample));
    TRY(xuiWidgetSetAccessibleName(v->preview,"字体样例"));
    TRY(xideDialogFormBlock(v->window,v->preview,100,1));
    TRY(xuiInputSetChange(v->source,font_source_changed,v));
    TRY(xuiInputSetChange(v->name,font_source_changed,v));
    TRY(xuiNumericInputSetChange(v->size,font_size_changed,v));
    TRY(xuiComboBoxSetSelect(v->types,font_format_changed,v));
    TRY(button(v,UPDATE,"刷新预览",action));
    return xideDialogFormBlock(v->window,v->buttons[UPDATE],30,0);
}

static int build_tooltip(xide_form_common_view *v)
{
    xui_context x=v->app->context;
    xui_font font=v->app->uiFont;
    uid_value text;
    TRY(uidGetProperty(v->doc,v->node,tooltip_keys[TIP_TEXT],&text));
    xui_text_edit_desc_t edit={.iSize=sizeof(edit),.pFont=font,.sText=text.text,.iMaxLength=UID_MAX_TEXT};
    TRY(xuiTextEditCreate(x,&v->source,&edit));
    TRY(xuiWidgetSetAccessibleName(v->source,"提示文字"));
    TRY(xideDialogFormBlock(v->window,v->source,94,0));
    const xui_property_grid_desc_t grid={.iSize=sizeof(grid),.pFont=font};
    TRY(xuiPropertyGridCreate(x,&v->grid,&grid));
    TRY(xuiWidgetSetAccessibleName(v->grid,"工具提示设置"));
    TRY(xuiPropertyGridSetEditMode(v->grid,XUI_TABLE_GRID_EDIT_QUICK));
    TRY(xuiPropertyGridSetDescriptionMode(v->grid,XUI_PROPERTY_GRID_DESCRIPTION_NONE,0));
    int position=xuiPropertyGridAddCategory(v->grid,"position","显示位置",1);
    int custom=xuiPropertyGridAddCategory(v->grid,"custom","自定义锚点",1);
    if (position<0 || custom<0) return UID_ERROR;
    int count;
    const uid_property_desc *properties=uidCommonProperties(&count);
    for (int i=0;i<count;++i) {
        const uid_property_desc *p=&properties[i];
        if (strncmp(p->id,"common.tooltip",sizeof("common.tooltip")-1) || !strcmp(p->id,tooltip_keys[TIP_TEXT])) continue;
        uid_value value;
        TRY(uidGetProperty(v->doc,v->node,p->id,&value));
        if (!strcmp(p->id,tooltip_keys[TIP_ANCHOR])) {
            const char *anchors[XUI_TOOLTIP_ANCHOR_CURSOR+1];
            if (p->choice_count!=(int)(sizeof(anchors)/sizeof(*anchors))) return UID_INVALID;
            for (int j=0;j<p->choice_count;++j) anchors[j]=p->choices[j].name;
            const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font,.arrItems=anchors,
                .iItemCount=p->choice_count,.iSelected=(int)value.number};
            TRY(xuiComboBoxCreate(x,&v->types,&combo));
            TRY(xuiWidgetSetAccessibleName(v->types,"锚定方向"));
            TRY(xideDialogFormField(v->window,"锚定方向",v->types,NULL,NULL));
            continue;
        }
        int anchor_rect=!strncmp(p->id,"common.tooltipAnchor",sizeof("common.tooltipAnchor")-1) ||
            !strcmp(p->id,tooltip_keys[TIP_CUSTOM]);
        char formatted[64];
        int boolean=value.kind==UID_BOOL;
        if (boolean) snprintf(formatted,sizeof(formatted),"%s",value.number ? "true" : "false");
        else snprintf(formatted,sizeof(formatted),"%.17g",value.number);
        const xui_property_desc_t field={.sId=p->id,.sName=p->name,.sValue=formatted,
            .sDefaultValue=formatted,.iType=boolean ? XUI_TABLE_CELL_TYPE_BOOL : XUI_TABLE_CELL_TYPE_FLOAT};
        int index=xuiPropertyGridAddProperty(v->grid,anchor_rect ? custom : position,&field);
        if (index<0) return UID_ERROR;
        if (!boolean) {
            const xui_table_grid_editor_config_t config={.fMin=(float)p->minimum,.fMax=(float)p->maximum,
                .fStep=!strcmp(p->id,tooltip_keys[TIP_DELAY]) ? .05f : 1,.iPrecision=3};
            TRY(xuiPropertyGridSetEditorConfig(v->grid,index,&config));
        }
    }
    TRY(xuiWidgetCreate(x,&v->list));
    TRY(xuiWidgetSetLayoutType(v->list,XUI_LAYOUT_MANUAL));
    const xui_button_desc_t sample={.iSize=sizeof(sample),.pFont=font,.sText="悬停预览"};
    TRY(xuiButtonCreate(x,&v->preview,&sample));
    TRY(xuiWidgetSetAccessibleName(v->preview,"工具提示预览"));
    TRY(xuiWidgetAddChild(v->list,v->preview));
    const xui_tooltip_resolver_desc_t resolver={.iSize=sizeof(resolver),.onResolve=tooltip_preview,.pUser=v};
    TRY(xuiWidgetSetTooltipResolverOwned(v->preview,&resolver,NULL));
    TRY(xuiWidgetSetEventHandler(v->preview,XUI_EVENT_KEY_DOWN,cancel_tooltip_drag,v));
    TRY(xuiWidgetCreate(x,&v->anchor_guide));
    TRY(xuiWidgetAddChild(v->list,v->anchor_guide));
    TRY(xuiWidgetSetHitTestVisible(v->anchor_guide,0));
#ifdef XUI_CACHE_DRAW_UNCACHED
    const xui_cache_policy_t guide={.iSize=sizeof(guide),.iPolicy=XUI_CACHE_POLICY_NONE,.iFlags=XUI_CACHE_DRAW_UNCACHED};
#else
    const xui_cache_policy_t guide={.iSize=sizeof(guide),.iPolicy=XUI_CACHE_POLICY_SELF,.iFlags=XUI_CACHE_CLEAR_ON_UPDATE};
#endif
    TRY(xuiWidgetSetCachePolicy(v->anchor_guide,&guide));
    TRY(xuiWidgetSetCacheRenderCallback(v->anchor_guide,paint_tooltip_anchor,v));
    TRY(xuiWidgetSetOverflow(v->list,XUI_OVERFLOW_CLIP));
    TRY(xuiWidgetSetLayoutChildrenCallback(v->list,layout_tooltip_sample,v));
    TRY(xuiPropertyGridSetChange(v->grid,tooltip_setting_changed,v));
    const int events[]={XUI_EVENT_POINTER_DOWN,XUI_EVENT_POINTER_MOVE,XUI_EVENT_POINTER_UP,XUI_EVENT_POINTER_CAPTURE_LOST};
    for (size_t i=0;i<sizeof(events)/sizeof(*events);++i)
        TRY(xuiWidgetSetEventHandler(v->list,events[i],draw_tooltip_anchor,v));
    const xui_widget content[]={v->grid,v->list};
    return xideDialogFormRow(v->window,content,2,280,1);
}

static int build_list(xide_form_common_view *v)
{
    xui_context x=v->app->context;
    xui_font font=v->app->uiFont;
    const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=25};
    TRY(xuiListViewCreate(x,&v->list,&list));
    TRY(xuiListViewSetSelect(v->list,select_row,v));
    const xui_property_grid_desc_t grid={.iSize=sizeof(grid),.pFont=font};
    TRY(xuiPropertyGridCreate(x,&v->grid,&grid));
    TRY(xuiPropertyGridSetEditMode(v->grid,XUI_TABLE_GRID_EDIT_QUICK));
    if (v->kind==UID_COMMON_STYLES) {
        const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font,.arrItems=style_types,.iItemCount=7};
        TRY(xuiComboBoxCreate(x,&v->types,&combo));
        TRY(xuiComboBoxSetSelect(v->types,selected_type,v));
        TRY(xideDialogFormField(v->window,"值类型",v->types,NULL,NULL));
    }
    const xui_widget content[]={v->list,v->grid};
    TRY(xideDialogFormRow(v->window,content,2,v->kind==UID_COMMON_STYLES ? 235 : 325,1));
    if (v->kind==UID_COMMON_STYLES) {
        const xui_text_edit_desc_t value={.iSize=sizeof(value),.pFont=font,.sPlaceholder="多行样式值",
            .iMaxLength=UID_MAX_TEXT,.bWordWrap=1};
        TRY(xuiTextEditCreate(x,&v->source,&value));
        TRY(xuiWidgetSetAccessibleName(v->source,"多行样式值"));
        TRY(xideDialogFormBlock(v->window,v->source,106,0));
    }
    TRY(button(v,ADD,"添加",action));
    TRY(button(v,REMOVE,"删除",action));
    const xui_widget edit[]={v->buttons[ADD],v->buttons[REMOVE]};
    TRY(xideDialogFormRow(v->window,edit,2,30,0));
    reload(v);
    return UID_OK;
}

static int build(xide_form_common_view *v)
{
    static const char *const titles[]={"样式类","内联样式","缓存状态","字体","工具提示"};
    TRY(xideDialogCreate(v->app,&v->window,titles[v->kind],v->kind==FONT ? 650 : 760,565,14));
    TRY(xideDialogSetCancel(v->window,close_view,v));
    TRY(xideDialogFormBegin(v->window,v->kind==FONT ? 585 : 700,485));
    TRY(v->kind==FONT ? build_font(v) : v->kind==TOOLTIP ? build_tooltip(v) : build_list(v));
    char hint[120]="";
    if (v->kind==UID_COMMON_CACHE)
        snprintf(hint,sizeof(hint),"当前 %d 个槽位。未配置项沿用控件状态。",v->cacheCount);
    else if (v->kind==TOOLTIP)
        snprintf(hint,sizeof(hint),"开启自定义锚点后，单击移动锚点，拖动绘制矩形。");
    const xui_label_desc_t status={.iSize=sizeof(status),.pFont=v->app->uiFont,.sText=hint};
    TRY(xuiLabelCreate(v->app->context,&v->status,&status));
    TRY(xideDialogFormBlock(v->window,v->status,23,0));
    TRY(button(v,CANCEL,"取消",close_view));
    TRY(button(v,APPLY,"应用",action));
    const xui_widget actions[]={v->buttons[CANCEL],v->buttons[APPLY]};
    TRY(xideDialogFormActions(v->window,actions,2));
    TRY(xideDialogFormEnd(v->window));
    if (v->kind==FONT) font_preview(v);
    return UID_OK;
}
#undef TRY

int xideFormCommonViewOpen(xide_form_common_view **owner,xide_app *app,uid_document *model,uid_id node,
                           const char *key,const char *form_path,xui_widget focus,xui_widget cacheWidget)
{
    int kind=!strcmp(key,"font.path") ? FONT : !strcmp(key,tooltip_keys[TIP_TEXT]) ? TOOLTIP : uidCommonRowsKind(key);
    if (kind<0) return UID_UNSUPPORTED;
    if (xideFormCommonViewIsOpen(*owner)) return UID_BUSY;
    xideFormCommonViewDestroy(*owner);
    *owner=NULL;
    xide_form_common_view *v=calloc(1,sizeof(*v));
    if (!v) return UID_ERROR;
    v->app=app;
    v->doc=model;
    v->node=node;
    v->kind=kind;
    v->identity=uidDocumentId(model);
    v->revision=uidDocumentRevision(model);
    const char *const keys[]={"style.classes","style.inlineProperties","cache.stateIds","font.path",tooltip_keys[TIP_TEXT]};
    v->key=keys[kind];
    int result=UID_OK;
    if (kind==FONT) {
        v->directory=xidePathDirectory(form_path);
        if (!v->directory) result=UID_ERROR;
    } else if (kind!=TOOLTIP) {
        uid_value value;
        result=uidGetProperty(model,node,key,&value);
        if (!result) result=uidCommonRowsRead(value.text,kind,&v->rows);
        if (!result) result=uidCommonRowsWrite(&v->rows,kind,&v->initialRows);
    }
    if (!result && kind==UID_COMMON_CACHE && cacheWidget) {
        v->cacheCount=xuiWidgetGetCacheStateCount(cacheWidget);
        /* A draft of fewer than 128 rows always has an unused slot in this prefix. */
        int prefix=v->cacheCount<UID_COMMON_ROW_LIMIT ? v->cacheCount : UID_COMMON_ROW_LIMIT;
        for (int i=0;i<prefix;++i) v->cacheIds[i]=xuiWidgetGetCacheStateId(cacheWidget,i);
    }
    v->selected=v->rows.count ? 0 : -1;
    if (!result) result=build(v);
    if (!result) result=xideDialogSetFocusRestore(v->window,focus);
    if (!result) result=xideDialogSetOpen(v->window,1);
    if (!result && kind==TOOLTIP) result=xuiSetFocusWidget(app->context,v->source);
    if (result) xideFormCommonViewDestroy(v);
    else *owner=v;
    return result;
}

int xideFormCommonViewIsOpen(const xide_form_common_view *v) { return v && xideDialogIsOpen(v->window); }

void xideFormCommonViewDestroy(xide_form_common_view *v)
{
    if (!v) return;
    stop_tooltip_drag(v);
    if (v->picker && v->picker==xideFileDialogCurrent(v->app)) xideFileDialogDestroy(v->app);
    const xui_widget controls[]={v->status,v->preview,v->anchor_guide,v->list,v->grid,v->types,v->source,v->name,v->size};
    for (size_t i=0;i<sizeof(controls)/sizeof(*controls);++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    for (int i=ADD;i<BUTTONS;++i)
        if (v->buttons[i] && !xuiWidgetGetParent(v->buttons[i])) (void)xuiWidgetDestroy(v->buttons[i]);
    xideDialogDestroy(v->window);
    if (v->font && v->app->proxy.fontDestroy) v->app->proxy.fontDestroy(&v->app->proxy,v->font);
    uidCommonRowsClear(&v->rows);
    uidFree(v->initialRows);
    free(v->directory);
    free(v);
}
