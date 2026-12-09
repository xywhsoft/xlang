#include "uid_layout.h"
#include "uid_internal.h"
#include "uid_popup.h"

#define COUNT(ARRAY) ((int)(sizeof(ARRAY)/sizeof((ARRAY)[0])))
static const uid_choice layoutTypes[]={{"自由",0},{"叠放",1},{"水平排列",2},{"垂直排列",3},
    {"流式",4},{"表格",5},{"停靠",6},{"网格",7},{"固定位置，按轴填充",XUI_LAYOUT_MANUAL_FILL}};
static const uid_choice sizeModes[]={{"固定",0},{"适应内容",1},{"填充",2}};
static const uid_choice flowModes[]={{"块",0},{"行内",1},{"行内块",2},{"不参与",3},{"绝对定位",4}};
static const uid_choice dockModes[]={{"无",0},{"左",1},{"上",2},{"右",3},{"下",4},{"填充",5}};
static const uid_choice overflowModes[]={{"可见",0},{"隐藏",1},{"裁剪",2},{"报告溢出",3}};
static const uid_choice alignModes[]={{"起始",0},{"居中",1},{"末尾",2},{"拉伸",3}};
static const uid_choice layers[]={{"普通",0},{"浮动",1},{"弹出",2},{"模态",3},{"提示",4},{"拖动",5},{"调试",6}};

static int track_options(const uid_document *d,uid_id id,const uid_value *value,void *user)
{
    (void)d; (void)id; (void)user;
    uid_layout_axis axis;
    int result=uidLayoutTracksRead(value->text,&axis);
    uidLayoutTracksClear(&axis);
    return result;
}

