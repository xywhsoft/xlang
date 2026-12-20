#include "uid_common.h"
#include "uid_internal.h"
#include "uid_layout.h"
#include "xrt.h"
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>

#define COUNT(A) ((int)(sizeof(A)/sizeof((A)[0])))
static const uid_choice ime[]={{"禁用",XUI_IME_DISABLED},{"启用",XUI_IME_ENABLED},{"自动",XUI_IME_AUTO}};
static const uid_choice anchors[]={{"下方",0},{"上方",1},{"右侧",2},{"左侧",3},{"跟随光标",4}};
static const uid_choice policies[]={{"无缓存",XUI_CACHE_POLICY_NONE},{"缓存自身",XUI_CACHE_POLICY_SELF},
    {"缓存子树",XUI_CACHE_POLICY_SUBTREE},{"自动",XUI_CACHE_POLICY_AUTO}};
static const uid_choice fonts[]={{"自动识别",0},{"TTF",XUI_FONT_FORMAT_TTF},{"XRF",XUI_FONT_FORMAT_XRF}};

int uidCommonParseColor(const char *text,uint32_t *rgba)
{
    if (!text || *text!='#') return 0;
    const char *digits=text+1;
    size_t length=strspn(digits,"0123456789abcdefABCDEF");
    if ((length!=6 && length!=8) || digits[length]) return 0;
    uint32_t value=(uint32_t)strtoul(digits,NULL,16);
    if (rgba) *rgba=length==6 ? (value<<8)|255u : value;
    return 1;
}

int uidCommonParseInteger(const char *text,int64_t minimum,int64_t maximum,int64_t *value)
{
    if (!text || !*text) return 0;
    char *end;
    errno=0;
    int64_t parsed=strtoll(text,&end,10);
    if (end==text || *end || errno==ERANGE || parsed<minimum || parsed>maximum) return 0;
    if (value) *value=parsed;
    return 1;
}

int uidCommonIntegerEditor(double minimum,double maximum)
{
    /* The native numeric editor stores binary32 values. Keep wider integer ranges exact. */
    return minimum>=-16777216.0 && maximum<=16777216.0 ? XUI_TABLE_CELL_TYPE_INT : XUI_TABLE_CELL_TYPE_TEXT;
}

int uidCommonConfigureRgba(xui_widget grid,int property)
{
    const xui_table_grid_editor_config_t config={.bAlphaEnabled=1};
    return xuiPropertyGridSetEditorConfig(grid,property,&config);
}

static int rows_value(const uid_document *doc,uid_id id,const uid_value *value,void *user)
{
    (void)doc; (void)id;
    uid_common_rows rows;
    int kind=(int)(intptr_t)user;
    int result=uidCommonRowsRead(value->text,kind,&rows);
    uidCommonRowsClear(&rows);
    return result;
}

#define DESCR(KEY,LABEL,GROUP,KIND,VALUE,MIN,MAX,CHECK,CHOICES,N,FLAGS,TEXT,USER) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={KIND,VALUE,TEXT}, \
     .minimum=MIN,.maximum=MAX,.flags=FLAGS,.validate=CHECK,.choices=CHOICES,.choice_count=N,.user=USER}
#define SCALAR(KEY,LABEL,GROUP,KIND,DEF,MIN,MAX,CHECK) \
    DESCR(KEY,LABEL,GROUP,KIND,DEF,MIN,MAX,CHECK,NULL,0,UID_MULTIEDIT,NULL,NULL)
#define TEXT(KEY,LABEL,GROUP,FLAGS) DESCR(KEY,LABEL,GROUP,UID_STRING,0,0,0,NULL,NULL,0,FLAGS,"",NULL)
#define LIST(KEY,LABEL,GROUP,PART) DESCR(KEY,LABEL,GROUP,UID_ARRAY,0,0,0,rows_value,NULL,0,UID_CUSTOM_EDITOR,"[]",(void *)(intptr_t)PART)
#define BOOL(KEY,LABEL,GROUP,DEF) SCALAR(KEY,LABEL,GROUP,UID_BOOL,DEF,0,1,NULL)
#define NUMBER(KEY,LABEL,GROUP,DEF,MIN,MAX) SCALAR(KEY,LABEL,GROUP,UID_NUMBER,DEF,MIN,MAX,NULL)
#define INT(KEY,LABEL,GROUP,DEF,MAX) \
    DESCR(KEY,LABEL,GROUP,UID_NUMBER,DEF,0,MAX,NULL,NULL,0,UID_MULTIEDIT|UID_INTEGER,NULL,NULL)
