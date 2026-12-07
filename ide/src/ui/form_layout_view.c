#include "ui/form_layout_view.h"
#include "ui/dialog.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { COUNT, SIZE, MINIMUM, MAXIMUM, WEIGHT, NUMBER_COUNT, PREVIEW_COUNT=6, PREVIEW_GRIP=10, PREVIEW_GAP=3, SIZE_LIMIT=262144 };
static const char *number_names[]={"数量","固定尺寸（像素）","最小尺寸（像素）","最大尺寸（像素）","填充权重"};
static const char *mode_names[]={"固定尺寸","适应内容","按权重填充"};
typedef struct {
    xui_widget grip;
    uint64_t pointer;
    int pointer_type,index,start,configured;
    float origin,scale;
    double size;
    uid_layout_track track;
} track_drag;
typedef struct layout_child_cell {
    uid_id node;
    int original,originalSpan,index,span;
    char name[UID_ID_CAPACITY];
} layout_child_cell;

struct xide_form_layout_view {
    xide_app *app;
    uid_document *document;
    uid_id node;
    uint64_t identity, revision;
    int column, count, selected, syncing, pendingRemoval;
    int initialCount,initialLegacyIndex,legacyIndex,resetLegacy;
    char *initialTracks;
    uid_layout_track tracks[UID_LAYOUT_TRACK_LIMIT];
    unsigned char configured[UID_LAYOUT_TRACK_LIMIT];
    char names[UID_LAYOUT_TRACK_LIMIT][UID_ID_CAPACITY+64];
    layout_child_cell children[UID_MAX_NODES];
    int childCount;
    track_drag drag;
    float previewExtent,previewScale;
    xui_widget window,list,previewViewport,preview,status,mode,unbounded;
    xui_widget cells[PREVIEW_COUNT],samples[PREVIEW_COUNT],grips[PREVIEW_COUNT];
    xui_widget numbers[NUMBER_COUNT],moveBefore,moveAfter,insertBefore,insertAfter,remove,cancelRemoval,reset,cancel,apply;
};

static void status(xide_form_layout_view *v,const char *text)
{
    (void)xuiLabelSetText(v->status,text);
    xgeRenderRequest();
}

static int layoutNumber(const uid_document *model,uid_id node,const char *key,int fallback)
{
    uid_value value;
    return uidGetProperty(model,node,key,&value)==UID_OK && value.kind==UID_NUMBER ? (int)value.number : fallback;
}

static void load_children(xide_form_layout_view *v)
{
    const char *cell=v->column ? "layout.tableCellColumn" : "layout.tableCellRow";
    const char *span=v->column ? "layout.tableCellColumnSpan" : "layout.tableCellRowSpan";
    for (int i=0;i<uidNodeCount(v->document);++i) {
        uid_node_info node;
        if (uidNodeAt(v->document,i,&node) || node.parent!=v->node || !uidLayoutCanPlace(node.type)) continue;
        /* The native table lays out the child by its cell in every flow mode. */
        int index=layoutNumber(v->document,node.id,cell,0);
        int amount=layoutNumber(v->document,node.id,span,1);
        layout_child_cell *child=&v->children[v->childCount++];
        *child=(layout_child_cell){.node=node.id,.original=index,.originalSpan=amount,.index=index,.span=amount};
        snprintf(child->name,sizeof(child->name),"%s",node.name);
    }
}

static int track_count(const xide_form_layout_view *v)
{
    int count=v->count>0 ? v->count : 1;
    for (int i=0;i<v->childCount;++i) {
        const layout_child_cell *child=&v->children[i];
        int end=child->index+child->span;
        if (end>count) count=end;
    }
    return count<UID_LAYOUT_TRACK_LIMIT ? count : UID_LAYOUT_TRACK_LIMIT;
}

static uid_layout_track visible_track(const xide_form_layout_view *v,int index)
{
    return index<v->count ? v->tracks[index] : uidLayoutTrackDefault(index);
}

static int child_occupies(const layout_child_cell *child,int index)
{
    return index>=child->index && index-child->index<child->span;
}

static void track_labels(xide_form_layout_view *v,const char **labels)
{
    const char *axis=v->column ? "列" : "行";
    int count=track_count(v);
    for (int i=0;i<count;++i) {
        const char *name=NULL;
        int occupants=0;
        for (int j=0;j<v->childCount;++j) {
            const layout_child_cell *child=&v->children[j];
            if (!child_occupies(child,i)) continue;
            if (!name) name=child->name;
            ++occupants;
        }
        const char *state=i==v->pendingRemoval ? "（待删除）" : i>=v->count ? "（自动）" : "";
        if (occupants==1) snprintf(v->names[i],sizeof(v->names[i]),"%s %d%s · %s",axis,i+1,state,name);
        else if (occupants) snprintf(v->names[i],sizeof(v->names[i]),"%s %d%s · %s 等 %d 个控件",axis,i+1,state,name,occupants);
        else snprintf(v->names[i],sizeof(v->names[i]),"%s %d%s",axis,i+1,state);
        labels[i]=v->names[i];
    }
}

static int preview_start(const xide_form_layout_view *v)
{
    if (v->drag.grip) return v->drag.start;
    int start=v->selected-PREVIEW_COUNT/2;
    int last=track_count(v)-PREVIEW_COUNT;
    return last<0 || start<0 ? 0 : start<last ? start : last;
}

static int preview_minimum(const xide_form_layout_view *v,int index)
{
    if (index<v->count && v->pendingRemoval<0) return PREVIEW_GRIP+2;
    return v->column ? 40 : 26;
}

