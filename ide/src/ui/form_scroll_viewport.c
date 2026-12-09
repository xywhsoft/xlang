#include "ui/form_scroll_viewport.h"
#include "designer/uid/uid_scroll_controls.h"
#include "ui/dialog.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CONTENT_WIDTH, CONTENT_HEIGHT, OFFSET_X, OFFSET_Y, FIELD_COUNT };
#define FIELD(MEMBER,KEY,LABEL,GROUP,DEFAULT,MIN,MAX) {KEY,LABEL,DEFAULT,MAX},
static const struct viewport_field {
    const char *key,*label;
    double initial,maximum;
} fields[]={UID_SCROLL_VIEWPORT_FIELDS(FIELD)};
#undef FIELD

typedef struct {
    uint64_t pointer;
    int active,type,moved,reanchored;
    double original[2];
    float startX,startY,offsetX,offsetY,scale;
} viewport_drag;

typedef struct {
    xui_widget widget;
    xui_rect_t bounds;
    char name[UID_ID_CAPACITY];
    int layer,z,order;
} viewport_child;

struct xide_form_scroll_viewport {
    xide_app *app;
    uid_document *document;
    uid_id node;
    uint64_t identity,revision;
    xui_widget window,overview,probe,summary,cancel,apply,numbers[FIELD_COUNT];
    double initial[FIELD_COUNT],draft[FIELD_COUNT];
    int width,height;
    xui_scroll_model_t scroll;
    uid_preview *preview;
    xui_widget previewHost,previewScroll,previewContent;
    viewport_child *children;
    int childCount,childLayoutReady,fixedChildren;
    viewport_drag drag;
    int syncing;
};

int xideFormScrollViewportProperty(const char *type,const char *key)
{
    if (strcmp(type,"xui.scrollFrame") && strcmp(type,"xui.scrollView")) return 0;
    for (int i=0;i<FIELD_COUNT;++i)
        if (!strcmp(fields[i].key,key)) return 1;
    return 0;
}

static double number(const xide_form_scroll_viewport *v,const char *key,double fallback)
{
    uid_value value;
    return uidGetProperty(v->document,v->node,key,&value)==UID_OK ? value.number : fallback;
}

static int direct_child(const uid_node_info *child,uid_id parent)
{
    return child->parent==parent && !strcmp(child->slot,"content");
}

static int compare_children(const void *a,const void *b)
{
    const viewport_child *first=a,*second=b;
    if (first->layer!=second->layer) return first->layer<second->layer ? -1 : 1;
    if (first->z!=second->z) return first->z<second->z ? -1 : 1;
    return first->order-second->order;
}

static void create_child_preview(xide_form_scroll_viewport *v,const uid_editor *editor)
{
    int count=uidNodeCount(v->document);
    uid_node_info node;
    for (int i=0;i<count;++i)
        if (uidNodeAt(v->document,i,&node)==UID_OK && direct_child(&node,v->node)) ++v->childCount;
    if (!v->childCount) return;
    v->children=calloc((size_t)v->childCount,sizeof(*v->children));
    if (!v->children || xuiWidgetCreate(v->app->context,&v->previewHost)!=XUI_OK ||
        uidEditorCreateBranchPreview(editor,v->node,v->previewHost,&v->preview)!=UID_OK) return;
    xui_widget scroll=uidPreviewNodeWidget(v->preview,v->node);
    xui_widget host=v->fixedChildren ? xuiScrollFrameGetViewportWidget(scroll) : xuiScrollViewGetContentWidget(scroll);
    if (!host || xuiWidgetSetVisible(scroll,1)!=XUI_OK ||
        xuiWidgetSetRect(scroll,(xui_rect_t){0,0,v->width,v->height})!=XUI_OK ||
        (!v->fixedChildren && xuiScrollViewSetOffset(scroll,0,0)!=XUI_OK)) return;
    v->previewScroll=scroll;
    v->previewContent=host;
    int index=0;
    for (int i=0;i<count;++i) {
        if (uidNodeAt(v->document,i,&node)!=UID_OK || !direct_child(&node,v->node)) continue;
        xui_widget widget=uidPreviewNodeWidget(v->preview,node.id);
        if (!widget || xuiWidgetGetParent(widget)!=host) continue;
        viewport_child *child=&v->children[index++];
        child->widget=widget;
        child->order=i;
        (void)xuiWidgetGetLayer(widget,&child->layer,&child->z);
        snprintf(child->name,sizeof(child->name),"%s",node.name);
    }
    v->childCount=index;
    qsort(v->children,(size_t)index,sizeof(*v->children),compare_children);
}