#define ENUM(KEY,LABEL,GROUP,DEF,V) \
    DESCR(KEY,LABEL,GROUP,UID_NUMBER,DEF,0,INT_MAX,NULL,V,COUNT(V),UID_MULTIEDIT|UID_INTEGER,NULL,NULL)
#define INPUT(KEY,LABEL,KIND,DEF,MIN,MAX,METHOD,STATUS,FOCUS) \
    DESCR(KEY,LABEL,"输入与焦点",KIND,DEF,MIN,MAX,NULL,NULL,0,UID_MULTIEDIT|(KIND==UID_NUMBER?UID_INTEGER:0),NULL,NULL),
#define TIP "工具提示"
#define STYLE "样式"
#define CACHE "渲染缓存"
#define FONT "字体"
static const uid_property_desc properties[]={
    UID_COMMON_INPUT(INPUT)
    ENUM("common.imeMode","输入法模式","输入与焦点",XUI_IME_AUTO,ime),
    TEXT("common.tooltipText","提示文字",TIP,UID_MULTIEDIT|UID_CUSTOM_EDITOR),
    ENUM("common.tooltipAnchor","位置",TIP,0,anchors),
    BOOL("common.tooltipFollowCursor","随光标移动",TIP,0),
    NUMBER("common.tooltipDelay","延时（秒）",TIP,.35,0,3600),
    NUMBER("common.tooltipOffsetX","水平偏移",TIP,0,-262144,262144),
    NUMBER("common.tooltipOffsetY","垂直偏移",TIP,6,-262144,262144),
    BOOL("common.tooltipCustomAnchor","自定义锚定矩形",TIP,0),
    NUMBER("common.tooltipAnchorX","锚点 X",TIP,0,-262144,262144),
    NUMBER("common.tooltipAnchorY","锚点 Y",TIP,0,-262144,262144),
    NUMBER("common.tooltipAnchorW","锚点宽度",TIP,0,0,262144),
    NUMBER("common.tooltipAnchorH","锚点高度",TIP,0,0,262144),
    TEXT("style.name","命名样式",STYLE,UID_MULTIEDIT),
    LIST("style.classes","样式类",STYLE,UID_COMMON_CLASSES),
    INT("style.stateId","预览状态位",STYLE,0,UINT32_MAX),
    LIST("style.inlineProperties","内联样式",STYLE,UID_COMMON_STYLES),
    ENUM("cache.policy","缓存策略",CACHE,0,policies),
    BOOL("cache.updateAllStates","同时重绘全部状态",CACHE,0),
    BOOL("cache.clearOnUpdate","重绘前清除",CACHE,0),
    BOOL("cache.pinned","保留缓存",CACHE,0),
    SCALAR("cache.clearColor","清除颜色",CACHE,UID_COLOR,0,0,UINT32_MAX,NULL),
    INT("cache.tileWidth","分块宽度",CACHE,0,INT_MAX),
    INT("cache.tileHeight","分块高度",CACHE,0,INT_MAX),
    INT("cache.maxBytes","最大字节数",CACHE,0,INT_MAX),
    INT("cache.stateCount","状态数量（0 为默认）",CACHE,0,INT_MAX),
    LIST("cache.stateIds","编辑缓存状态",CACHE,UID_COMMON_CACHE),
    TEXT("font.name","注册字体名称",FONT,UID_MULTIEDIT),
    TEXT("font.path","字体文件",FONT,UID_CUSTOM_EDITOR),
    NUMBER("font.size","文件字号",FONT,13,1,512),
    ENUM("font.format","文件格式",FONT,0,fonts)
};
#undef INPUT

const uid_property_desc *uidCommonProperties(int *count)
{
    *count=COUNT(properties);
    return properties;
}

int uidCommonIsProperty(const char *key)
{
    if (!key || (strncmp(key,"common.",7) && strncmp(key,"style.",6) && strncmp(key,"cache.",6) && strncmp(key,"font.",5)))
        return 0;
    for (int i=0;i<COUNT(properties);++i) if (!strcmp(properties[i].id,key)) return 1;
    return 0;
}

int uidCommonIsFont(const char *key) { return !strncmp(key,"font.",5); }

int uidCommonRowsKind(const char *key)
{
    if (!strcmp(key,"style.classes")) return UID_COMMON_CLASSES;
    if (!strcmp(key,"style.inlineProperties")) return UID_COMMON_STYLES;
    if (!strcmp(key,"cache.stateIds")) return UID_COMMON_CACHE;
    return -1;
}