static float fit_preview(const xide_form_layout_view *v,int start,int count)
{
    const float base=v->column ? .75f : .5f;
    if (v->previewExtent<=0 || !count) return base;
    const double available=v->previewExtent-PREVIEW_GAP*(count-1)-1;
    double sizes=0, occupied=0, reserved=0;
    for (int i=0;i<count;++i) {
        uid_layout_track track=visible_track(v,start+i);
        double size=track.minimum;
        if (track.mode==XUI_SIZE_FIXED) {
            double value=track.maximum<0 ? track.value : fmin(track.value,track.maximum);
            size=fmax(size,value);
        }
        sizes+=size;
        int minimum=preview_minimum(v,start+i);
        reserved+=minimum;
        occupied+=fmax(size*base,minimum);
    }
    if (occupied<=available || sizes==0) return base;
    /* Reserve room for every grip, including tracks whose authored size is zero. */
    return (float)fmin(base,fmax(1,available-reserved)/sizes);
}

static void preview_tracks(xide_form_layout_view *v)
{
    int start=preview_start(v);
    int count=track_count(v)-start;
    if (count>PREVIEW_COUNT) count=PREVIEW_COUNT;
    uid_layout_track tracks[PREVIEW_COUNT];
    uid_layout_settings s={0};
    s.table=1;
    s.rows=v->column ? 1 : count;
    s.columns=v->column ? count : 1;
    s.axes[v->column]=(uid_layout_axis){.count=count,.items=tracks};
    const float scale=fit_preview(v,start,count);
    v->previewScale=scale;
    for (int i=0;i<PREVIEW_COUNT;++i) {
        xui_widget sample=v->samples[i];
        (void)xuiWidgetSetVisible(v->cells[i],i<count);
        if (i>=count) continue;
        tracks[i]=visible_track(v,start+i);
        tracks[i].index=i;
        /* Leave room for grips and for track numbers when choosing a destination. */
        tracks[i].minimum=fmax(tracks[i].minimum,preview_minimum(v,start+i)/scale);
        if (tracks[i].maximum>=0) tracks[i].maximum=fmax(tracks[i].maximum,tracks[i].minimum);
        char caption[16];
        snprintf(caption,sizeof(caption),"%d",start+i+1);
        (void)xuiButtonSetText(sample,caption);
        char name[48];
        snprintf(name,sizeof(name),v->column ? "第 %d 列" : "第 %d 行",start+i+1);
        (void)xuiWidgetSetAccessibleName(sample,name);
        snprintf(name,sizeof(name),v->column ? "调整第 %d 列的宽度" : "调整第 %d 行的高度",start+i+1);
        (void)xuiWidgetSetAccessibleName(v->grips[i],name);
        (void)xuiWidgetSetEnabled(v->grips[i],start+i<v->count && v->pendingRemoval<0);
        uint32_t color=start+i==v->selected ? 0x3978C4FFu : 0xD8E8F9FFu;
        (void)xuiButtonSetColors(sample,color,0x9FC3E9FFu,0x6194CFFFu,color,color);
        (void)xuiButtonSetTextColor(sample,start+i==v->selected ? 0xFFFFFFFFu : 0x173552FFu);
        (void)xuiWidgetSetTableCell(v->cells[i],v->column ? 0 : i,v->column ? i : 0,1,1);
    }
    (void)uidLayoutApply(v->preview,&s,scale,UID_LAYOUT_CONTENT);
    xgeRenderRequest();
}

static int arrange_preview(xui_widget viewport,xui_rect_t content,void *user)
{
    xide_form_layout_view *v=user;
    const float extent=v->column ? content.fW : content.fH;
    if (v->previewExtent!=extent) {
        v->previewExtent=extent;
        preview_tracks(v);
    }
    return xuiWidgetArrangeChild(viewport,v->preview,content);
}

static void enable_fields(xide_form_layout_view *v)
{
    const uid_layout_track *t=&v->tracks[v->selected];
    int choosing=v->pendingRemoval>=0;
    int selected=v->selected<v->count;
    int editable=selected && !choosing;
    int structure=!choosing && !v->drag.grip;
    int count=track_count(v);
    (void)xuiWidgetSetEnabled(v->numbers[COUNT],!choosing);
    (void)xuiWidgetSetEnabled(v->mode,editable);
    (void)xuiWidgetSetEnabled(v->unbounded,editable);
    (void)xuiWidgetSetEnabled(v->numbers[SIZE],editable && t->mode==XUI_SIZE_FIXED);
    (void)xuiWidgetSetEnabled(v->numbers[MINIMUM],editable);
    (void)xuiWidgetSetEnabled(v->numbers[MAXIMUM],editable && t->maximum>=0);
    (void)xuiWidgetSetEnabled(v->numbers[WEIGHT],editable && t->mode==XUI_SIZE_FILL);
    const char *action=selected ? (v->column ? "恢复此列默认" : "恢复此行默认") :
        (v->column ? "配置此列" : "配置此行");
    (void)xuiButtonSetText(v->reset,action);
    (void)xuiWidgetSetEnabled(v->reset,!choosing && (!selected || v->configured[v->selected] || v->legacyIndex==v->selected));
    (void)xuiWidgetSetEnabled(v->moveBefore,structure && selected && v->selected>0);
    (void)xuiWidgetSetEnabled(v->moveAfter,structure && selected && v->selected+1<v->count);
    (void)xuiWidgetSetEnabled(v->insertBefore,structure && count<UID_LAYOUT_TRACK_LIMIT);
    (void)xuiWidgetSetEnabled(v->insertAfter,structure && count<UID_LAYOUT_TRACK_LIMIT);
    const char *remove=choosing ? (v->column ? "移到此列并删除" : "移到此行并删除") :
        (v->column ? "删除此列" : "删除此行");
    (void)xuiButtonSetText(v->remove,remove);
    (void)xuiWidgetSetEnabled(v->remove,count>1 && !v->drag.grip && v->selected!=v->pendingRemoval);
    (void)xuiWidgetSetVisible(v->cancelRemoval,choosing);
    (void)xuiWidgetSetEnabled(v->apply,!choosing);
}