static void layout_children(xide_form_scroll_viewport *v)
{
    v->childLayoutReady=0;
    if (!v->previewScroll) return;
    float width=v->scroll.fContentWidth,height=v->scroll.fContentHeight;
    int result=v->fixedChildren ? xuiScrollFrameSetContentSize(v->previewScroll,width,height)
                                : xuiScrollViewSetContentSize(v->previewScroll,width,height);
    if (result!=XUI_OK || xuiWidgetArrange(v->previewHost,(xui_rect_t){0,0,v->width,v->height})!=XUI_OK) return;
    xui_rect_t content=xuiWidgetGetWorldRect(v->previewContent);
    for (int i=0;i<v->childCount;++i) {
        viewport_child *child=&v->children[i];
        child->bounds=(xui_rect_t){0};
        if (!xuiWidgetGetEffectiveVisible(child->widget)) continue;
        xui_rect_t r=xuiWidgetGetWorldRect(child->widget);
        int x=r.fX-content.fX,y=r.fY-content.fY;
        int left=x>0 ? x : 0,top=y>0 ? y : 0;
        int right=x+r.fW<content.fW ? x+r.fW : content.fW;
        int bottom=y+r.fH<content.fH ? y+r.fH : content.fH;
        if (right>left && bottom>top) child->bounds=(xui_rect_t){left,top,right-left,bottom-top};
    }
    v->childLayoutReady=1;
}