void uidCommonRowsClear(uid_common_rows *rows)
{
    for (int i=0;i<rows->count;++i) {
        free(rows->items[i].name);
        free(rows->items[i].text);
    }
    *rows=(uid_common_rows){0};
}

static int row_valid(const uid_common_row *row,int kind)
{
    if (kind==UID_COMMON_CACHE)
        return row->index>=0 && row->index<INT_MAX &&
               isfinite(row->number) && row->number>=0 && row->number<=UINT32_MAX && floor(row->number)==row->number;
    if (!row->name || !*row->name || strlen(row->name)>63) return 0;
    if (kind==UID_COMMON_CLASSES) {
        for (const unsigned char *p=(const unsigned char *)row->name;*p;++p)
            if (isspace(*p) || *p==',' || *p==';') return 0;
        return 1;
    }
    if (row->type<XUI_STYLE_VALUE_NONE || row->type>XUI_STYLE_VALUE_TOKEN ||
        (row->flags&~XUI_WIDGET_DIRTY_ALL)) return 0;
    switch (row->type) {
    case XUI_STYLE_VALUE_NONE: return 1;
    case XUI_STYLE_VALUE_STRING:
    case XUI_STYLE_VALUE_TOKEN: return row->text && strlen(row->text)<=UID_MAX_TEXT;
    case XUI_STYLE_VALUE_INT:
        return isfinite(row->number) && row->number>=INT_MIN && row->number<=INT_MAX && floor(row->number)==row->number;
    case XUI_STYLE_VALUE_BOOL: return row->number==0 || row->number==1;
    case XUI_STYLE_VALUE_COLOR:
        return isfinite(row->number) && row->number>=0 && row->number<=UINT32_MAX && floor(row->number)==row->number;
    default: return isfinite(row->number) && fabs(row->number)<=FLT_MAX;
    }
}

static xvalue *get(const xvalue *v,const char *key)
{
    return xrtValueObjectGet(v,(xstrview){key,strlen(key)});
}

static char *copy_string(const xvalue *v,size_t max)
{
    xstrview s;
    if (!v || xrtValueType(v)!=XVALUE_STRING || !xrtValueGetString(v,&s) ||
        s.Size>max || memchr(s.Data,0,s.Size)) return NULL;
    char *text=malloc(s.Size+1);
    if (text) { memcpy(text,s.Data,s.Size); text[s.Size]=0; }
    return text;
}

static int integer(const xvalue *v,int64 *n)
{
    return v && xrtValueType(v)==XVALUE_INT && xrtValueGetInt(v,n);
}

static int row_read(const xvalue *value,int kind,uid_common_row *row)
{
    if (kind==UID_COMMON_CLASSES) {
        row->name=copy_string(value,63);
        return row_valid(row,kind);
    }
    if (!value || xrtValueType(value)!=XVALUE_OBJECT) return 0;
    int64 number,kind_value;
    if (kind==UID_COMMON_CACHE) {
        if (!integer(get(value,"index"),&number) || number<0 || number>=INT_MAX) return 0;
        row->index=(int)number;
        if (!integer(get(value,"id"),&number) || number<0 || number>UINT32_MAX) return 0;
        row->number=(double)number;
        return 1;
    }
    row->name=copy_string(get(value,"name"),63);
    if (!integer(get(value,"type"),&kind_value) || kind_value<0 || kind_value>XUI_STYLE_VALUE_TOKEN) return 0;
    row->type=(int)kind_value;
    xvalue *flags=get(value,"dirty");
    if (flags) {
        if (!integer(flags,&number) || number<0 || number>XUI_WIDGET_DIRTY_ALL) return 0;
        row->flags=(uint32_t)number;
    }
    xvalue *argument=get(value,"value");
    if (row->type==XUI_STYLE_VALUE_STRING || row->type==XUI_STYLE_VALUE_TOKEN)
        row->text=copy_string(argument,UID_MAX_TEXT);
    else if (row->type!=XUI_STYLE_VALUE_NONE) {
        bool flag;
        if (row->type==XUI_STYLE_VALUE_BOOL && argument && xrtValueType(argument)==XVALUE_BOOL && xrtValueGetBool(argument,&flag))
            row->number=flag;
        else if (integer(argument,&number)) row->number=(double)number;
        else if (row->type!=XUI_STYLE_VALUE_FLOAT || !argument || xrtValueType(argument)!=XVALUE_FLOAT ||
                 !xrtValueGetFloat(argument,&row->number)) return 0;
    }
    return row_valid(row,kind);
}