static void sync_fields(xide_form_layout_view *v,int refresh_list)
{
    v->syncing=1;
    if (refresh_list) {
        const char *labels[UID_LAYOUT_TRACK_LIMIT];
        track_labels(v,labels);
        (void)xuiListViewSetItems(v->list,labels,track_count(v));
    }
    (void)xuiListViewSetSelected(v->list,v->selected);
    (void)xuiListViewEnsureVisible(v->list,v->selected);
    uid_layout_track t=visible_track(v,v->selected);
    (void)xuiComboBoxSetSelected(v->mode,t.mode);
    (void)xuiNumericInputSetValue(v->numbers[SIZE],(float)t.value);
    (void)xuiNumericInputSetValue(v->numbers[MINIMUM],(float)t.minimum);
    (void)xuiNumericInputSetValue(v->numbers[MAXIMUM],(float)fmax(0,t.maximum));
    (void)xuiNumericInputSetValue(v->numbers[WEIGHT],(float)t.weight);
    (void)xuiCheckBoxSetChecked(v->unbounded,t.maximum<0);
    enable_fields(v);
    v->syncing=0;
    preview_tracks(v);
}

static void select_track(xide_form_layout_view *v,int index)
{
    if (v->syncing || v->drag.grip || index<0 || index>=track_count(v) || index==v->selected) return;
    v->selected=index;
    sync_fields(v,0);
}

static void list_selected(xui_widget widget,int index,void *user)
{
    (void)widget;
    select_track(user,index);
}

static void sample_clicked(xui_widget widget,void *user)
{
    xide_form_layout_view *v=user;
    for (int i=0;i<PREVIEW_COUNT;++i)
        if (v->samples[i]==widget) select_track(v,preview_start(v)+i);
}

static void finish_resize(xide_form_layout_view *v,int keep)
{
    track_drag drag=v->drag;
    if (!drag.grip) return;
    v->drag.grip=NULL;
    if (!keep) {
        v->tracks[drag.index]=drag.track;
        v->configured[drag.index]=(unsigned char)drag.configured;
    }
    (void)xuiReleasePointerCaptureEx(v->app->context,drag.pointer,drag.pointer_type,drag.grip);
    sync_fields(v,0);
}

static void resize_track(xide_form_layout_view *v,float position)
{
    const track_drag *drag=&v->drag;
    uid_layout_track next=drag->track;
    int configured=drag->configured;
    float delta=position-drag->origin;
    if (fabsf(delta)>=3) {
        double upper=next.maximum<0 ? SIZE_LIMIT : fmax(next.minimum,next.maximum);
        double size=fmin(fmin(SIZE_LIMIT,upper),fmax(next.minimum,drag->size+round(delta/drag->scale)));
        if (next.mode!=XUI_SIZE_FIXED || size!=next.value) {
            next.mode=XUI_SIZE_FIXED;
            next.value=size;
            configured=1;
        }
    }
    uid_layout_track *current=&v->tracks[drag->index];
    if (current->mode==next.mode && current->value==next.value && v->configured[drag->index]==configured) return;
    *current=next;
    v->configured[drag->index]=(unsigned char)configured;
    sync_fields(v,0);
}

static int grip_cursor(xui_widget widget,int x,int y,void *user)
{
    (void)widget; (void)x; (void)y;
    const xide_form_layout_view *v=user;
    return v->column ? XUI_CURSOR_RESIZE_EW : XUI_CURSOR_RESIZE_NS;
}

static int grip_event(xui_widget widget,const xui_event_t *event,void *user)
{
    xide_form_layout_view *v=user;
    track_drag *drag=&v->drag;
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET) return XUI_OK;
    if (event->iType==XUI_EVENT_KEY_DOWN) {
        if (drag->grip!=widget || event->iKey!=XUI_KEY_ESCAPE) return XUI_OK;
        finish_resize(v,0);
        return XUI_EVENT_DISPATCH_STOP;
    }
    float position=v->column ? event->fX : event->fY;
    if (event->iType==XUI_EVENT_POINTER_DOWN) {
        if (event->iButton!=XUI_POINTER_BUTTON_LEFT || drag->grip || v->pendingRemoval>=0) return XUI_OK;
        int slot=0;
        while (slot<PREVIEW_COUNT && v->grips[slot]!=widget) ++slot;
        int start=preview_start(v), index=start+slot;
        if (slot==PREVIEW_COUNT || index>=v->count) return XUI_OK;
        xui_rect_t rect=xuiWidgetGetWorldRect(v->cells[slot]);
        if (xuiSetFocusWidget(v->app->context,widget)!=XUI_OK ||
            xuiSetPointerCaptureEx(v->app->context,event->iPointerId,event->iPointerType,widget)!=XUI_OK)
            return XUI_EVENT_DISPATCH_STOP;
        uid_layout_track track=v->tracks[index];
        const float scale=v->previewScale;
        double size=track.mode==XUI_SIZE_FIXED ? track.value : round((v->column ? rect.fW : rect.fH)/scale);
        *drag=(track_drag){.grip=widget,.pointer=event->iPointerId,.pointer_type=event->iPointerType,
            .index=index,.start=start,.configured=v->configured[index],.origin=position,.scale=scale,.size=size,.track=track};
        v->selected=index;
        sync_fields(v,0);
        return XUI_EVENT_DISPATCH_STOP;
    }
    if (drag->grip!=widget || drag->pointer!=event->iPointerId || drag->pointer_type!=event->iPointerType) return XUI_OK;
    if (event->iType==XUI_EVENT_POINTER_CAPTURE_LOST) {
        finish_resize(v,0);
        return XUI_OK;
    }
    if (event->iType==XUI_EVENT_POINTER_UP && event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    resize_track(v,position);
    if (event->iType==XUI_EVENT_POINTER_UP) finish_resize(v,1);
    return XUI_EVENT_DISPATCH_STOP;
}