static void refresh_overview(xide_form_scroll_viewport *v)
{
    char text[200];
    snprintf(text,sizeof(text),"可见区域 %d × %d 像素 · 实际起点 %.7g，%.7g%s",
        v->scroll.tViewportRect.fW,v->scroll.tViewportRect.fH,v->scroll.fScrollX,v->scroll.fScrollY,
        v->childCount && !v->childLayoutReady ? " · 暂无控件位置预览" : "");
    (void)xuiLabelSetText(v->summary,text);
    (void)xuiWidgetInvalidate(v->overview,XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
    xgeRenderRequest();
}

static int measure_overview(xide_form_scroll_viewport *v)
{
    int result=xuiScrollFrameSetContentSize(v->probe,(float)v->draft[CONTENT_WIDTH],(float)v->draft[CONTENT_HEIGHT]);
    if (!result) result=xuiWidgetArrange(v->probe,(xui_rect_t){0,0,v->width,v->height});
    if (result) return result;
    const xui_scroll_model_t *model=xuiScrollFrameGetModel(v->probe);
    if (!model) return UID_ERROR;
    v->scroll=*model;
    result=xuiScrollModelSetOffset(&v->scroll,(float)v->draft[OFFSET_X],(float)v->draft[OFFSET_Y]);
    if (!result) {
        layout_children(v);
        refresh_overview(v);
    }
    return result;
}

static float map_geometry(const xide_form_scroll_viewport *v,xui_rect_t *region,xui_rect_t *visible)
{
    xui_rect_t client=xuiWidgetGetContentRect(v->overview);
    float width=fmaxf(1,fmaxf(v->scroll.fContentWidth,v->scroll.tViewportRect.fW));
    float height=fmaxf(1,fmaxf(v->scroll.fContentHeight,v->scroll.tViewportRect.fH));
    float scale=fminf((client.fW-16)/width,(client.fH-16)/height);
    if (scale<=0) return 0;
    *region=(xui_rect_t){client.fX+(client.fW-width*scale)/2,client.fY+(client.fH-height*scale)/2,
                        fmaxf(1,width*scale),fmaxf(1,height*scale)};
    *visible=(xui_rect_t){region->fX+v->scroll.fScrollX*scale,region->fY+v->scroll.fScrollY*scale,
                          fmaxf(1,v->scroll.tViewportRect.fW*scale),fmaxf(1,v->scroll.tViewportRect.fH*scale)};
    return scale;
}

static xui_rect_t marker_rect(xui_rect_t bounds,xui_rect_t region,float scale)
{
    int left=fminf(lroundf(bounds.fX*scale),region.fW-1),top=fminf(lroundf(bounds.fY*scale),region.fH-1);
    int right=lroundf((bounds.fX+bounds.fW)*scale),bottom=lroundf((bounds.fY+bounds.fH)*scale);
    return (xui_rect_t){region.fX+left,region.fY+top,
        fmaxf(1,fminf(right,region.fW)-left),fmaxf(1,fminf(bottom,region.fH)-top)};
}

static int paint_overview(xui_widget widget,xui_draw_context draw,uint32_t state,void *user)
{
    (void)widget; (void)state;
    xide_form_scroll_viewport *v=user;
    xui_rect_t region,visible;
    float scale=map_geometry(v,&region,&visible);
    if (!scale) return XUI_OK;
    xui_proxy proxy=&v->app->proxy;
    int result=proxy->drawRectFill(proxy,draw,region,0xEEF2F7FFu);
    if (!result) result=proxy->drawRectStroke(proxy,draw,region,1,0x8D9DB2FFu);
    if (!result) result=proxy->drawRectFill(proxy,draw,visible,0xC3DCFBFFu);
    for (int i=0;v->childLayoutReady && !result && i<v->childCount;++i) {
        viewport_child *child=&v->children[i];
        if (child->bounds.fW<=0 || child->bounds.fH<=0) continue;
        xui_rect_t marker=marker_rect(child->bounds,v->fixedChildren ? visible : region,scale);
        result=proxy->drawRectFill(proxy,draw,marker,0xEDF3FBFFu);
        if (!result) result=proxy->drawRectStroke(proxy,draw,marker,1,0x657D9AFFu);
        if (!result && proxy->drawText && v->app->uiFont && marker.fW>=28 && marker.fH>=17) {
            xui_text_item_t item={.iSize=sizeof(item),.pFont=v->app->uiFont,.sText=child->name,.iTextSize=-1,
                .iFlags=XUI_TEXT_SHAPE_DEFAULT};
            marker.fX+=3;
            marker.fW-=6;
            result=proxy->drawText(proxy,draw,&item,marker,0x354E6EFFu,XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP);
        }
    }
    if (!result) result=proxy->drawRectStroke(proxy,draw,visible,2,0x286EC4FFu);
    return result;
}

static void set_offsets(xide_form_scroll_viewport *v,double x,double y)
{
    v->draft[OFFSET_X]=x;
    v->draft[OFFSET_Y]=y;
    v->syncing=1;
    (void)xuiNumericInputSetValue(v->numbers[OFFSET_X],(float)x);
    (void)xuiNumericInputSetValue(v->numbers[OFFSET_Y],(float)y);
    v->syncing=0;
    (void)xuiScrollModelSetOffset(&v->scroll,(float)x,(float)y);
    refresh_overview(v);
}

static void end_drag(xide_form_scroll_viewport *v,int restore)
{
    viewport_drag drag=v->drag;
    if (!drag.active) return;
    v->drag.active=0;
    if (restore) set_offsets(v,drag.original[0],drag.original[1]);
    (void)xuiReleasePointerCaptureEx(v->app->context,drag.pointer,drag.type,v->overview);
}

static int point_in(xui_rect_t rect,float x,float y)
{
    return x>=rect.fX && y>=rect.fY && x<rect.fX+rect.fW && y<rect.fY+rect.fH;
}

static int commit_numbers(xide_form_scroll_viewport *v)
{
    for (int i=0;i<FIELD_COUNT;++i) {
        if (xuiNumericInputCommit(v->numbers[i])!=XUI_OK) {
            (void)xuiLabelSetText(v->summary,"请检查内容尺寸与起始位置。");
            return 0;
        }
    }
    return 1;
}

static int overview_input(xui_widget widget,const xui_event_t *event,void *user)
{
    xide_form_scroll_viewport *v=user;
    viewport_drag *drag=&v->drag;
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET) return XUI_OK;
    if (event->iType==XUI_EVENT_POINTER_DOWN) {
        if (drag->active || event->iButton!=XUI_POINTER_BUTTON_LEFT || !commit_numbers(v)) return XUI_OK;
        xui_rect_t region,visible,origin=xuiWidgetGetWorldRect(widget);
        float scale=map_geometry(v,&region,&visible);
        float x=event->fX-origin.fX,y=event->fY-origin.fY;
        if (!scale || !point_in(region,x,y)) return XUI_OK;
        if (xuiSetFocusWidget(v->app->context,widget)!=XUI_OK ||
            xuiSetPointerCaptureEx(v->app->context,event->iPointerId,event->iPointerType,widget)!=XUI_OK) return XUI_OK;
        *drag=(viewport_drag){.pointer=event->iPointerId,.active=1,.type=event->iPointerType,
            .original={v->draft[OFFSET_X],v->draft[OFFSET_Y]},.scale=scale,
            .startX=event->fX,.startY=event->fY,.offsetX=v->scroll.fScrollX,.offsetY=v->scroll.fScrollY};
        if (!point_in(visible,x,y)) {
            xui_scroll_model_t model=v->scroll;
            float targetX=(x-region.fX)/scale,targetY=(y-region.fY)/scale;
            for (int i=v->childCount-1;!v->fixedChildren && v->childLayoutReady && i>=0;--i) {
                xui_rect_t bounds=v->children[i].bounds;
                if (bounds.fW<=0 || bounds.fH<=0 || !point_in(marker_rect(bounds,region,scale),x,y)) continue;
                targetX=bounds.fX+bounds.fW/2.0f;
                targetY=bounds.fY+bounds.fH/2.0f;
                break;
            }
            (void)xuiScrollModelSetOffset(&model,targetX-model.tViewportRect.fW/2.0f,
                                                targetY-model.tViewportRect.fH/2.0f);
            set_offsets(v,model.fScrollX,model.fScrollY);
            drag->offsetX=model.fScrollX;
            drag->offsetY=model.fScrollY;
            drag->reanchored=1;
        }
    } else if (event->iType==XUI_EVENT_KEY_DOWN) {
        if (!drag->active || event->iKey!=XUI_KEY_ESCAPE) return XUI_OK;
        end_drag(v,1);
    } else {
        if (!drag->active || event->iPointerId!=drag->pointer || event->iPointerType!=drag->type) return XUI_OK;
        if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) end_drag(v,1);
        else {
            if (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
            float dx=event->fX-drag->startX,dy=event->fY-drag->startY;
            if (dx || dy || drag->moved) {
                xui_scroll_model_t model=v->scroll;
                (void)xuiScrollModelSetOffset(&model,drag->offsetX+dx/drag->scale,drag->offsetY+dy/drag->scale);
                double x=dx ? model.fScrollX : drag->reanchored ? drag->offsetX : drag->original[0];
                double y=dy ? model.fScrollY : drag->reanchored ? drag->offsetY : drag->original[1];
                set_offsets(v,x,y);
                drag->moved=1;
            }
            if (event->iType==XUI_EVENT_POINTER_UP) end_drag(v,0);
        }
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static void number_changed(xui_widget widget,float value,void *user)
{
    xide_form_scroll_viewport *v=user;
    if (v->syncing || v->drag.active) return;
    for (int i=0;i<FIELD_COUNT;++i) {
        if (widget!=v->numbers[i]) continue;
        v->draft[i]=value;
        if (i<OFFSET_X) (void)measure_overview(v);
        else {
            (void)xuiScrollModelSetOffset(&v->scroll,(float)v->draft[OFFSET_X],(float)v->draft[OFFSET_Y]);
            refresh_overview(v);
        }
        return;
    }
}

static void cancel_view(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_scroll_viewport *v=user;
    if (v->drag.active) end_drag(v,1);
    else (void)xideDialogSetOpen(v->window,0);
}

static void apply_view(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_scroll_viewport *v=user;
    if (v->drag.active || !commit_numbers(v)) return;
    if (!uidAcceptResult(v->document,v->identity,v->revision)) {
        (void)xuiLabelSetText(v->summary,"窗体已更新，请重新打开视口编辑器。");
        return;
    }
    uid_change changes[FIELD_COUNT];
    int count=0;
    for (int i=0;i<FIELD_COUNT;++i)
        if (v->draft[i]!=v->initial[i]) changes[count++]=(uid_change){v->node,fields[i].key,uidNumber(v->draft[i])};
    if (count && uidSetProperties(v->document,changes,count)!=UID_OK) {
        (void)xuiLabelSetText(v->summary,"无法保存视口设置。");
        return;
    }
    cancel_view(NULL,v);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int build(xide_form_scroll_viewport *v)
{
    xui_context context=v->app->context;
    xui_font font=v->app->uiFont;
    TRY(xideDialogCreate(v->app,&v->window,"内容与初始视口",580,540,14));
    TRY(xideDialogSetCancel(v->window,cancel_view,v));
    TRY(xideDialogFormBegin(v->window,530,480));
    const char *hint="蓝框为启动时的可见区域。拖动蓝框或点击内容区可调整起点。";
    if (v->previewScroll) hint=v->fixedChildren
        ? "视口内的控件固定在蓝框中。拖动蓝框或点击内容区可调整起点。"
        : "蓝框为启动时的可见区域。拖动蓝框，或点击内容中的控件定位。";
    TRY(xideDialogFormText(v->window,hint));
    TRY(xuiWidgetCreate(context,&v->overview));
    TRY(xuiWidgetSetAccessibleName(v->overview,"视口总览"));
    TRY(xuiWidgetSetFocusable(v->overview,1));
    TRY(xuiWidgetSetTabStop(v->overview,0));
    TRY(xuiWidgetSetCacheRenderCallback(v->overview,paint_overview,v));
    const int events[]={XUI_EVENT_POINTER_DOWN,XUI_EVENT_POINTER_MOVE,XUI_EVENT_POINTER_UP,
        XUI_EVENT_POINTER_CAPTURE_LOST,XUI_EVENT_KEY_DOWN};
    for (size_t i=0;i<sizeof(events)/sizeof(*events);++i)
        TRY(xuiWidgetSetEventHandler(v->overview,events[i],overview_input,v));
    TRY(xideDialogFormBlock(v->window,v->overview,220,1));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&v->summary,&label));
    TRY(xuiWidgetSetAccessibleName(v->summary,"视口实际位置"));
    TRY(xideDialogFormBlock(v->window,v->summary,24,0));
    for (int i=0;i<FIELD_COUNT;++i) {
        xui_numeric_input_desc_t numeric={.iSize=sizeof(numeric),.pFont=font,.fMin=0,.fMax=fields[i].maximum,
            .fValue=(float)v->draft[i],.fStep=1,.iPrecision=3};
        TRY(xuiNumericInputCreate(context,&v->numbers[i],&numeric));
        TRY(xuiWidgetSetAccessibleName(v->numbers[i],fields[i].label));
        TRY(xuiNumericInputSetChange(v->numbers[i],number_changed,v));
        TRY(xideDialogFormField(v->window,fields[i].label,v->numbers[i],NULL,NULL));
    }
    xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText="取消"};
    TRY(xuiButtonCreate(context,&v->cancel,&button));
    TRY(xuiButtonSetClick(v->cancel,cancel_view,v));
    button.sText="应用";
    TRY(xuiButtonCreate(context,&v->apply,&button));
    TRY(xuiButtonSetClick(v->apply,apply_view,v));
    const xui_widget actions[]={v->cancel,v->apply};
    TRY(xideDialogFormActions(v->window,actions,2));
    return xideDialogFormEnd(v->window);
}
#undef TRY