static int normalize_cache_rows(uid_common_rows *rows)
{
    /* Older files could repeat a slot. Their last entry supplied its value. */
    int used=0;
    for (int i=0;i<rows->count;++i) {
        int slot=0;
        while (slot<used && rows->items[slot].index!=rows->items[i].index) ++slot;
        rows->items[slot]=rows->items[i];
        if (slot==used) ++used;
    }
    rows->count=used;
    for (int i=1;i<used;++i)
        for (int j=0;j<i;++j)
            if (rows->items[i].number==rows->items[j].number) return UID_CONFLICT;
    return UID_OK;
}

int uidCommonRowsRead(const char *json,int kind,uid_common_rows *rows)
{
    *rows=(uid_common_rows){0};
    if (kind<0 || kind>UID_COMMON_CACHE || !uid_array_valid(json)) return UID_INVALID;
    xvalue *root=xrtJsonParse((xstrview){json,strlen(json)});
    if (!root) return UID_ERROR;
    size_t count=xrtValueCount(root);
    int result=count>UID_COMMON_ROW_LIMIT ? UID_LIMIT : UID_OK;
    for (size_t i=0;!result && i<count;++i)
        if (!row_read(xrtValueArrayAt(root,i),kind,&rows->items[rows->count++])) result=UID_INVALID;
    xrtValueRelease(root);
    if (!result && kind==UID_COMMON_CACHE) result=normalize_cache_rows(rows);
    if (result) uidCommonRowsClear(rows);
    return result;
}

int uidCommonRowsWrite(const uid_common_rows *rows,int kind,char **json)
{
    *json=NULL;
    if (kind<0 || kind>UID_COMMON_CACHE || rows->count<0 || rows->count>UID_COMMON_ROW_LIMIT) return UID_INVALID;
    uid_builder b={0};
    uid_append(&b,"[");
    for (int i=0;i<rows->count;++i) {
        const uid_common_row *row=&rows->items[i];
        if (!row_valid(row,kind)) { free(b.text); return UID_INVALID; }
        if (i) uid_append(&b,",");
        if (kind==UID_COMMON_CLASSES) uid_quote(&b,row->name);
        else if (kind==UID_COMMON_CACHE) uid_append(&b,"{\"index\":%d,\"id\":%.0f}",row->index,row->number);
        else {
            uid_append(&b,"{\"name\":");
            uid_quote(&b,row->name);
            uid_append(&b,",\"type\":%d,\"dirty\":%u,\"value\":",row->type,(unsigned)row->flags);
            if (row->type==XUI_STYLE_VALUE_STRING || row->type==XUI_STYLE_VALUE_TOKEN) uid_quote(&b,row->text);
            else if (row->type==XUI_STYLE_VALUE_NONE) uid_append(&b,"null");
            else uid_append(&b,"%.17g",row->number);
            uid_append(&b,"}");
        }
    }
    uid_append(&b,"]");
    if (b.error) free(b.text); else *json=b.text;
    return b.error;
}

static int has_prefix(const uid_document *doc,uid_id id,const char *prefix)
{
    uid_node_i *node=uid_node(doc,id);
    size_t size=strlen(prefix);
    for (int i=0;node && i<node->property_count;++i)
        if (!strncmp(node->properties[i].id,prefix,size)) return 1;
    return 0;
}

int uidCommonUses(const uid_document *doc,uid_id id)
{
    return has_prefix(doc,id,"common.") || has_prefix(doc,id,"style.") || has_prefix(doc,id,"cache.");
}

int uidCommonHasTooltip(const uid_document *doc,uid_id id) { return has_prefix(doc,id,"common.tooltip"); }

xui_tooltip_desc_t uidCommonTooltip(const uid_document *doc,uid_id id,float zoom)
{
#define N(KEY,DEF) uid_num(doc,id,"common.tooltip" KEY,DEF)
    return (xui_tooltip_desc_t){.iSize=sizeof(xui_tooltip_desc_t),.iType=XUI_TOOLTIP_TEXT,
        .sText=uid_text(doc,id,"common.tooltipText",""),.iAnchor=(int)N("Anchor",0),
        .bCustomAnchorRect=N("CustomAnchor",0)!=0,
        .tAnchorRect={(int)lround(N("AnchorX",0)*zoom),(int)lround(N("AnchorY",0)*zoom),
                      (int)lround(N("AnchorW",0)*zoom),(int)lround(N("AnchorH",0)*zoom)},
        .fOffsetX=(float)(N("OffsetX",0)*zoom),.fOffsetY=(float)(N("OffsetY",6)*zoom),
        .fDelay=(float)N("Delay",.35),.bFollowCursor=N("FollowCursor",0)!=0};
#undef N
}