static void number_changed(xui_widget widget,float value,void *user)
{
    xide_form_layout_view *v=user;
    if (v->syncing || v->drag.grip) return;
    if (widget==v->numbers[COUNT]) {
        v->count=(int)value;
        if (v->selected>=track_count(v)) v->selected=track_count(v)-1;
        sync_fields(v,1);
        return;
    }
    uid_layout_track *t=&v->tracks[v->selected];
    if (widget==v->numbers[SIZE]) t->value=value;
    else if (widget==v->numbers[MINIMUM]) t->minimum=value;
    else if (widget==v->numbers[MAXIMUM]) t->maximum=value;
    else if (widget==v->numbers[WEIGHT]) t->weight=value;
    v->configured[v->selected]=1;
    enable_fields(v);
    preview_tracks(v);
}

static void mode_changed(xui_widget widget,int index,int value,void *user)
{
    (void)widget; (void)value;
    xide_form_layout_view *v=user;
    if (v->syncing || v->drag.grip || index<0 || index>2) return;
    v->tracks[v->selected].mode=index;
    v->configured[v->selected]=1;
    enable_fields(v);
    preview_tracks(v);
}

static void limit_changed(xui_widget widget,int checked,void *user)
{
    (void)widget;
    xide_form_layout_view *v=user;
    if (v->syncing || v->drag.grip) return;
    uid_layout_track *t=&v->tracks[v->selected];
    t->maximum=checked ? -1 : fmax(t->minimum,xuiNumericInputGetValue(v->numbers[MAXIMUM]));
    v->configured[v->selected]=1;
    sync_fields(v,0);
}

static void cancel(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_layout_view *v=user;
    finish_resize(v,0);
    (void)xideDialogSetOpen(v->window,0);
}

static void sync_count(xide_form_layout_view *v)
{
    v->syncing=1;
    (void)xuiNumericInputSetValue(v->numbers[COUNT],(float)v->count);
    v->syncing=0;
    sync_fields(v,1);
}

static void configure_or_reset_track(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_layout_view *v=user;
    if (v->drag.grip || v->pendingRemoval>=0) return;
    if (v->selected>=v->count) {
        v->count=v->selected+1;
        sync_count(v);
        return;
    }
    if (v->legacyIndex==v->selected) {
        v->legacyIndex=-1;
        v->resetLegacy=1;
    }
    v->tracks[v->selected]=uidLayoutTrackDefault(v->selected);
    v->configured[v->selected]=0;
    sync_fields(v,0);
}

static int commit_fields(xide_form_layout_view *v)
{
    for (int i=NUMBER_COUNT-1;i>=0;--i)
        if (xuiWidgetGetEnabled(v->numbers[i]) && xuiNumericInputCommit(v->numbers[i])) {
            status(v,"请检查输入的尺寸与权重。");
            return 0;
        }
    return 1;
}

static void move_track(xui_widget widget,void *user)
{
    xide_form_layout_view *v=user;
    if (v->drag.grip || v->pendingRemoval>=0 || !commit_fields(v)) return;
    int from=v->selected,to=from+(widget==v->moveBefore ? -1 : 1);
    if (to<0 || to>=v->count) return;
    for (int i=0;i<v->childCount;++i) {
        const layout_child_cell *child=&v->children[i];
        if (child->span>1 && child_occupies(child,from)!=child_occupies(child,to)) {
            char message[UID_ID_CAPACITY+80];
            snprintf(message,sizeof(message),v->column ? "%s 跨列。请先调整跨度，使其保持连续。" :
                "%s 跨行。请先调整跨度，使其保持连续。",child->name);
            status(v,message);
            return;
        }
    }
    for (int i=0;i<v->childCount;++i) {
        layout_child_cell *child=&v->children[i];
        if (child->span==1 && child->index==from) child->index=to;
        else if (child->span==1 && child->index==to) child->index=from;
    }
    uid_layout_track track=v->tracks[from];
    v->tracks[from]=v->tracks[to];
    v->tracks[to]=track;
    v->tracks[from].index=from;
    v->tracks[to].index=to;
    unsigned char configured=v->configured[from];
    v->configured[from]=v->configured[to];
    v->configured[to]=configured;
    if (v->legacyIndex==from) v->legacyIndex=to;
    else if (v->legacyIndex==to) v->legacyIndex=from;
    v->selected=to;
    status(v,"");
    sync_fields(v,1);
}

static void insert_track(xui_widget widget,void *user)
{
    xide_form_layout_view *v=user;
    if (v->drag.grip || v->pendingRemoval>=0 || !commit_fields(v)) return;
    const int last=UID_LAYOUT_TRACK_LIMIT-1;
    if (track_count(v)>=UID_LAYOUT_TRACK_LIMIT || v->configured[last] || v->legacyIndex==last) {
        status(v,v->column ? "已达列数上限。" : "已达行数上限。");
        return;
    }
    int track=v->selected+(widget==v->insertAfter);
    for (int i=last;i>track;--i) {
        v->tracks[i]=v->tracks[i-1];
        v->tracks[i].index=i;
        v->configured[i]=v->configured[i-1];
    }
    v->tracks[track]=uidLayoutTrackDefault(track);
    v->configured[track]=0;
    if (v->legacyIndex>=track) ++v->legacyIndex;
    for (int i=0;i<v->childCount;++i) {
        layout_child_cell *child=&v->children[i];
        if (child->index>=track) ++child->index;
        else if (child_occupies(child,track)) ++child->span;
    }
    /* The empty native table still has one automatic track. */
    if (!v->count && !v->childCount) v->count=2;
    else v->count=v->count>=track ? v->count+1 : track+1;
    v->selected=track;
    status(v,"");
    sync_count(v);
}

