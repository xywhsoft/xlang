#include "uid_timeline.h"
#include "uid_internal.h"
#include <math.h>
#include <stdlib.h>

const char *const uidTimelineKeys[UID_TIMELINE_PART_COUNT]={
    "data.timelineLayers","data.timelineFrames","data.timelineSpans","data.selection","data.menuTitles"
};
#define MENU(COMMAND,KEY,NAME) {COMMAND,KEY,NAME},
const uid_timeline_menu uidTimelineMenu[UID_TIMELINE_MENU_COUNT]={UID_TIMELINE_MENU_COMMANDS(MENU)};
#undef MENU

int uidTimelinePartLimit(int part)
{
    static const int limits[]={XUI_TIMELINE_LAYER_CAPACITY,XUI_TIMELINE_FRAME_CAPACITY,
        XUI_TIMELINE_SPAN_CAPACITY,XUI_TIMELINE_SELECTION_CAPACITY,UID_TIMELINE_MENU_COUNT};
    return limits[part];
}

uid_timeline_row uidTimelineDefaultRow(int part)
{
    return (uid_timeline_row){.visible=1,.selected=1,.type=part==UID_TIMELINE_FRAMES ? XUI_TIMELINE_FRAME_KEY : 0,
        .color=part==UID_TIMELINE_LAYERS ? 0x4A90E2FFu : 0x317ED6FFu};
}

int uidTimelineRowAppend(uid_timeline_rows *rows,int part,uid_timeline_row row)
{
    int limit=uidTimelinePartLimit(part);
    if (rows->count>=limit) return UID_LIMIT;
    if (rows->count==rows->capacity) {
        int capacity=rows->capacity ? rows->capacity*2 : 8;
        if (capacity>limit) capacity=limit;
        void *items=realloc(rows->items,(size_t)capacity*sizeof(row));
        if (!items) return UID_ERROR;
        rows->items=items;
        rows->capacity=capacity;
    }
    rows->items[rows->count++]=row;
    return UID_OK;
}

void uidTimelineRowsClear(uid_timeline_rows *rows)
{
    free(rows->items);
    *rows=(uid_timeline_rows){0};
}

void uidTimelineDataClear(uid_timeline_data *data)
{
    for (int part=0;part<UID_TIMELINE_PART_COUNT;++part) uidTimelineRowsClear(&data->parts[part]);
}

int uidTimelineReadData(const uid_document *doc,uid_id id,uid_timeline_data *data)
{
    *data=(uid_timeline_data){0};
    for (int part=0;part<UID_TIMELINE_PART_COUNT;++part) {
        uid_value value;
        int result=uidGetProperty(doc,id,uidTimelineKeys[part],&value);
        if (!result) result=uidTimelineRead(value.text,part,&data->parts[part]);
        if (result) { uidTimelineDataClear(data); return result; }
    }
    return UID_OK;
}

int uidTimelineLayerIndex(const uid_timeline_data *data,int layer_id)
{
    const uid_timeline_rows *layers=&data->parts[UID_TIMELINE_LAYERS];
    for (int i=0;i<layers->count;++i)
        if (layers->items[i].id==layer_id) return i;
    return -1;
}

int uidTimelineTargetAt(xui_widget widget,float localX,float localY,uid_timeline_target *target)
{
    xui_timeline_hit_t hit;
    if (xuiTimeLineViewHitTest(widget,localX,localY,&hit)!=XUI_OK || hit.iLayer<0) return 0;
    *target=(uid_timeline_target){.layer=hit.iLayer,.frame=-1,.span=-1};
    switch (hit.iType) {
    case XUI_TIMELINE_HIT_LAYER_NAME:
    case XUI_TIMELINE_HIT_LAYER_ROW:
        return 1;
    case XUI_TIMELINE_HIT_SPAN: {
        uintptr_t tag=(uintptr_t)xuiTimeLineViewGetSpanUserData(widget,hit.iSpanId);
        if (tag && tag<=XUI_TIMELINE_SPAN_CAPACITY) target->span=(int)tag-1;
        target->frame=hit.iFrame;
        return hit.iFrame>=0;
    }
    case XUI_TIMELINE_HIT_FRAME:
    case XUI_TIMELINE_HIT_SELECTION:
        target->frame=hit.iFrame;
        return hit.iFrame>=0;
    default:
        return 0;
    }
}