int uidCommonHasCache(const uid_document *doc,uid_id id)
{
    for (int i=0;i<COUNT(properties);++i) {
        const char *key=properties[i].id;
        if (!strncmp(key,"cache.",6) && strncmp(key,"cache.state",11) && uidLayoutHas(doc,id,key)) return 1;
    }
    return 0;
}

uid_cache_flag_overrides uidCommonCacheFlags(const uid_document *doc,uid_id id)
{
    uid_cache_flag_overrides overrides={0};
#define FLAG(KEY,BIT) \
    if (uidLayoutHas(doc,id,KEY)) { \
        overrides.mask|=BIT; \
        if (uid_num(doc,id,KEY,0)) overrides.values|=BIT; \
    }
    UID_CACHE_FLAGS(FLAG)
#undef FLAG
#ifdef XUI_CACHE_DRAW_UNCACHED
    if (uidLayoutHas(doc,id,"cache.policy")) {
        overrides.mask|=XUI_CACHE_DRAW_UNCACHED;
        if (uid_num(doc,id,"cache.policy",XUI_CACHE_POLICY_NONE)==XUI_CACHE_POLICY_NONE)
            overrides.values|=XUI_CACHE_DRAW_UNCACHED;
    }
#endif
    return overrides;
}

static int apply_cache_policy(xui_widget widget,const uid_document *doc,uid_id id)
{
    xui_cache_policy_t policy=xuiWidgetGetCachePolicy(widget);
#define FIELD(KEY,MEMBER,CTYPE,XLTYPE,VALUE) \
    if (uidLayoutHas(doc,id,KEY)) policy.MEMBER=(CTYPE)uid_num(doc,id,KEY,0);
    UID_CACHE_FIELDS(FIELD)
#undef FIELD
    uid_cache_flag_overrides flags=uidCommonCacheFlags(doc,id);
    policy.iFlags=(policy.iFlags&~flags.mask)|flags.values;
    return xuiWidgetSetCachePolicy(widget,&policy);
}

int uidCommonCacheProperty(xui_widget widget,const char *key,uid_value *value)
{
    if (!widget) return 0;
    xui_cache_policy_t policy=xuiWidgetGetCachePolicy(widget);
#define FIELD(KEY,MEMBER,CTYPE,XLTYPE,VALUE) \
    if (!strcmp(key,KEY)) { *value=VALUE(policy.MEMBER); return 1; }
    UID_CACHE_FIELDS(FIELD)
#undef FIELD
#define FLAG(KEY,BIT) \
    if (!strcmp(key,KEY)) { *value=uidBool((policy.iFlags&BIT)!=0); return 1; }
    UID_CACHE_FLAGS(FLAG)
#undef FLAG
    return 0;
}

int uidCommonCacheCount(const uid_document *doc,uid_id id,const uid_common_rows *rows,int nativeCount)
{
    int count=(int)uid_num(doc,id,"cache.stateCount",0);
    if (!count) count=nativeCount;
    for (int i=0;i<rows->count;++i)
        if (rows->items[i].index>=count) count=rows->items[i].index+1;
    return count;
}

static int cache_id_used(const uint32_t *ids,int count,uint32_t value)
{
    for (int i=0;i<count;++i)
        if (ids[i]==value) return 1;
    return 0;
}