static void cancel_removal(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_layout_view *v=user;
    if (v->pendingRemoval<0) return;
    v->selected=v->pendingRemoval;
    v->pendingRemoval=-1;
    status(v,"");
    sync_fields(v,1);
}

static void remove_track(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_layout_view *v=user;
    if (v->drag.grip || !commit_fields(v) || track_count(v)<=1) return;
    int source=v->selected,target=v->selected;
    if (v->pendingRemoval<0) {
        for (int i=0;i<v->childCount;++i) {
            const layout_child_cell *child=&v->children[i];
            if (child->index!=source || child->span!=1) continue;
            v->pendingRemoval=source;
            status(v,v->column ? "请选择目标列，再点击“移到此列并删除”。" : "请选择目标行，再点击“移到此行并删除”。");
            sync_fields(v,1);
            (void)xuiSetFocusWidget(v->app->context,v->list);
            return;
        }
    } else {
        source=v->pendingRemoval;
        if (source==target) return;
        if (target>source) --target;
    }
    const int last=UID_LAYOUT_TRACK_LIMIT-1;
    for (int i=source;i<last;++i) {
        v->tracks[i]=v->tracks[i+1];
        v->tracks[i].index=i;
        v->configured[i]=v->configured[i+1];
    }
    v->tracks[last]=uidLayoutTrackDefault(last);
    v->configured[last]=0;
    if (v->legacyIndex==source) {
        v->legacyIndex=-1;
        v->resetLegacy=1;
    } else if (v->legacyIndex>source) --v->legacyIndex;
    for (int i=0;i<v->childCount;++i) {
        layout_child_cell *child=&v->children[i];
        if (child->index>source) --child->index;
        else if (child_occupies(child,source)) {
            if (child->span>1) --child->span;
            else child->index=target;
        }
    }
    if (source<v->count) --v->count;
    int count=track_count(v);
    v->selected=target<count ? target : count-1;
    v->pendingRemoval=-1;
    status(v,"");
    sync_count(v);
}

static int write_tracks(const xide_form_layout_view *v,char **json,int *invalid)
{
    uid_layout_track tracks[UID_LAYOUT_TRACK_LIMIT];
    uid_layout_axis axis={.items=tracks};
    *invalid=-1;
    for (int i=0;i<UID_LAYOUT_TRACK_LIMIT;++i) {
        if (!v->configured[i] && (i!=v->legacyIndex || i==v->initialLegacyIndex)) continue;
        const uid_layout_track *t=&v->tracks[i];
        if (t->maximum>=0 && t->maximum<t->minimum) {
            *invalid=i;
            return UID_INVALID;
        }
        tracks[axis.count++]=*t;
    }
    return uidLayoutTracksWrite(&axis,json);
}

static void apply(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_layout_view *v=user;
    if (v->drag.grip || v->pendingRemoval>=0) return;
    if (!uidAcceptResult(v->document,v->identity,v->revision)) {
        status(v,"窗体已更新，请重新打开布局编辑器。");
        return;
    }
    if (!commit_fields(v)) return;
    char *json=NULL;
    int invalid;
    int result=write_tracks(v,&json,&invalid);
    if (invalid>=0) {
        select_track(v,invalid);
        status(v,"最大尺寸必须大于或等于最小尺寸。");
        return;
    }
    if (!result) {
        const char *changed=strcmp(json,v->initialTracks) ? json : NULL;
        int clearLegacy=v->resetLegacy || v->legacyIndex!=v->initialLegacyIndex;
        uid_layout_cell_move moves[UID_MAX_NODES];
        int count=0;
        for (int i=0;i<v->childCount;++i) {
            const layout_child_cell *child=&v->children[i];
            if (child->original!=child->index || child->originalSpan!=child->span)
                moves[count++]=(uid_layout_cell_move){.child=child->node,.index=child->index,.span=child->span};
        }
        if (clearLegacy || v->count!=v->initialCount || changed || count)
            result=uidLayoutSetAxisWithChildren(v->document,v->node,v->column,v->count,changed,clearLegacy,moves,count);
    }
    uidFree(json);
    if (result) status(v,"无法保存表格布局。");
    else cancel(NULL,v);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int button(xide_form_layout_view *v,xui_widget *out,const char *label,xui_widget_action_proc action)
{
    const xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=v->app->uiFont,.sText=label};
    TRY(xuiButtonCreate(v->app->context,out,&desc));
    return xuiButtonSetClick(*out,action,v);
}

static int build_sample(xide_form_layout_view *v,int i)
{
    xui_context context=v->app->context;
    TRY(xuiWidgetCreate(context,&v->cells[i]));
    xui_widget cell=v->cells[i];
    TRY(xuiWidgetAddChild(v->preview,cell));
    TRY(xuiWidgetSetLayoutType(cell,XUI_LAYOUT_DOCK));
    TRY(xuiWidgetSetSizeMode(cell,XUI_SIZE_CONTENT,XUI_SIZE_CONTENT));
    TRY(xuiWidgetSetAlign(cell,XUI_ALIGN_STRETCH,XUI_ALIGN_STRETCH));
    const xui_separator_desc_t separator={.iSize=sizeof(separator),.iColor=0x3978C4FFu,.fThickness=3,
        .iOrientation=v->column ? XUI_SEPARATOR_VERTICAL : XUI_SEPARATOR_HORIZONTAL,.iLineStyle=XUI_SEPARATOR_DASH};
    TRY(xuiSeparatorCreate(context,&v->grips[i],&separator));
    xui_widget grip=v->grips[i];
    TRY(xuiWidgetAddChild(cell,grip));
    TRY(xuiWidgetSetDock(grip,v->column ? XUI_DOCK_RIGHT : XUI_DOCK_BOTTOM));
    TRY(xuiWidgetSetPreferredSize(grip,(xui_vec2_t){PREVIEW_GRIP,PREVIEW_GRIP}));
    TRY(xuiWidgetSetSizeMode(grip,XUI_SIZE_FIXED,XUI_SIZE_FIXED));
    TRY(xuiWidgetSetHitTestVisible(grip,1));
    TRY(xuiWidgetSetFocusable(grip,1));
    TRY(xuiWidgetSetTabStop(grip,0));
    TRY(xuiWidgetSetCursorQueryCallback(grip,grip_cursor,v));
    const int events[]={XUI_EVENT_POINTER_DOWN,XUI_EVENT_POINTER_MOVE,XUI_EVENT_POINTER_UP,
        XUI_EVENT_POINTER_CAPTURE_LOST,XUI_EVENT_KEY_DOWN};
    for (size_t e=0;e<sizeof(events)/sizeof(*events);++e)
        TRY(xuiWidgetSetEventHandler(grip,events[e],grip_event,v));
    TRY(button(v,&v->samples[i],"",sample_clicked));
    TRY(xuiWidgetAddChild(cell,v->samples[i]));
    TRY(xuiWidgetSetDock(v->samples[i],XUI_DOCK_FILL));
    return xuiWidgetSetSizeMode(v->samples[i],XUI_SIZE_CONTENT,XUI_SIZE_CONTENT);
}