int uidTimelineTargetRow(const uid_timeline_data *data,int part,const uid_timeline_target *target)
{
    const uid_timeline_rows *layers=&data->parts[UID_TIMELINE_LAYERS];
    if (target->layer<0 || target->layer>=layers->count) return -1;
    if (part==UID_TIMELINE_LAYERS) return target->frame<0 ? target->layer : -1;
    int layer=layers->items[target->layer].id;
    if (part==UID_TIMELINE_SPANS) {
        const uid_timeline_rows *spans=&data->parts[part];
        return target->span>=0 && target->span<spans->count && spans->items[target->span].layer==layer ? target->span : -1;
    }
    if (part==UID_TIMELINE_FRAMES) {
        const uid_timeline_rows *frames=&data->parts[part];
        for (int i=frames->count-1;i>=0;--i)
            if (frames->items[i].layer==layer && frames->items[i].start==target->frame) return i;
    }
    return -1;
}

int uidTimelineStoreParts(uid_document *doc,uid_id id,const uid_timeline_data *data,unsigned mask)
{
    char *json[UID_TIMELINE_PART_COUNT]={0};
    uid_change changes[UID_TIMELINE_PART_COUNT];
    int result=UID_OK,count=0;
    for (int part=0;!result && part<UID_TIMELINE_PART_COUNT;++part) {
        if (!(mask&(1u<<part))) continue;
        result=uidTimelineWrite(&data->parts[part],part,&json[part]);
        if (!result) changes[count++]=(uid_change){id,uidTimelineKeys[part],uidArray(json[part])};
    }
    if (!result && count) result=uidSetProperties(doc,changes,count);
    for (int part=0;part<UID_TIMELINE_PART_COUNT;++part) uidFree(json[part]);
    return result;
}

uid_timeline_layout uidTimelineLayout(const uid_document *doc,uid_id id,float zoom)
{
#define N(KEY,DEFAULT) uid_num(doc,id,KEY,DEFAULT)
    const float extent=XUI_LAYOUT_UNBOUNDED;
    const float max_row=extent/(2*XUI_TIMELINE_LAYER_CAPACITY);
    float min=(float)N("metrics.minFrameWidth",8),max=(float)N("metrics.maxFrameWidth",64);
    float frame=(float)N("metrics.frameWidth",16),row=(float)N("metrics.rowHeight",24);
    float header=(float)N("metrics.layerHeaderWidth",110),ruler=(float)N("metrics.rulerHeight",24),rate=(float)N("value.frameRate",24);
    min=fminf((min>0 ? min : 6)*zoom,extent);
    max=fminf(fmaxf((max>0 ? max : 40)*zoom,min),extent);
    frame=fminf(fmaxf((frame>0 ? frame : 12)*zoom,min),max);
    int frames=(int)fmin(N("data.frameCount",120),floor((double)extent/frame));
    int current=(int)fmin(N("data.currentFrame",24),frames-1);
#define C(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)N(KEY,DEFAULT),
    return (uid_timeline_layout){.frame_count=frames,.current=current,.rate=rate>0 ? rate : 24,
        .header=fminf((header>0 ? header : 160)*zoom,extent/2),.frame=frame,.min_frame=min,.max_frame=max,
        .row=fminf((row>0 ? row : 22)*zoom,max_row),.ruler=fminf((ruler>0 ? ruler : 24)*zoom,extent/2),
        .scrollbar=(int)N("behavior.scrollbarMode",0),.visibility=N("behavior.visibilityFeature",1)!=0,
        .lock=N("behavior.lockFeature",1)!=0,.zoom=zoom,
        .offset_x=(float)fmin(N("value.offsetX",0)*zoom,extent),.offset_y=(float)fmin(N("value.offsetY",0)*zoom,extent),
        .colors={UID_TIMELINE_COLORS(C)}};
#undef C
#undef N
}

float uidTimelineLayerHeight(const uid_timeline_row *row,const uid_timeline_layout *layout)
{
    return row->height>0 ? fminf(row->height*layout->zoom,XUI_LAYOUT_UNBOUNDED/(2*XUI_TIMELINE_LAYER_CAPACITY)) : layout->row;
}

int uidTimelineCreate(xui_context context,xui_font font,xui_widget *out)
{
    const xui_timeline_view_desc_t desc={.iSize=sizeof(desc),.pFont=font,.bShowVisibilityFeature=1,.bShowLockFeature=1};
    return xuiTimeLineViewCreate(context,out,&desc);
}

static int applyStyle(xui_widget widget,const uid_timeline_layout *layout)
{
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
        .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=layout->colors.FIELD}},
    const xui_style_property_t properties[]={UID_TIMELINE_COLORS(COLOR)};