static int apply_cache_states(xui_widget widget,int count,const uid_common_rows *rows)
{
    if (!rows->count) return xuiWidgetSetCacheStateCount(widget,count);
    if ((size_t)count>SIZE_MAX/(2*sizeof(uint32_t))) return UID_LIMIT;
    uint32_t *before=malloc((size_t)count*2*sizeof(*before));
    if (!before) return UID_ERROR;
    uint32_t *wanted=before+count;
    int result=xuiWidgetSetCacheStateCount(widget,count);
    if (!result) {
        for (int i=0;i<count;++i) before[i]=wanted[i]=xuiWidgetGetCacheStateId(widget,i);
        for (int i=0;i<rows->count;++i) wanted[rows->items[i].index]=(uint32_t)rows->items[i].number;

        /* An authored ID takes precedence over a conflicting inherited ID. */
        uint32_t available=(uint32_t)count;
        for (int i=0;i<rows->count;++i) {
            int slot=rows->items[i].index;
            uint32_t id=wanted[slot];
            for (int j=0;j<count;++j) {
                if (j==slot || wanted[j]!=id) continue;
                while (cache_id_used(wanted,count,available)) ++available;
                wanted[j]=available++;
            }
        }

        /* Reserve IDs outside both mappings so swaps never collide. */
        uint32_t spare=UINT32_MAX;
        for (int i=0;!result && i<count;++i) {
            if (wanted[i]==before[i]) continue;
            while (cache_id_used(before,count,spare) || cache_id_used(wanted,count,spare)) --spare;
            result=xuiWidgetSetCacheStateId(widget,i,spare--);
        }
        for (int i=0;!result && i<count;++i)
            if (wanted[i]!=before[i]) result=xuiWidgetSetCacheStateId(widget,i,wanted[i]);
    }
    free(before);
    return result;
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while(0)
static int apply_rows(xui_widget w,const uid_document *doc,uid_id id,const char *key)
{
    int kind=uidCommonRowsKind(key);
    uid_value value;
    int result=uidGetProperty(doc,id,key,&value);
    if (result || value.kind!=UID_ARRAY) return result ? result : UID_INVALID;
    uid_common_rows rows;
    result=uidCommonRowsRead(value.text,kind,&rows);
    if (result) return result;
    if (kind==UID_COMMON_CLASSES) {
        xuiWidgetClearStyleClasses(w);
        for (int i=0;!result && i<rows.count;++i) result=xuiWidgetAddStyleClass(w,rows.items[i].name);
    } else if (kind==UID_COMMON_CACHE) {
        int count=uidCommonCacheCount(doc,id,&rows,xuiWidgetGetCacheStateCount(w));
        result=apply_cache_states(w,count,&rows);
    }
    uidCommonRowsClear(&rows);
    return result;
}

static int apply_inline_styles(xui_widget widget,const uid_document *doc,uid_id id,
                               const xui_style_property_t *preview,int count)
{
    uid_value value;
    int result=uidGetProperty(doc,id,"style.inlineProperties",&value);
    if (result || value.kind!=UID_ARRAY) return result ? result : UID_INVALID;
    uid_common_rows rows;
    result=uidCommonRowsRead(value.text,UID_COMMON_STYLES,&rows);
    if (result) return result;
    xui_style_property_t entries[UID_MAX_PROPERTIES];
    if (count+rows.count>UID_MAX_PROPERTIES) {
        uidCommonRowsClear(&rows);
        return UID_LIMIT;
    }
    int total=0;
    for (int i=0;i<count;++i) {
        int authored=0;
        for (int j=0;j<rows.count;++j)
            authored|=!strcmp(preview[i].sName,rows.items[j].name);
        if (!authored) entries[total++]=preview[i];
    }
    for (int i=0;i<rows.count;++i) {
        const uid_common_row *r=&rows.items[i];
        entries[total++]=(xui_style_property_t){.iSize=sizeof(*entries),.sName=r->name,.iDirtyFlags=r->flags,
            .tValue={.iSize=sizeof(xui_style_value_t),.iType=r->type,.sText=r->text,
                .iInt=(r->type==XUI_STYLE_VALUE_INT || r->type==XUI_STYLE_VALUE_BOOL) ? (int)r->number : 0,
                .fFloat=r->type==XUI_STYLE_VALUE_FLOAT ? (float)r->number : 0,
                .iColor=r->type==XUI_STYLE_VALUE_COLOR ? (uint32_t)r->number : 0}};
    }
    result=xuiWidgetSetInlineStyle(widget,entries,total);
    uidCommonRowsClear(&rows);
    return result;
}

int uidCommonApplyStyles(xui_widget w,const uid_document *doc,uid_id id,
                         const xui_style_property_t *previewStyles,int previewCount)
{
    if (uidLayoutHas(doc,id,"style.name")) TRY(xuiWidgetSetStyleName(w,uid_text(doc,id,"style.name","")));
    if (uidLayoutHas(doc,id,"style.classes")) TRY(apply_rows(w,doc,id,"style.classes"));
    if (uidLayoutHas(doc,id,"style.inlineProperties"))
        return apply_inline_styles(w,doc,id,previewStyles,previewCount);
    return previewCount ? xuiWidgetSetInlineStyle(w,previewStyles,previewCount) : UID_OK;
}

typedef struct uid_focus_part {
    const char *type, *accessor;
    xui_widget (*get)(xui_widget);
} uid_focus_part;

static const uid_focus_part *focus_part(const uid_document *doc,uid_id id)
{
    static const uid_focus_part parts[]={
        {"xui.numericInput","getInputWidget",xuiNumericInputGetInputWidget},
        {"xui.tagInput","getInputWidget",xuiTagInputGetInputWidget},
        {"xui.comboBox","getInputWidget",xuiComboBoxGetInputWidget},
        {"xui.tableGrid","getTableView",xuiTableGridGetTableView},
        {"xui.propertyGrid","getTableView",xuiPropertyGridGetTableView}
    };
    const uid_node_i *node=uid_node(doc,id);
    if (!node) return NULL;
    if (!strcmp(node->type,"xui.comboBox") &&
        uid_num(doc,id,"behavior.mode",XUI_COMBOBOX_MODE_SELECT)!=XUI_COMBOBOX_MODE_EDIT)
        return NULL;
    for (size_t i=0;i<sizeof(parts)/sizeof(*parts);++i)
        if (!strcmp(node->type,parts[i].type)) return &parts[i];
    return NULL;
}

const char *uidCommonFocusAccessor(const uid_document *doc,uid_id id)
{
    const uid_focus_part *part=focus_part(doc,id);
    return part ? part->accessor : NULL;
}

int uidCommonHasFocus(const uid_document *doc,uid_id id)
{
    return uidLayoutHas(doc,id,"common.focusable") || uidLayoutHas(doc,id,"common.tabStop") ||
           uidLayoutHas(doc,id,"common.tabIndex") || uidLayoutHas(doc,id,"common.imeMode");
}

int uidCommonUsesSplitDividers(const uid_document *doc,uid_id id)
{
    const uid_node_i *node=uid_node(doc,id);
    return node && !strcmp(node->type,"xui.splitLayout");
}

static xui_widget next_split_divider(xui_widget split,xui_widget previous)
{
    int panes=xuiSplitLayoutGetPaneCount(split);
    /* Direct children of a designed split are its panes and dividers.
       Authored controls are attached inside the panes. */
    xui_widget part=previous ? xuiWidgetGetNextSibling(previous) : xuiWidgetGetFirstChild(split);
    for (;part;part=xuiWidgetGetNextSibling(part)) {
        int i=0;
        while (i<panes && xuiSplitLayoutGetPaneWidget(split,i)!=part) ++i;
        if (i==panes) return part;
    }
    return NULL;
}

xui_widget uidCommonFocusWidget(const uid_document *doc,uid_id id,xui_widget widget)
{
    if (widget && uidCommonUsesSplitDividers(doc,id)) return next_split_divider(widget,NULL);
    const uid_focus_part *part=focus_part(doc,id);
    return widget && part ? part->get(widget) : widget;
}

int uidCommonApply(xui_widget w,const uid_document *doc,uid_id id,float zoom,int design,
                   const xui_style_property_t *previewStyles,int previewCount)
{
    if (!w || (!previewCount && !uidCommonUses(doc,id))) return UID_OK;
    int split=uidCommonUsesSplitDividers(doc,id);
#define INPUT(KEY,LABEL,KIND,DEF,MIN,MAX,METHOD,STATUS,FOCUS) \
    if (!FOCUS && uidLayoutHas(doc,id,KEY)) \
        TRY(xuiWidgetSet##METHOD(w,(int)uid_num(doc,id,KEY,DEF)));
    UID_COMMON_INPUT(INPUT)
#undef INPUT
    if (uidCommonHasFocus(doc,id)) {
        for (xui_widget focus=uidCommonFocusWidget(doc,id,w);focus;
             focus=split ? next_split_divider(w,focus) : NULL) {
#define INPUT(KEY,LABEL,KIND,DEF,MIN,MAX,METHOD,STATUS,FOCUS) \
            if (FOCUS && uidLayoutHas(doc,id,KEY) && \
                (!design || (strcmp(KEY,"common.focusable") && strcmp(KEY,"common.tabStop")))) \
                TRY(xuiWidgetSet##METHOD(focus,(int)uid_num(doc,id,KEY,DEF)));
            UID_COMMON_INPUT(INPUT)
#undef INPUT
            if (uidLayoutHas(doc,id,"common.imeMode"))
                TRY(xuiWidgetSetImeMode(focus,(int)uid_num(doc,id,"common.imeMode",2)));
        }
    }
    if (uidCommonHasTooltip(doc,id)) {
        const char *text=uid_text(doc,id,"common.tooltipText","");
        if (*text) {
            xui_tooltip_desc_t tip=uidCommonTooltip(doc,id,zoom);
            TRY(xuiWidgetSetTooltip(w,&tip));
        } else TRY(xuiWidgetClearTooltip(w));
    }
    TRY(uidCommonApplyStyles(w,doc,id,previewStyles,previewCount));
    if (uidCommonHasCache(doc,id)) TRY(apply_cache_policy(w,doc,id));
    if (uidLayoutHas(doc,id,"cache.stateIds") || uidLayoutHas(doc,id,"cache.stateCount"))
        TRY(apply_rows(w,doc,id,"cache.stateIds"));
    if (uidLayoutHas(doc,id,"style.stateId")) TRY(xuiWidgetSetStateId(w,(uint32_t)uid_num(doc,id,"style.stateId",0)));
    return UID_OK;
}
#undef TRY

/* File-based manager fonts are supplied when the native manager is created. */
typedef int (*set_font)(xui_widget,xui_font);
static const struct { const char *name; set_font set; } font_controls[]={
    {"xui.label",xuiLabelSetFont},
    {"xui.hyperlink",xuiHyperlinkSetFont},
    {"xui.button",xuiButtonSetFont},
    {"xui.checkbox",xuiCheckBoxSetFont},
    {"xui.radio",xuiRadioSetFont},
    {"xui.radioGroup",NULL},
    {"xui.toggle",xuiToggleSetFont},
    {"xui.input",xuiInputSetFont},
    {"xui.tagInput",xuiTagInputSetFont},
    {"xui.numericInput",xuiNumericInputSetFont},
    {"xui.textEdit",xuiTextEditSetFont},
    {"xui.panel",xuiPanelSetFont},
    {"xui.circularProgress",xuiCircularProgressSetFont},
    {"xui.hotKeyInput",xuiHotKeyInputSetFont},
    {"xui.curveEditor",xuiCurveEditorSetFont},
    {"xui.progress",xuiProgressSetFont},
    {"xui.stepBar",xuiStepBarSetFont},
    {"xui.chart",xuiChartSetFont},
    {"xui.page",xuiPageSetFont},
    {"xui.carousel",xuiCarouselSetFont},
    {"xui.comboBox",xuiComboBoxSetFont},
    {"xui.listView",xuiListViewSetFont},
    {"xui.treeView",xuiTreeViewSetFont},
    {"xui.tableView",xuiTableViewSetFont},
    {"xui.tableGrid",xuiTableGridSetFont},
    {"xui.breadcrumb",xuiBreadcrumbSetFont},
    {"xui.inventoryGrid",xuiInventoryGridSetFont},
    {"xui.terminal",xuiTerminalSetFont},
    {"xui.tabs",xuiTabsSetFont},
    {"xui.accordion",xuiAccordionSetFont},
    {"xui.window",xuiWindowSetFont},
    {"xui.messageList",xuiMessageListSetFont},
    {"xui.timeLineView",xuiTimeLineViewSetFont},
    {"xui.propertyGrid",xuiPropertyGridSetFont},
    {"xui.menuBar",xuiMenuBarSetFont},
    {"xui.toolbar",xuiToolbarSetFont},
    {"xui.statusBar",xuiStatusBarSetFont},
    {"xui.dockPanel",xuiDockPanelSetFont},
    {"xui.menu",xuiMenuSetFont},
    {"xui.cascader",xuiCascaderSetFont},
    {"xui.colorPicker",xuiColorPickerSetFont},
    {"xui.datePicker",xuiDatePickerSetFont},
    {"xui.codeEdit",xuiCodeEditSetFont},
    {"xui.msgTip",NULL},{"xui.msgBox",NULL},{"xui.fileDialog",NULL},{"xui.toast",NULL}
};

int uidCommonFontSupported(const char *type)
{
    for (int i=0;i<COUNT(font_controls);++i) if (!strcmp(type,font_controls[i].name)) return 1;
    return 0;
}

int uidCommonFontAuthored(const uid_document *doc,uid_id id)
{
    return *uid_text(doc,id,"font.path","") || *uid_text(doc,id,"font.name","");
}

unsigned uidCommonFontFormat(const uid_document *doc,uid_id id)
{
    unsigned format=(unsigned)uid_num(doc,id,"font.format",0);
    if (format) return format;
    const char *ext=strrchr(uid_text(doc,id,"font.path",""),'.');
    return ext && !_stricmp(ext,".xrf") ? XUI_FONT_FORMAT_XRF : XUI_FONT_FORMAT_TTF;
}

int uidCommonSetFont(xui_widget widget,const char *type,xui_font font)
{
    for (int i=0;i<COUNT(font_controls);++i)
        if (font_controls[i].set && !strcmp(type,font_controls[i].name)) return font_controls[i].set(widget,font);
    return UID_OK;
}