static int build(xide_form_layout_view *v)
{
    xui_context context=v->app->context;
    xui_font font=v->app->uiFont;
    TRY(xideDialogCreate(v->app,&v->window,v->column ? "表格列布局" : "表格行布局",600,705,14));
    TRY(xideDialogSetCancel(v->window,cancel,v));
    TRY(xideDialogFormBegin(v->window,540,620));
    for (int i=0;i<NUMBER_COUNT;++i) {
        const xui_numeric_input_desc_t desc={.iSize=sizeof(desc),.pFont=font,
            .fMin=i==WEIGHT ? .0001f : 0,.fMax=i==COUNT ? UID_LAYOUT_TRACK_LIMIT : SIZE_LIMIT,
            .fValue=i==COUNT ? (float)v->count : i==WEIGHT ? 1 : 0,
            .fStep=i==WEIGHT ? .1f : 1,.iPrecision=i==COUNT ? 0 : 4,.bInteger=i==COUNT};
        TRY(xuiNumericInputCreate(context,&v->numbers[i],&desc));
        TRY(xuiWidgetSetAccessibleName(v->numbers[i],number_names[i]));
        TRY(xuiNumericInputSetChange(v->numbers[i],number_changed,v));
    }
    TRY(xideDialogFormField(v->window,v->column ? "列数" : "行数",v->numbers[COUNT],NULL,NULL));

    TRY(xuiWidgetCreate(context,&v->previewViewport));
    TRY(xuiWidgetSetLayoutType(v->previewViewport,XUI_LAYOUT_MANUAL));
    TRY(xuiWidgetSetLayoutChildrenCallback(v->previewViewport,arrange_preview,v));
    TRY(xuiWidgetCreate(context,&v->preview));
    TRY(xuiWidgetAddChild(v->previewViewport,v->preview));
    TRY(xuiWidgetSetLayoutType(v->preview,XUI_LAYOUT_TABLE));
    TRY(xuiWidgetSetGap(v->preview,PREVIEW_GAP));
    TRY(xuiWidgetSetOverflow(v->preview,XUI_OVERFLOW_CLIP));
    for (int i=0;i<PREVIEW_COUNT;++i) TRY(build_sample(v,i));
    TRY(xideDialogFormText(v->window,v->column ? "拖动已配置列右侧的虚线调整宽度。" : "拖动已配置行下方的虚线调整高度。"));
    const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&v->list,&list));
    TRY(xuiListViewSetSelect(v->list,list_selected,v));
    const xui_widget panes[]={v->list,v->previewViewport};
    TRY(xideDialogFormRow(v->window,panes,2,200,1));
    TRY(button(v,&v->moveBefore,v->column ? "左移此列" : "上移此行",move_track));
    TRY(button(v,&v->moveAfter,v->column ? "右移此列" : "下移此行",move_track));
    TRY(button(v,&v->insertBefore,v->column ? "在前插入列" : "在前插入行",insert_track));
    TRY(button(v,&v->insertAfter,v->column ? "在后插入列" : "在后插入行",insert_track));
    const xui_widget order[]={v->moveBefore,v->moveAfter,v->insertBefore,v->insertAfter};
    TRY(xideDialogFormRow(v->window,order,4,30,0));
    TRY(button(v,&v->remove,v->column ? "删除此列" : "删除此行",remove_track));
    TRY(button(v,&v->cancelRemoval,"取消选位",cancel_removal));
    const xui_widget remove[]={v->remove,v->cancelRemoval};
    TRY(xideDialogFormRow(v->window,remove,2,30,0));
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&v->status,&label));
    TRY(xuiWidgetSetAccessibleName(v->status,"布局提示"));
    TRY(xideDialogFormBlock(v->window,v->status,24,0));

    const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font};
    TRY(xuiComboBoxCreate(context,&v->mode,&combo));
    TRY(xuiComboBoxSetItems(v->mode,(const char **)mode_names,3));
    TRY(xuiComboBoxSetSelect(v->mode,mode_changed,v));
    TRY(button(v,&v->reset,v->column ? "恢复此列默认" : "恢复此行默认",configure_or_reset_track));
    TRY(xideDialogFormField(v->window,"尺寸模式",v->mode,v->reset,NULL));
    const xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=font,.sText="无上限"};
    TRY(xuiCheckBoxCreate(context,&v->unbounded,&check));
    TRY(xuiCheckBoxSetChange(v->unbounded,limit_changed,v));
    for (int i=SIZE;i<NUMBER_COUNT;++i)
        TRY(xideDialogFormField(v->window,number_names[i],v->numbers[i],i==MAXIMUM ? v->unbounded : NULL,NULL));
    TRY(button(v,&v->cancel,"取消",cancel));
    TRY(button(v,&v->apply,"应用",apply));
    const xui_widget buttons[]={v->cancel,v->apply};
    TRY(xideDialogFormActions(v->window,buttons,2));
    TRY(xideDialogFormEnd(v->window));
    sync_fields(v,1);
    return UID_OK;
}
#undef TRY