int xideFormScrollViewportOpen(xide_form_scroll_viewport **owner,xide_app *app,uid_document *model,uid_id node,
                              const uid_editor *editor,xui_widget focus)
{
    if (xideFormScrollViewportIsOpen(*owner)) return UID_BUSY;
    xideFormScrollViewportDestroy(*owner);
    *owner=NULL;
    xide_form_scroll_viewport *v=calloc(1,sizeof(*v));
    if (!v) return UID_ERROR;
    v->app=app; v->document=model; v->node=node;
    v->identity=uidDocumentId(model); v->revision=uidDocumentRevision(model);
    for (int i=0;i<FIELD_COUNT;++i) v->initial[i]=v->draft[i]=number(v,fields[i].key,fields[i].initial);
    float zoom=uidEditorZoom(editor);
    xui_widget source=uidEditorNodeWidget(editor,node),frame=source;
    int view=source && xuiWidgetGetType(source)==xuiScrollViewGetType(app->context);
    v->fixedChildren=!view;
    if (view) frame=xuiScrollViewGetFrameWidget(source);
    xui_rect_t bounds=frame ? xuiWidgetGetContentRect(frame) : (xui_rect_t){0};
    v->width=lround(bounds.fW>0 ? bounds.fW/(double)zoom : number(v,"width",260));
    v->height=lround(bounds.fH>0 ? bounds.fH/(double)zoom : number(v,"height",170));
    /* XUI resolves full versus compact mode from both mode and size at creation. */
    xui_scroll_frame_desc_t desc={
        .iSize=sizeof(desc),
        .iPolicyX=(int)number(v,"behavior.policyX",XUI_SCROLLBAR_POLICY_AUTO),
        .iPolicyY=(int)number(v,"behavior.policyY",XUI_SCROLLBAR_POLICY_AUTO),
        .iScrollbarMode=(int)number(v,"behavior.scrollbarMode",XUI_SCROLLBAR_MODE_FULL),
        .fScrollbarSize=(float)number(v,"metrics.scrollbarSize",14),
        .fMinThumbSize=(float)number(v,"metrics.minThumbSize",24),
        .fButtonSize=(float)number(v,"metrics.buttonSize",16)
    };
    int result=xuiScrollFrameCreate(app->context,&v->probe,&desc);
    if (!result && (desc.fScrollbarSize==0 || desc.fMinThumbSize==0))
        result=xuiScrollFrameSetMetrics(v->probe,desc.fScrollbarSize,desc.fMinThumbSize,desc.fButtonSize);
    if (!result && source) create_child_preview(v,editor);
    if (!result) result=build(v);
    if (!result) result=measure_overview(v);
    if (!result) result=xideDialogSetFocusRestore(v->window,focus);
    if (!result) result=xideDialogSetOpen(v->window,1);
    if (result) xideFormScrollViewportDestroy(v);
    else *owner=v;
    return result;
}

int xideFormScrollViewportIsOpen(const xide_form_scroll_viewport *v)
{
    return v && xideDialogIsOpen(v->window);
}

void xideFormScrollViewportDestroy(xide_form_scroll_viewport *v)
{
    if (!v) return;
    end_drag(v,0);
    if (v->preview) uidPreviewDestroy(v->preview);
    if (v->previewHost) (void)xuiWidgetDestroy(v->previewHost);
    free(v->children);
    if (v->probe) (void)xuiWidgetDestroy(v->probe);
    const xui_widget controls[]={v->overview,v->summary,v->cancel,v->apply,
        v->numbers[0],v->numbers[1],v->numbers[2],v->numbers[3]};
    for (size_t i=0;i<sizeof(controls)/sizeof(*controls);++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    xideDialogDestroy(v->window);
    free(v);
}