#undef COLOR
    int result=xuiTimeLineViewSetColors(widget,&layout->colors);
    if (!result) result=xuiWidgetSetInlineStyle(widget,properties,sizeof(properties)/sizeof(*properties));
    return result;
}

#define APPLY(call) do { int code_=(call); if (code_) return code_; } while (0)
int uidTimelineApply(xui_widget widget,const uid_timeline_data *data,const uid_timeline_layout *layout,int strict_selection)
{
    APPLY(xuiTimeLineViewClear(widget));
    APPLY(xuiTimeLineViewSetFrameCount(widget,1));
    APPLY(xuiTimeLineViewSetFrameWidthRange(widget,layout->min_frame,layout->max_frame));
    APPLY(xuiTimeLineViewSetMetrics(widget,layout->header,layout->frame,layout->row,layout->ruler));
    APPLY(xuiTimeLineViewSetFrameCount(widget,layout->frame_count));
    APPLY(xuiTimeLineViewSetFrameRate(widget,layout->rate));
    APPLY(xuiTimeLineViewSetCurrentFrame(widget,layout->current));
    APPLY(xuiTimeLineViewSetFeatureFlags(widget,layout->visibility,layout->lock));
    APPLY(xuiTimeLineViewSetScrollbarMode(widget,layout->scrollbar));
    APPLY(applyStyle(widget,layout));
    const uid_timeline_rows *layers=&data->parts[UID_TIMELINE_LAYERS];
    for (int i=0;i<layers->count;++i) {
        const uid_timeline_row *row=&layers->items[i];
        int layer;
        APPLY(xuiTimeLineViewAddLayer(widget,row->text,&layer));
        APPLY(xuiTimeLineViewSetLayerVisible(widget,layer,row->visible));
        APPLY(xuiTimeLineViewSetLayerLocked(widget,layer,row->locked));
        APPLY(xuiTimeLineViewSetLayerHeight(widget,layer,uidTimelineLayerHeight(row,layout)));
        if (row->has_color) APPLY(xuiTimeLineViewSetLayerColor(widget,layer,row->color));
    }
    const uid_timeline_rows *frames=&data->parts[UID_TIMELINE_FRAMES];
    for (int i=0;i<frames->count;++i) {
        const uid_timeline_row *row=&frames->items[i];
        int layer=uidTimelineLayerIndex(data,row->layer);
        if (layer>=0 && row->start<layout->frame_count)
            APPLY(xuiTimeLineViewSetFrame(widget,layer,row->start,row->type,NULL));
    }
    const uid_timeline_rows *spans=&data->parts[UID_TIMELINE_SPANS];
    for (int i=0;i<spans->count;++i) {
        const uid_timeline_row *row=&spans->items[i];
        int layer=uidTimelineLayerIndex(data,row->layer),span;
        if (layer<0) continue;
        APPLY(xuiTimeLineViewAddSpan(widget,layer,row->start,row->end,row->type,row->text,&span));
        /* Native IDs follow the preview order, which can omit dormant authored rows. */
        APPLY(xuiTimeLineViewSetSpanUserData(widget,span,(void*)(uintptr_t)(i+1)));
        if (row->has_color) APPLY(xuiTimeLineViewSetSpanColor(widget,span,row->color));
        if (*row->custom) APPLY(xuiTimeLineViewSetSpanCustomType(widget,span,row->custom));
    }
    const uid_timeline_rows *selection=&data->parts[UID_TIMELINE_SELECTION];
    for (int i=0;i<selection->count;++i) {
        const uid_timeline_row *row=&selection->items[i];
        int layer=uidTimelineLayerIndex(data,row->layer);
        int end_layer=uidTimelineLayerIndex(data,row->end_layer);
        if (layer<0 || end_layer<0) continue;
        int result=xuiTimeLineViewSelectRange(widget,layer,row->start,end_layer,row->end,row->selected);
        if (result && (strict_selection || result!=XUI_ERROR_OUT_OF_MEMORY)) return result;
    }
    for (int i=0;i<UID_TIMELINE_MENU_COUNT;++i) APPLY(xuiTimeLineViewSetMenuTitle(widget,uidTimelineMenu[i].command,""));
    const uid_timeline_rows *menus=&data->parts[UID_TIMELINE_MENUS];
    for (int i=0;i<menus->count;++i)
        APPLY(xuiTimeLineViewSetMenuTitle(widget,menus->items[i].id,menus->items[i].text));
    return XUI_OK;
}
#undef APPLY