int xideFormLayoutViewOpen(xide_form_layout_view **owner,xide_app *app,uid_document *model,
                           uid_id node,int column,xui_widget focus,int track)
{
    if (column<0 || column>1) return UID_INVALID;
    if (xideFormLayoutViewIsOpen(*owner)) return UID_BUSY;
    xideFormLayoutViewDestroy(*owner);
    *owner=NULL;
    xide_form_layout_view *v=calloc(1,sizeof(*v));
    if (!v) return UID_ERROR;
    v->app=app;
    v->document=model;
    v->node=node;
    v->column=column;
    v->identity=uidDocumentId(model);
    v->revision=uidDocumentRevision(model);
    v->legacyIndex=-1;
    v->pendingRemoval=-1;
    uid_layout_axis axis={0};
    int result=uidLayoutGetAxis(model,node,column,&v->count,&axis);
    if (!result) {
        for (int i=0;i<UID_LAYOUT_TRACK_LIMIT;++i)
            v->tracks[i]=uidLayoutTrackDefault(i);
        /* Preview the old single-track setting without adding it to the collection. */
        uid_layout_track legacy;
        if (uidLayoutGetLegacyTrack(model,node,column,&legacy)) {
            v->legacyIndex=legacy.index;
            v->tracks[legacy.index]=legacy;
        }
        for (int i=0;i<axis.count;++i) {
            uid_layout_track t=axis.items[i];
            v->tracks[t.index]=t;
            v->configured[t.index]=1;
        }
        int invalid;
        v->initialCount=v->count;
        v->initialLegacyIndex=v->legacyIndex;
        load_children(v);
        v->selected=track>=0 && track<track_count(v) ? track : 0;
        result=write_tracks(v,&v->initialTracks,&invalid);
        if (!result) result=build(v);
    }
    uidLayoutTracksClear(&axis);
    if (!result) result=xideDialogSetFocusRestore(v->window,focus);
    if (!result) result=xideDialogSetOpen(v->window,1);
    if (result) xideFormLayoutViewDestroy(v);
    else *owner=v;
    return result;
}

int xideFormLayoutViewIsOpen(const xide_form_layout_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormLayoutViewDestroy(xide_form_layout_view *v)
{
    if (!v) return;
    finish_resize(v,0);
    for (int i=0;i<PREVIEW_COUNT;++i) {
        const xui_widget sample[]={v->samples[i],v->grips[i],v->cells[i]};
        for (size_t j=0;j<sizeof(sample)/sizeof(*sample);++j)
            if (sample[j] && !xuiWidgetGetParent(sample[j])) (void)xuiWidgetDestroy(sample[j]);
    }
    const xui_widget controls[]={v->list,v->preview,v->status,v->mode,v->unbounded,v->reset,v->cancel,v->apply,v->moveBefore,v->moveAfter,
        v->insertBefore,v->insertAfter,v->remove,v->cancelRemoval,
        v->numbers[COUNT],v->numbers[SIZE],v->numbers[MINIMUM],v->numbers[MAXIMUM],v->numbers[WEIGHT]};
    for (size_t i=0;i<sizeof(controls)/sizeof(*controls);++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    xideDialogDestroy(v->window);
    uidFree(v->initialTracks);
    free(v);
}

struct xide_form_slot_view {
    xide_app *app;
    uid_document *document;
    uid_id node;
    const char *key;
    uint64_t identity, revision;
    uid_layout_slot_choice choices[UID_MAX_DOCK_WINDOWS];
    int count;
    xui_widget window, list, status, cancel, apply;
};

static void close_slot(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_slot_view *v=user;
    (void)xideDialogSetOpen(v->window,0);
}

static void apply_slot(xui_widget widget,void *user)
{
    (void)widget;
    xide_form_slot_view *v=user;
    if (!uidAcceptResult(v->document,v->identity,v->revision)) {
        (void)xuiLabelSetText(v->status,"窗体已更新，请重新选择容器位置。");
        return;
    }
    int selected=xuiListViewGetSelected(v->list);
    if (selected<0 || selected>=v->count) return;
    int index=uidLayoutSlotIndexForId(v->document,v->node,v->key,v->choices[selected].id);
    int current;
    if (index<0 || !uidLayoutSlotIndex(v->document,v->node,v->key,&current) ||
        (index!=current && uidLayoutMoveSlot(v->document,v->node,v->key,index)!=UID_OK)) {
        (void)xuiLabelSetText(v->status,"无法移动控件，请检查目标位置。");
        return;
    }
    close_slot(NULL,v);
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
static int build_slot(xide_form_slot_view *v,const char *title,int selected_id)
{
    xui_context context=v->app->context;
    xui_font font=v->app->uiFont;
    TRY(xideDialogCreate(v->app,&v->window,title,460,415,14));
    TRY(xideDialogSetCancel(v->window,close_slot,v));
    TRY(xideDialogFormBegin(v->window,410,294));
    const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&v->list,&list));
    TRY(xuiWidgetSetAccessibleName(v->list,title));
    const char *names[UID_MAX_DOCK_WINDOWS];
    int selected=-1;
    for (int i=0;i<v->count;++i) {
        names[i]=v->choices[i].label;
        if (v->choices[i].id==selected_id) selected=i;
    }
    TRY(xuiListViewSetItems(v->list,names,v->count));
    TRY(xuiListViewSetSelected(v->list,selected));
    TRY(xideDialogFormBlock(v->window,v->list,260,1));
    const xui_label_desc_t status={.iSize=sizeof(status),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&v->status,&status));
    TRY(xideDialogFormBlock(v->window,v->status,25,0));
    xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText="取消"};
    TRY(xuiButtonCreate(context,&v->cancel,&button));
    TRY(xuiButtonSetClick(v->cancel,close_slot,v));
    button.sText="应用";
    TRY(xuiButtonCreate(context,&v->apply,&button));
    TRY(xuiButtonSetClick(v->apply,apply_slot,v));
    const xui_widget actions[]={v->cancel,v->apply};
    TRY(xideDialogFormActions(v->window,actions,2));
    TRY(xideDialogFormEnd(v->window));
    return xuiListViewEnsureVisible(v->list,selected);
}
#undef TRY