#define CHOICES_NULL 0
#define CHOICES_layoutTypes COUNT(layoutTypes)
#define CHOICES_sizeModes COUNT(sizeModes)
#define CHOICES_flowModes COUNT(flowModes)
#define CHOICES_dockModes COUNT(dockModes)
#define CHOICES_overflowModes COUNT(overflowModes)
#define CHOICES_alignModes COUNT(alignModes)
#define CHOICES_layers COUNT(layers)
#define FLAGS_INTEGER UID_INTEGER
#define FLAGS_FACTOR 0
#define FLAGS_PIXEL 0
#define FLAGS_MAXIMUM 0
#define FLAGS_MARGIN 0
#define FLAGS_PADDING 0
#define DESCRIPTOR(KEY,LABEL,GROUP,DEFAULT,MIN,MAX,OPTIONS,OPTION_COUNT,FLAGS) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={UID_NUMBER,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT|FLAGS,.minimum=MIN,.maximum=MAX,.choices=OPTIONS,.choice_count=OPTION_COUNT}
#define NUMBER(KEY,LABEL,GROUP,DEFAULT,MIN,MAX,OPTIONS,FLAGS) \
    DESCRIPTOR(KEY,LABEL,GROUP,DEFAULT,MIN,MAX,OPTIONS,CHOICES_##OPTIONS,FLAGS)
#define FIELD(PART,KIND,MEMBER,KEY,LABEL,DEFAULT,MIN,MAX,OPTIONS) \
    DESCRIPTOR(KEY,LABEL,PART_##PART,DEFAULT,MIN,MAX,OPTIONS,CHOICES_##OPTIONS,FLAGS_##KIND),
#define PART_PLACE "排列与尺寸"
#define PART_CONTENT "内容布局"
#define TABLE "表格布局"
#define SLOT "父容器位置"
#define TRACK_CONFIG(KEY,LABEL) \
    {.id=KEY,.name=LABEL,.category=TABLE,.description=LABEL,.initial={UID_ARRAY,0,"[]"}, \
     .flags=UID_CUSTOM_EDITOR,.validate=track_options}

static const uid_property_desc properties[]={
    UID_LAYOUT_FIELDS(FIELD)
    NUMBER("layout.tableRows","行数",TABLE,1,0,UID_LAYOUT_TRACK_LIMIT,NULL,UID_INTEGER),
    NUMBER("layout.tableColumns","列数",TABLE,1,0,UID_LAYOUT_TRACK_LIMIT,NULL,UID_INTEGER),
    TRACK_CONFIG("layout.tableRowsConfig","编辑行"),
    TRACK_CONFIG("layout.tableColumnsConfig","编辑列"),
    NUMBER("layout.tableTrackRow","单独设置行（从 0 开始）",TABLE,0,0,UID_LAYOUT_TRACK_LIMIT-1,NULL,UID_INTEGER),
    NUMBER("layout.tableRowSizeMode","单行尺寸模式",TABLE,0,0,2,sizeModes,UID_INTEGER),
    NUMBER("layout.tableRowValue","单行尺寸或权重",TABLE,0,0,262144,NULL,0),
    NUMBER("layout.tableTrackColumn","单独设置列（从 0 开始）",TABLE,0,0,UID_LAYOUT_TRACK_LIMIT-1,NULL,UID_INTEGER),
    NUMBER("layout.tableColumnSizeMode","单列尺寸模式",TABLE,0,0,2,sizeModes,UID_INTEGER),
    NUMBER("layout.tableColumnValue","单列尺寸或权重",TABLE,0,0,262144,NULL,0),
    NUMBER("layout.carouselPage","所属轮播页",SLOT,0,0,UID_MAX_TABS_PAGES-1,NULL,UID_INTEGER),
    NUMBER("layout.splitPane","所属分栏",SLOT,0,0,UID_MAX_SPLIT_PANES-1,NULL,UID_INTEGER),
    NUMBER("layout.tabPage","所属选项卡",SLOT,0,0,UID_MAX_TABS_PAGES-1,NULL,UID_INTEGER),
    NUMBER("layout.accordionSection","所属折叠区",SLOT,0,0,UID_MAX_ACCORDION_SECTIONS-1,NULL,UID_INTEGER),
    NUMBER("layout.dockWindow","所属停靠窗口",SLOT,0,0,UID_MAX_DOCK_WINDOWS-1,NULL,UID_INTEGER)
};
#undef FIELD

const uid_property_desc *uidLayoutProperties(int *count)
{
    *count=COUNT(properties);
    return properties;
}

int uidLayoutIsProperty(const char *key)
{
    if (key && !strncmp(key,"layout.",7))
        for (int i=0;i<COUNT(properties);++i) if (!strcmp(key,properties[i].id)) return 1;
    return 0;
}

static const struct {
    const char *key, *parent, *prefix;
    int section_kind;
} slots[]={
    {"layout.carouselPage","xui.carousel","section_",UID_SECTION_CAROUSEL},
    {"layout.splitPane","xui.splitLayout","pane",0},
    {"layout.tabPage","xui.tabs","section_",UID_SECTION_TABS},
    {"layout.accordionSection","xui.accordion","section_",UID_SECTION_ACCORDION},
    {"layout.dockWindow","xui.dockPanel","window_",0}
};

static int slot_kind(const char *key)
{
    if (uidLayoutIsProperty(key))
        for (int i=0;i<COUNT(slots);++i) if (!strcmp(key,slots[i].key)) return i;
    return -1;
}

int uidLayoutIsSlot(const char *key)
{
    return slot_kind(key)>=0;
}

static void slot_label(uid_layout_slot_choice *choice,int id,const char *title)
{
    /* Keep space for an ordinal when two visible titles are identical. */
    const size_t limit=sizeof(choice->label)-24;
    if (!title) title="";
    size_t length=strcspn(title,"\r\n");
    size_t shown=length<limit ? length : limit;
    while (shown && ((unsigned char)title[shown]&0xc0)==0x80) --shown;
    choice->id=id;
    snprintf(choice->label,sizeof(choice->label),"%.*s%s",(int)shown,title,shown<length ? "…" : "");
}

static int slot_ids(const uid_document *d,uid_id child,int kind,int ids[UID_MAX_DOCK_WINDOWS],
                    uid_layout_slot_choice *choices)
{
    uid_node_i *node=uid_node(d,child);
    uid_node_i *parent=node ? uid_node(d,node->parent) : NULL;
    if (kind<0 || !parent || strcmp(parent->type,slots[kind].parent)) return 0;
    int count=0;
    if (slots[kind].section_kind) {
        uid_sections sections;
        if (uidSectionsGet(d,parent->id,slots[kind].section_kind,&sections)!=UID_OK) return 0;
        count=sections.count;
        for (int i=0;i<count;++i) {
            ids[i]=sections.items[i].id;
            if (choices) slot_label(&choices[i],ids[i],sections.items[i].title);
        }
        uidSectionsClear(&sections);
    } else if (kind==1) {
        uid_split_panes panes;
        if (uidSplitPanesGet(d,parent->id,&panes,NULL)!=UID_OK) return 0;
        count=panes.count;
        for (int i=0;i<count;++i) {
            ids[i]=panes.items[i].id;
            if (choices) slot_label(&choices[i],ids[i],panes.items[i].title);
        }
        uidSplitPanesClear(&panes);
    } else {
        uid_value value;
        uid_dock_windows windows;
        if (uidGetProperty(d,parent->id,"windows",&value)!=UID_OK || uidDockWindowsRead(value.text,&windows)!=UID_OK) return 0;
        count=windows.count;
        for (int i=0;i<count;++i) {
            ids[i]=windows.items[i].id;
            if (choices) slot_label(&choices[i],ids[i],windows.items[i].title);
        }
        uidDockWindowsClear(&windows);
    }
    return count;
}

static int current_slot(const uid_document *d,uid_id child,int kind,const int *ids,int count)
{
    for (int i=0;i<count;++i) {
        char slot[UID_ID_CAPACITY];
        snprintf(slot,sizeof(slot),"%s%d",slots[kind].prefix,ids[i]);
        if (!strcmp(slot,uid_node(d,child)->slot)) return i;
    }
    return -1;
}

int uidLayoutSlotChoices(const uid_document *d,uid_id child,const char *key,
                         uid_layout_slot_choice choices[UID_MAX_DOCK_WINDOWS],int *selected_id)
{
    int kind=slot_kind(key);
    int ids[UID_MAX_DOCK_WINDOWS];
    int count=slot_ids(d,child,kind,ids,choices);
    int selected=current_slot(d,child,kind,ids,count);
    if (selected<0) return 0;
    *selected_id=ids[selected];
    unsigned char duplicate[UID_MAX_DOCK_WINDOWS]={0};
    for (int i=0;i<count;++i)
        for (int j=i+1;j<count;++j)
            if (!strcmp(choices[i].label,choices[j].label)) duplicate[i]=duplicate[j]=1;
    for (int i=0;i<count;++i) {
        char *label=choices[i].label;
        size_t length=strlen(label);
        if (!length) snprintf(label,sizeof(choices[i].label),"未命名（%d）",i+1);
        else if (duplicate[i]) snprintf(label+length,sizeof(choices[i].label)-length,"（%d）",i+1);
    }
    return count;
}

int uidLayoutSlotIndexForId(const uid_document *d,uid_id child,const char *key,int id)
{
    int ids[UID_MAX_DOCK_WINDOWS];
    int count=slot_ids(d,child,slot_kind(key),ids,NULL);
    for (int i=0;i<count;++i) if (ids[i]==id) return i;
    return -1;
}

int uidLayoutSlotIndex(const uid_document *d,uid_id child,const char *key,int *index)
{
    int kind=slot_kind(key);
    int ids[UID_MAX_DOCK_WINDOWS];
    int count=slot_ids(d,child,kind,ids,NULL);
    int selected=current_slot(d,child,kind,ids,count);
    if (selected<0) return 0;
    *index=selected;
    return 1;
}

int uidLayoutValidateSlot(const uid_document *d,uid_id child,const char *key,int index)
{
    int ids[UID_MAX_DOCK_WINDOWS];
    return index>=0 && index<slot_ids(d,child,slot_kind(key),ids,NULL) ? UID_OK : UID_INVALID;
}

int uidLayoutMoveSlot(uid_document *d,uid_id child,const char *key,int index)
{
    int kind=slot_kind(key);
    int ids[UID_MAX_DOCK_WINDOWS];
    if (index<0 || index>=slot_ids(d,child,kind,ids,NULL)) return UID_INVALID;
    char slot[UID_ID_CAPACITY];
    snprintf(slot,sizeof(slot),"%s%d",slots[kind].prefix,ids[index]);
    return uidReparentNode(d,child,uid_node(d,child)->parent,slot);
}

int uidLayoutHas(const uid_document *d,uid_id id,const char *key)
{
    uid_node_i *n=uid_node(d,id);
    for (int i=0;n && i<n->property_count;++i)
        if (!strcmp(n->properties[i].id,key)) return 1;
    return 0;
}

int uidLayoutCanPlace(const char *type)
{
    return strcmp(type,"xui.msgTip") && strcmp(type,"xui.msgBox") &&
        strcmp(type,"xui.toast") && strcmp(type,"xui.fileDialog");
}

int uidLayoutCanHost(const char *type)
{
    return uidLayoutCanPlace(type) && strcmp(type,"xui.menu");
}

static int has_content_overflow(const char *type)
{
    /* Match the standalone designer's content host policy. Panel and
       ScrollFrame keep their own client and viewport clipping. */
    return !strcmp(type,"xui.tabs") || !strcmp(type,"xui.window") ||
           !strcmp(type,"xui.scrollView") || !strcmp(type,"xui.dockPanel") ||
           !strcmp(type,"xui.popup");
}

int uidLayoutVisible(const uid_document *d,uid_id id,const char *key)
{
    if (!uidLayoutIsProperty(key)) return 1;
    uid_node_i *n=uid_node(d,id);
    if (!n || !uidLayoutCanPlace(n->type)) return 0;
    int index;
    if (uidLayoutIsSlot(key)) return uidLayoutSlotIndex(d,id,key,&index);
    int is_table_cell=!strncmp(key,"layout.tableCell",16);
    uid_id owner=is_table_cell ? n->parent : id;
    if (!strncmp(key,"layout.table",12))
        return uidLayoutHas(d,id,key) || (owner && uid_num(d,owner,"layout.type",0)==XUI_LAYOUT_TABLE);
    if (uidLayoutHas(d,id,key)) return 1;
    if (!strncmp(key,"layout.padding",14)) return uidLayoutCanHost(n->type);
    const uid_control_desc *control=uidFindControl(d->context,n->type);
    int container=control && (control->flags&UID_CONTAINER);
    if (!strcmp(key,"layout.type") || !strcmp(key,"layout.gap"))
        return container;
    if (!strncmp(key,"layout.grid",11)) return container && uid_num(d,id,"layout.type",0)==XUI_LAYOUT_GRID;
    return 1;
}

uid_layout_track uidLayoutTrackDefault(int index)
{
    return (uid_layout_track){.index=index,.mode=XUI_SIZE_CONTENT,.maximum=-1,.weight=1};
}

static const struct layout_axis_properties {
    const char *count,*config,*index,*mode,*value,*cell,*span;
} axis_properties[]={
    {"layout.tableRows","layout.tableRowsConfig","layout.tableTrackRow",
     "layout.tableRowSizeMode","layout.tableRowValue","layout.tableCellRow","layout.tableCellRowSpan"},
    {"layout.tableColumns","layout.tableColumnsConfig","layout.tableTrackColumn",
     "layout.tableColumnSizeMode","layout.tableColumnValue","layout.tableCellColumn","layout.tableCellColumnSpan"}
};

int uidLayoutAxis(const char *key)
{
    for (int i=0;i<COUNT(axis_properties);++i)
        if (!strcmp(key,axis_properties[i].config)) return i;
    return -1;
}

void uidLayoutClear(uid_layout_settings *settings)
{
    uidLayoutTracksClear(&settings->axes[0]);
    uidLayoutTracksClear(&settings->axes[1]);
}

int uidLayoutGetAxis(const uid_document *d,uid_id id,int column,int *count,uid_layout_axis *axis)
{
    if (column<0 || column>=COUNT(axis_properties)) return UID_INVALID;
    const struct layout_axis_properties *fields=&axis_properties[column];
    *count=(int)uid_num(d,id,fields->count,1);
    uid_value json;
    int result=uidGetProperty(d,id,fields->config,&json);
    return result ? result : uidLayoutTracksRead(json.text,axis);
}

int uidLayoutGetLegacyTrack(const uid_document *d,uid_id id,int column,uid_layout_track *track)
{
    if (column<0 || column>=COUNT(axis_properties)) return 0;
    const struct layout_axis_properties *fields=&axis_properties[column];
    if (!uidLayoutHas(d,id,fields->mode) && !uidLayoutHas(d,id,fields->value)) return 0;
    int index=(int)uid_num(d,id,uidLayoutHas(d,id,fields->index) ? fields->index : fields->cell,0);
    if (index<0 || index>=UID_LAYOUT_TRACK_LIMIT) return 0;
    *track=uidLayoutTrackDefault(index);
    track->mode=(int)uid_num(d,id,fields->mode,XUI_SIZE_FIXED);
    double value=uid_num(d,id,fields->value,0);
    if (track->mode==XUI_SIZE_FILL) track->weight=value>0 ? value : 1;
    else if (track->mode==XUI_SIZE_FIXED) track->value=value;
    return 1;
}

int uidLayoutSetAxisWithChildren(uid_document *d,uid_id id,int column,int count,const char *json,int resetLegacy,
                                 const uid_layout_cell_move *moves,int move_count)
{
    if (column<0 || column>=COUNT(axis_properties) || move_count<0 || move_count>UID_MAX_NODES || (move_count && !moves))
        return UID_INVALID;
    for (int i=0;i<move_count;++i) {
        const uid_node_i *child=uid_node(d,moves[i].child);
        if (!child || child->parent!=id || moves[i].index<0 || moves[i].index>=UID_LAYOUT_TRACK_LIMIT ||
            moves[i].span<=0 || moves[i].span>UID_LAYOUT_TRACK_LIMIT) return UID_INVALID;
    }
    const struct layout_axis_properties *fields=&axis_properties[column];
    int result=uidBegin(d,resetLegacy ? "Restore default table track" : "Edit table tracks");
    if (result) return result;
    if (count!=uid_num(d,id,fields->count,1)) result=uidSetProperty(d,id,fields->count,uidNumber(count));
    if (!result && json) result=!strcmp(json,"[]") ? uidResetProperty(d,id,fields->config) :
        uidSetProperty(d,id,fields->config,uidArray(json));
    if (!result && resetLegacy) result=uidResetProperty(d,id,fields->index);
    if (!result && resetLegacy) result=uidResetProperty(d,id,fields->mode);
    if (!result && resetLegacy) result=uidResetProperty(d,id,fields->value);
    for (int i=0;!result && i<move_count;++i) {
        const uid_layout_cell_move *move=&moves[i];
        if (move->index!=uid_num(d,move->child,fields->cell,0))
            result=uidSetProperty(d,move->child,fields->cell,uidNumber(move->index));
        if (!result && move->span!=uid_num(d,move->child,fields->span,1))
            result=uidSetProperty(d,move->child,fields->span,uidNumber(move->span));
    }
    if (!result) result=uidCommit(d);
    if (result) (void)uidCancel(d);
    return result;
}

int uidLayoutSetAxis(uid_document *d,uid_id id,int column,int count,const char *json,int resetLegacy)
{
    return uidLayoutSetAxisWithChildren(d,id,column,count,json,resetLegacy,NULL,0);
}

static int load_axis(const uid_document *d,uid_id id,int column,int *size,uid_layout_axis *axis)
{
    int result=uidLayoutGetAxis(d,id,column,size,axis);
    uid_layout_track track;
    /* A preview can configure an automatic track without changing the saved axis count. */
    if (result || !uidLayoutGetLegacyTrack(d,id,column,&track)) return result;
    for (int i=0;i<axis->count;++i)
        if (axis->items[i].index==track.index) return UID_OK;
    uid_layout_track *items=realloc(axis->items,(size_t)(axis->count+1)*sizeof(*items));
    if (!items) return UID_ERROR;
    axis->items=items;
    axis->items[axis->count++]=track;
    return UID_OK;
}

#define FIELD_INDEX(KIND,MEMBER) UID_LAYOUT_FIELD_##KIND##_##MEMBER
#define BIT(KIND,MEMBER) (UINT64_C(1)<<FIELD_INDEX(KIND,MEMBER))
int uidLayoutLoad(const uid_document *d,uid_id id,uid_layout_settings *s)
{
    memset(s,0,sizeof(*s));
    uid_node_i *n=uid_node(d,id);
    if (!n) return UID_NOT_FOUND;
    if (!uidLayoutCanPlace(n->type)) return UID_OK;
    int force_fixed=n->parent && uid_num(d,n->parent,"layout.type",0)!=XUI_LAYOUT_MANUAL;
#define FIELD(PART,KIND,MEMBER,KEY,LABEL,DEFAULT,MIN,MAX,OPTIONS) \
    if (uidLayoutHas(d,id,KEY)) { \
        s->active|=BIT(KIND,MEMBER); \
        s->values[FIELD_INDEX(KIND,MEMBER)]=uid_num(d,id,KEY,DEFAULT); \
        if (UID_LAYOUT_##PART==UID_LAYOUT_PLACE) s->place=1; else s->content=1; \
    }
    UID_LAYOUT_FIELDS(FIELD)
#undef FIELD
    /* Popup label records already carry coordinates. The configured layout
       and table tracks describe the host for authored child controls. */
    int popupLabels=!strcmp(n->type,"xui.popup") && !uidPopupHasChildren(d,id);
    if (popupLabels) s->values[FIELD_INDEX(INTEGER,iLayoutType)]=XUI_LAYOUT_MANUAL;
    if (force_fixed) {
        s->place=1;
        if (!(s->active&BIT(INTEGER,iWidthMode))) s->active|=BIT(INTEGER,iWidthMode);
        if (!(s->active&BIT(INTEGER,iHeightMode))) s->active|=BIT(INTEGER,iHeightMode);
    }
    if (s->values[FIELD_INDEX(INTEGER,iLayoutType)]!=XUI_LAYOUT_MANUAL) {
        s->active|=BIT(PIXEL,fGap)|BIT(PADDING,fLeft)|BIT(PADDING,fTop)|BIT(PADDING,fRight)|BIT(PADDING,fBottom);
        if (!(s->active&BIT(INTEGER,iGridColumnCount)) &&
            s->values[FIELD_INDEX(INTEGER,iLayoutType)]==XUI_LAYOUT_GRID) {
            s->active|=BIT(INTEGER,iGridColumnCount);
            s->values[FIELD_INDEX(INTEGER,iGridColumnCount)]=1;
        }
    }
    if (!popupLabels) {
        s->table=uid_num(d,id,"layout.type",0)==XUI_LAYOUT_TABLE;
        for (int i=0;i<COUNT(properties);++i) {
            const char *key=properties[i].id;
            if (!strncmp(key,"layout.table",12) && strncmp(key,"layout.tableCell",16) && uidLayoutHas(d,id,key))
                s->table=1;
        }
    }
    s->host_overflow=(s->active&BIT(INTEGER,iOverflow)) && has_content_overflow(n->type);
    if (s->host_overflow) s->content=1;
    if (!uidLayoutCanHost(n->type)) s->content=s->table=0;
    if (!s->table) return UID_OK;
    int result=load_axis(d,id,0,&s->rows,&s->axes[0]);
    return result ? result : load_axis(d,id,1,&s->columns,&s->axes[1]);
}

int uidLayoutApply(xui_widget w,const uid_layout_settings *s,float zoom,int part)
{
    if (!s->place && !s->content && !s->table) return UID_OK;
    if (!w) return UID_INVALID;
    int result=XUI_OK;
    if (((part&UID_LAYOUT_PLACE) && s->place) || ((part&UID_LAYOUT_CONTENT) && s->content)) {
        xui_layout_t layout=xuiWidgetGetLayout(w);
#define SET_INTEGER(M,V) layout.M=(int)(V)
#define SET_FACTOR(M,V) layout.M=(float)(V)
#define SET_PIXEL(M,V) layout.M=(float)((V)*zoom)
#define SET_MAXIMUM(M,V) layout.M=(V)>0 ? (float)((V)*zoom) : XUI_LAYOUT_UNBOUNDED
#define SET_MARGIN(M,V) layout.tMargin.M=(int)lround((V)*zoom)
#define SET_PADDING(M,V) layout.tPadding.M=(int)lround((V)*zoom)
#define FIELD(PART,KIND,MEMBER,KEY,LABEL,DEFAULT,MIN,MAX,OPTIONS) \
        if ((part&UID_LAYOUT_##PART) && (s->active&BIT(KIND,MEMBER))) \
            SET_##KIND(MEMBER,s->values[FIELD_INDEX(KIND,MEMBER)]);
        UID_LAYOUT_FIELDS(FIELD)
#undef FIELD
        if ((part&UID_LAYOUT_CONTENT) && s->host_overflow)
            SET_INTEGER(iOverflow,s->values[FIELD_INDEX(INTEGER,iOverflow)]);
        layout.fMaxWidth=fmaxf(layout.fMinWidth,layout.fMaxWidth);
        layout.fMaxHeight=fmaxf(layout.fMinHeight,layout.fMaxHeight);
        result=xuiWidgetSetLayout(w,&layout);
    }
    if (result || !s->table || !(part&UID_LAYOUT_CONTENT)) return result;
    result=xuiWidgetSetTableSize(w,s->rows,s->columns);
    for (int column=0;column<2 && !result;++column) {
        const uid_layout_axis *axis=&s->axes[column];
        int size=column ? s->columns : s->rows;
        for (int i=0;i<axis->count && !result;++i) {
            const uid_layout_track *track=&axis->items[i];
            if (track->index>=size) continue;
            const xui_table_track_t native={
                .iSizeMode=track->mode,.fValue=(float)(track->value*zoom),
                .fMin=(float)(track->minimum*zoom),
                .fMax=track->maximum>=0 ? (float)(track->maximum*zoom) : XUI_LAYOUT_UNBOUNDED,
                .fWeight=(float)track->weight,.fShrink=1
            };
            result=column ? xuiWidgetSetTableColumn(w,track->index,&native) : xuiWidgetSetTableRow(w,track->index,&native);
        }
    }
    return result;
}