int xideFormSlotViewOpen(xide_form_slot_view **owner,xide_app *app,uid_document *document,uid_id node,
                         const uid_property_desc *property,xui_widget focus)
{
    if (xideFormSlotViewIsOpen(*owner)) return UID_BUSY;
    xideFormSlotViewDestroy(*owner);
    *owner=NULL;
    xide_form_slot_view *v=calloc(1,sizeof(*v));
    if (!v) return UID_ERROR;
    v->app=app;
    v->document=document;
    v->node=node;
    v->key=property->id;
    v->identity=uidDocumentId(document);
    v->revision=uidDocumentRevision(document);
    int selected;
    v->count=uidLayoutSlotChoices(document,node,v->key,v->choices,&selected);
    int result=v->count ? build_slot(v,property->name,selected) : UID_NOT_FOUND;
    if (!result) result=xideDialogSetFocusRestore(v->window,focus);
    if (!result) result=xideDialogSetOpen(v->window,1);
    if (result) xideFormSlotViewDestroy(v);
    else *owner=v;
    return result;
}

int xideFormSlotViewIsOpen(const xide_form_slot_view *v)
{
    return v && xideDialogIsOpen(v->window);
}

void xideFormSlotViewDestroy(xide_form_slot_view *v)
{
    if (!v) return;
    const xui_widget controls[]={v->list,v->status,v->cancel,v->apply};
    for (size_t i=0;i<sizeof(controls)/sizeof(*controls);++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    xideDialogDestroy(v->window);
    free(v);
}

int xideFormChildDestinationCreate(xide_form_child_destination *draft,xide_app *app,xui_widget form)
{
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,
        .sPlaceholder="删除前，选择子控件的目标位置"};
    int result=xuiComboBoxCreate(app->context,&draft->choice,&desc);
    if (!result) result=xuiWidgetSetAccessibleName(draft->choice,"子控件目标位置");
    if (!result) result=xideDialogFormBlock(form,draft->choice,30,0);
    return result;
}

int xideFormChildDestinationReserved(const xide_form_child_destination *draft,int id)
{
    for (int i=0;i<draft->count;++i)
        if (draft->moves[i].from==id) return 1;
    return 0;
}

void xideFormChildDestinationLoad(xide_form_child_destination *draft,const uid_document *doc,
                                  uid_id owner,int (*slotId)(const char *))
{
    draft->count=draft->source=0;
    for (int i=0;i<uidNodeCount(doc);++i) {
        uid_node_info child;
        if (uidNodeAt(doc,i,&child)!=UID_OK || child.parent!=owner) continue;
        int id=slotId(child.slot);
        if (id>0 && !xideFormChildDestinationReserved(draft,id) && draft->count<UID_MAX_TABS_PAGES)
            draft->moves[draft->count++]=(uid_slot_move){id,id};
    }
}

static int hasDraftChildren(const xide_form_child_destination *draft,int source)
{
    for (int i=0;i<draft->count;++i)
        if (draft->moves[i].to==source) return 1;
    return 0;
}

void xideFormChildDestinationUpdate(xide_form_child_destination *draft,int source,const int *ids,
                                    const char *const *titles,int count)
{
    (void)xuiWidgetSetVisible(draft->choice,count>1 && hasDraftChildren(draft,source));
    int previous=source==draft->source && xuiComboBoxGetSelected(draft->choice)>=0 ?
        xuiComboBoxGetSelectedValue(draft->choice) : 0;
    draft->source=source;
    if (count<=1 || !hasDraftChildren(draft,source)) return;

    xui_combobox_item_t items[UID_MAX_TABS_PAGES];
    char labels[UID_MAX_TABS_PAGES][128];
    int size=0,selected=-1;
    for (int i=0;i<count;++i) {
        if (ids[i]==source) continue;
        const char *title=titles[i];
        size_t length=strcspn(title,"\r\n");
        if (length>108) length=108;
        while (length && ((unsigned char)title[length]&0xc0)==0x80) --length;
        snprintf(labels[size],sizeof(labels[size]),"%d. %.*s%s",i+1,(int)length,title,title[length] ? "…" : "");
        if (ids[i]==previous) selected=size;
        items[size]=(xui_combobox_item_t){.sText=labels[size],.iValue=ids[i],.bEnabled=1};
        ++size;
    }
    if (xuiComboBoxSetItemData(draft->choice,items,size)!=XUI_OK) {
        (void)xuiComboBoxSetSelected(draft->choice,-1);
        return;
    }
    (void)xuiComboBoxSetSelected(draft->choice,selected);
}

int xideFormChildDestinationStage(xide_form_child_destination *draft,int source)
{
    if (!hasDraftChildren(draft,source)) return 1;
    if (draft->source!=source || !xuiWidgetGetVisible(draft->choice) || xuiComboBoxGetSelected(draft->choice)<0)
        return 0;
    int target=xuiComboBoxGetSelectedValue(draft->choice);
    if (target<=0 || target==source) return 0;
    for (int i=0;i<draft->count;++i)
        if (draft->moves[i].to==source) draft->moves[i].to=target;
    return 1;
}
