#include "uid_input_fields.h"
#include "uid_internal.h"
#include "uid_layout.h"
#include <limits.h>
#include <math.h>
#include <string.h>

int uidInputKind(const char *type)
{
    if (!strcmp(type,"xui.input")) return UID_INPUT_SINGLE;
    if (!strcmp(type,"xui.tagInput")) return UID_INPUT_TAGS;
    if (!strcmp(type,"xui.numericInput")) return UID_INPUT_NUMBER;
    if (!strcmp(type,"xui.textEdit")) return UID_INPUT_MULTILINE;
    return 0;
}

static int validate_decoration_rows(const uid_document *doc,uid_id node,const uid_value *value,void *user)
{
    (void)doc; (void)node; (void)user;
    uid_input_decorations rows;
    int result=uidInputDecorationsRead(value->text,&rows);
    uidInputDecorationsClear(&rows);
    return result;
}

static int validate_menu_titles(const uid_document *doc,uid_id node,const uid_value *value,void *user)
{
    (void)doc; (void)node; (void)user;
    uid_input_titles titles;
    int result=uidInputTitlesRead(value->text,&titles);
    uidInputTitlesClear(&titles);
    return result;
}

const uid_property_desc *uidSingleInputProperties(int *count)
{
    static const uid_choice alignment[]={{"左对齐",XUI_INPUT_ALIGN_LEFT},{"居中",XUI_INPUT_ALIGN_CENTER},{"右对齐",XUI_INPUT_ALIGN_RIGHT}};
#define COLOR(FIELD,KEY,LABEL,STYLE,INITIAL) \
    {.id=KEY,.name=LABEL,.category="输入框外观",.description=LABEL,.initial={UID_COLOR,INITIAL,NULL},.flags=UID_MULTIEDIT,.maximum=UINT32_MAX},
#define NUMBER(KEY,LABEL,KIND,INITIAL,MIN,MAX,METHOD) \
    {.id=KEY,.name=LABEL,.category="输入行为",.description=LABEL,.initial={KIND,INITIAL,NULL},.flags=UID_MULTIEDIT,.minimum=MIN,.maximum=MAX},
    static const uid_property_desc properties[]={
        {.id="data.decorations",.name="编辑前后装饰",.category="输入内容",.description="添加图标、文字、图片和清空按钮。",
         .initial={UID_ARRAY,0,"[]"},.flags=UID_CUSTOM_EDITOR,.validate=validate_decoration_rows},
        {.id="data.menuTitles",.name="编辑右键菜单标题",.category="输入内容",.description="编辑原生编辑菜单的命令标题。",
         .initial={UID_ARRAY,0,"[]"},.flags=UID_CUSTOM_EDITOR,.validate=validate_menu_titles},
        {.id="text.placeholder",.name="占位文字",.category="输入内容",.description="文本为空时显示。",
         .initial={UID_STRING,0,"Type here"},.flags=UID_MULTIEDIT},
        {.id="text.align",.name="文字对齐",.category="输入内容",.description="输入文字的水平对齐。",
         .initial={UID_NUMBER,XUI_INPUT_ALIGN_LEFT,NULL},.flags=UID_MULTIEDIT,.maximum=XUI_INPUT_ALIGN_RIGHT,
         .choices=alignment,.choice_count=3},
        {.id="value.selectionStart",.name="初始选区",.category="输入内容",.description="在预览中选择文字或设置光标位置。",
         .initial={UID_NUMBER,0,NULL},.flags=UID_CUSTOM_EDITOR,.maximum=INT_MAX},
        {.id="value.selectionEnd",.name="选区终点",.category="输入内容",.description="与初始选区一起保存。",
         .initial={UID_NUMBER,0,NULL},.flags=UID_HIDDEN,.maximum=INT_MAX},
        NUMBER("metrics.borderWidth","边框宽度",UID_NUMBER,1,0,128,BorderWidth)
        UID_SINGLE_INPUT_NUMBERS(NUMBER)
        UID_SINGLE_INPUT_BASE_COLORS(COLOR)
        UID_SINGLE_INPUT_EXTENDED_COLORS(COLOR)
        UID_SINGLE_INPUT_ERROR_COLORS(COLOR)
    };
#undef NUMBER
#undef COLOR
    *count=sizeof(properties)/sizeof(*properties);
    return properties;
}

int uidSingleInputIsProperty(const char *key)
{
    int count;
    const uid_property_desc *properties=uidSingleInputProperties(&count);
    for (int i=0;i<count;++i)
        if (!strcmp(key,properties[i].id)) return 1;
    return 0;
}

int uidSingleInputBaseColorsAuthored(const uid_document *document,uid_id id)
{
#define HAS(FIELD,KEY,LABEL,STYLE,INITIAL) if (uidLayoutHas(document,id,KEY)) return 1;
    UID_SINGLE_INPUT_BASE_COLORS(HAS)
#undef HAS
    return 0;
}

xui_input_decoration_desc_t uidInputDecorationDesc(const uid_input_decoration_row *row,xui_surface surface,float zoom)
{
    xui_rect_t crop={0};
    if (surface && lround(row->crop[2])>0 && lround(row->crop[3])>0)
        crop=(xui_rect_t){lround(row->crop[0]),lround(row->crop[1]),lround(row->crop[2]),lround(row->crop[3])};
    return (xui_input_decoration_desc_t){.iSize=sizeof(xui_input_decoration_desc_t),.iKind=row->kind,.sText=row->text,
        .iIcon=row->icon,.iVisibleMode=row->visibility,.pSurface=surface,.tSrc=crop,.fWidth=(float)row->width*zoom,
        .fPadding=(float)row->padding*zoom,.iColor=row->colors[0],.iHoverColor=row->colors[1],
        .iActiveColor=row->colors[2],.iDisabledColor=row->colors[3]};
}

int uidInputDecorationsApply(xui_widget widget,const uid_input_decorations *decorations,
                             const xui_surface *surfaces,float zoom)
{
    int result=xuiInputDecorationClear(widget,XUI_INPUT_DECORATION_SIDE_LEADING);
    if (!result) result=xuiInputDecorationClear(widget,XUI_INPUT_DECORATION_SIDE_TRAILING);
    for (int i=0;!result && i<decorations->count;++i) {
        const uid_input_decoration_row *row=&decorations->rows[i];
        xui_input_decoration_desc_t desc=uidInputDecorationDesc(row,surfaces ? surfaces[i] : NULL,zoom);
        result=xuiInputDecorationAdd(widget,row->side,NULL,&desc);
    }
    return result;
}

int uidTagItemsApply(xui_widget widget,const uid_tag_items *items,int *visibleRows)
{
    int limit=xuiTagInputGetMaxTags(widget);
    if (!visibleRows && items->count<=limit) {
        const char *labels[XUI_TAG_INPUT_TAG_CAPACITY];
        for (int i=0;i<items->count;++i) labels[i]=items->items[i];
        return xuiTagInputSetTags(widget,labels,items->count);
    }
    int result=xuiTagInputClearTags(widget);
    int count=0;
    /* A native append reports whether a row survived trimming and the grapheme limit. */
    for (int i=0;!result && i<items->count && count<limit;++i) {
        result=xuiTagInputAddTag(widget,items->items[i]);
        int next=xuiTagInputGetTagCount(widget);
        if (!result && next>count && visibleRows) visibleRows[count]=i;
        count=next;
    }
    return result;
}

static int tag_contains(xui_rect_t rect,float x,float y)
{
    return rect.fW>0 && rect.fH>0 && x>=rect.fX && x<rect.fX+rect.fW && y>=rect.fY && y<rect.fY+rect.fH;
}

int uidTagHit(xui_widget widget,float x,float y,int *close)
{
    if (close) *close=0;
    if (!widget || !tag_contains(xuiWidgetGetContentRect(widget),x,y)) return -1;
    int count=xuiTagInputGetTagCount(widget);
    for (int i=0;i<count;++i) {
        if (!tag_contains(xuiTagInputGetTagRect(widget,i),x,y)) continue;
        if (close) *close=tag_contains(xuiTagInputGetCloseRect(widget,i),x,y);
        return i;
    }
    return -1;
}

int uidInputMenuSet(xui_widget widget,int kind,int command,const char *title)
{
    if (kind==UID_INPUT_SINGLE) return xuiInputSetMenuTitle(widget,command,title);
    if (kind==UID_INPUT_TAGS)
        return xuiInputSetMenuTitle(xuiTagInputGetInputWidget(widget),command,title);
    if (kind==UID_INPUT_NUMBER) return xuiNumericInputSetMenuTitle(widget,command,title);
    if (kind==UID_INPUT_COMBO) return xuiComboBoxSetInputMenuTitle(widget,command,title);
    return xuiTextEditSetMenuTitle(widget,command,title);
}

int uidInputCreate(xui_context context,xui_font font,int kind,xui_widget *out)
{
    if (kind==UID_INPUT_SINGLE) {
        const xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiInputCreate(context,out,&desc);
    }
    if (kind==UID_INPUT_TAGS) {
        const xui_tag_input_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiTagInputCreate(context,out,&desc);
    }
    if (kind==UID_INPUT_NUMBER) {
        const xui_numeric_input_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiNumericInputCreate(context,out,&desc);
    }
    const xui_text_edit_desc_t desc={.iSize=sizeof(desc),.pFont=font};
    return xuiTextEditCreate(context,out,&desc);
}

xui_find_options_t uidTextFindOptions(const uid_document *document,uid_id id)
{
    xui_find_options_t options={.iSize=sizeof(options),
        .sPattern=uid_text(document,id,"find.pattern",""),
        .sReplacement=uid_text(document,id,"find.replacement",""),
        .iStartOffset=(int)uid_num(document,id,"find.startOffset",0),
        .iRangeStart=(int)uid_num(document,id,"find.rangeStart",0),
        .iRangeEnd=(int)uid_num(document,id,"find.rangeEnd",0)};
    if (!options.iRangeEnd) options.iRangeEnd=-1;
#define FLAG(KEY,NAME,FLAG,DEFAULT) if (uid_num(document,id,KEY,DEFAULT)) options.iFlags|=FLAG;
    UID_TEXT_FIND_FLAGS(FLAG)
#undef FLAG
    return options;
}

void uidTextFindScope(xui_find_options_t *options,int selectionStart,int selectionEnd)
{
    if ((options->iFlags&XUI_FIND_SELECTION) && options->iRangeEnd<0 && options->iRangeStart==0) {
        options->iRangeStart=selectionStart<selectionEnd ? selectionStart : selectionEnd;
        options->iRangeEnd=selectionStart>selectionEnd ? selectionStart : selectionEnd;
    }
}

int uidTextFindHasRange(const xui_find_options_t *options)
{
    return options->iRangeEnd>options->iRangeStart || (options->iRangeEnd<0 && options->iRangeStart>0);
}

int uidTextFindPreview(xui_widget widget,const xui_find_options_t *options,int mode)
{
    if (!mode || !*options->sPattern) return xuiTextEditClearFind(widget);
    return mode==2 || (options->iFlags&XUI_FIND_BACKWARD) ?
        xuiTextEditFindPrevious(widget,options) : xuiTextEditFindNext(widget,options);
}

int uidTextFindWindow(xui_widget widget,const xui_find_options_t *options,int mode)
{
    if (!mode) {
        xui_widget window=xuiTextEditGetFindWindow(widget);
        return window ? xuiWindowSetOpen(window,0) : XUI_OK;
    }
    int start=0,end=0;
    int result=xuiTextEditGetSelection(widget,&start,&end);
    if (result) return result;
    if (*options->sPattern) {
        xui_find_options_t scoped=*options;
        if (uidTextFindHasRange(&scoped)) scoped.iFlags|=XUI_FIND_SELECTION;
        (void)uidTextFindPreview(widget,&scoped,1);
        /* A selection overrides the cached search phrase when the window opens. */
        (void)xuiTextEditSetSelection(widget,start,start);
    }
    result=mode==2 ? xuiTextEditOpenReplace(widget) : xuiTextEditOpenFind(widget);
    (void)xuiTextEditSetSelection(widget,start,end);
    return result;
}

#define APPLY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
#define N(KEY,DEFAULT) uid_num(document,id,KEY,DEFAULT)
#define T(KEY,DEFAULT) uid_text(document,id,KEY,DEFAULT)
#define C(FIELD,KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),

static int single_style(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
    APPLY(xuiInputSetPlaceholder(widget,T("text.placeholder","Type here")));
#define INTEGER(KEY,LABEL,KIND,INITIAL,MIN,MAX,METHOD) \
    if (uidLayoutHas(document,id,KEY)) APPLY(xuiInputSet##METHOD(widget,(int)N(KEY,INITIAL)));
    UID_SINGLE_INPUT_NUMBERS(INTEGER)
#undef INTEGER
    if (uidLayoutHas(document,id,"text.align"))
        APPLY(xuiInputSetTextAlign(widget,(int)N("text.align",XUI_INPUT_ALIGN_LEFT)));
    if (uidLayoutHas(document,id,"value.selectionStart") || uidLayoutHas(document,id,"value.selectionEnd"))
        APPLY(xuiInputSetSelection(widget,(int)N("value.selectionStart",0),(int)N("value.selectionEnd",0)));
    if (uidLayoutHas(document,id,"metrics.borderWidth"))
        APPLY(xuiInputSetBorderWidth(widget,(float)N("metrics.borderWidth",1)*zoom));
    uint32_t base[4],extra[7],error[2];
#define UPDATE(FIELD,KEY,LABEL,STYLE,DEFAULT) \
    if (uidLayoutHas(document,id,KEY)) { colors[index]=(uint32_t)N(KEY,DEFAULT); changed=1; } \
    ++index;
    if (uidSingleInputBaseColorsAuthored(document,id)) {
        APPLY(xuiInputGetColors(widget,base,base+1,base+2,base+3));
        uint32_t *colors=base;
        int index=0,changed=0;
        UID_SINGLE_INPUT_BASE_COLORS(UPDATE)
        if (changed) APPLY(xuiInputSetColors(widget,base[0],base[1],base[2],base[3]));
    }
    APPLY(xuiInputGetExtendedColors(widget,extra,extra+1,extra+2,extra+3,extra+4,extra+5,extra+6));
    uint32_t *colors=extra;
    int index=0,changed=0;
    UID_SINGLE_INPUT_EXTENDED_COLORS(UPDATE)
    if (changed) APPLY(xuiInputSetExtendedColors(widget,extra[0],extra[1],extra[2],extra[3],extra[4],extra[5],extra[6]));
    APPLY(xuiInputGetErrorColors(widget,error,error+1));
    colors=error;
    index=changed=0;
    UID_SINGLE_INPUT_ERROR_COLORS(UPDATE)
    if (changed) APPLY(xuiInputSetErrorColors(widget,error[0],error[1]));
#undef UPDATE
    return XUI_OK;
}

static int tag_style(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
    int maxTags=(int)N("behavior.maxTags",0), maxBytes=(int)N("text.maxLength",0);
    APPLY(xuiTagInputSetPlaceholder(widget,T("text.placeholder",UID_TAG_PLACEHOLDER)));
    APPLY(xuiTagInputSetText(widget,T("text.inputText","")));
    APPLY(xuiTagInputSetMaxTags(widget,maxTags));
    APPLY(xuiTagInputSetMaxLength(widget,maxBytes));
    uid_tag_items items;
    int result=uidTagItemsGet(document,id,&items);
    if (result) return result;
    result=uidTagItemsApply(widget,&items,NULL);
    uidTagItemsClear(&items);
    if (result) return result;
    const uint32_t base[]={UID_TAG_BASE_COLORS(C)}, extra[]={UID_TAG_EXTENDED_COLORS(C)};
    APPLY(xuiTagInputSetColors(widget,base[0],base[1],base[2],base[3],base[4]));
    APPLY(xuiTagInputSetExtendedColors(widget,extra[0],extra[1],extra[2],extra[3],extra[4],extra[5],extra[6],extra[7],extra[8],extra[9]));
    return xuiTagInputSetVisualMetrics(widget,(float)N("metrics.borderWidth",1)*zoom,(float)N("metrics.tagHeight",22)*zoom);
}

void uidNumericRange(const uid_document *document,uid_id id,double *minimum,double *maximum)
{
    double low=N("value.min",0),high=N("value.max",100);
    *minimum=fmin(low,high);
    *maximum=fmax(low,high);
    if (N("value.integer",0) && ceil(*minimum)>floor(*maximum)) {
        *minimum=floor(*minimum);
        *maximum=ceil(*maximum);
    }
}

static int numeric_style(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
    double low,high;
    uidNumericRange(document,id,&low,&high);
    APPLY(xuiNumericInputSetRange(widget,(float)low,(float)high));
    APPLY(xuiNumericInputSetStep(widget,(float)N("value.step",1)));
    APPLY(xuiNumericInputSetInteger(widget,N("value.integer",0)!=0));
    APPLY(xuiNumericInputSetPrecision(widget,(int)N("value.precision",2)));
    APPLY(xuiNumericInputSetReadonly(widget,N("behavior.readonly",0)!=0));
    APPLY(xuiNumericInputSetSpinnerVisible(widget,N("behavior.spinnerVisible",1)!=0));
    APPLY(xuiNumericInputSetSpinnerWidth(widget,(float)N("metrics.spinnerWidth",22)*zoom));
    APPLY(xuiInputSetPlaceholder(xuiNumericInputGetInputWidget(widget),T("text.placeholder",UID_NUMERIC_PLACEHOLDER)));
    APPLY(xuiNumericInputSetValue(widget,(float)N("value.value",25)));
    if (N("behavior.textOverride",0)) APPLY(xuiNumericInputSetText(widget,T("text.rawText","")));
    const uint32_t base[]={UID_NUMERIC_BASE_COLORS(C)}, extra[]={UID_NUMERIC_EXTENDED_COLORS(C)}, spinner[]={UID_NUMERIC_SPINNER_COLORS(C)};
    APPLY(xuiNumericInputSetColors(widget,base[0],base[1],base[2],base[3]));
    APPLY(xuiNumericInputSetExtendedColors(widget,extra[0],extra[1],extra[2],extra[3],extra[4],extra[5],extra[6],extra[7],extra[8]));
    APPLY(xuiNumericInputSetSpinnerColors(widget,spinner[0],spinner[1],spinner[2],spinner[3],spinner[4],spinner[5]));
    return xuiNumericInputSetBorderWidth(widget,(float)N("metrics.borderWidth",1)*zoom);
}

static int text_style(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
    APPLY(xuiTextEditSetText(widget,T("data.text",UID_TEXT_INITIAL)));
    APPLY(xuiTextEditSetMaxLength(widget,(int)N("text.maxLength",0)));
    APPLY(xuiTextEditSetPlaceholder(widget,T("text.placeholder",UID_TEXT_PLACEHOLDER)));
    APPLY(xuiTextEditSetReadonly(widget,N("behavior.readonly",0)!=0));
    APPLY(xuiTextEditSetWordWrap(widget,N("behavior.wordWrap",1)!=0));
    APPLY(xuiTextEditSetLineNumbers(widget,N("behavior.lineNumbers",1)!=0,(float)N("metrics.lineNumberWidth",42)*zoom));
    APPLY(xuiTextEditSetVisualMetrics(widget,(float)N("metrics.borderWidth",1)*zoom,(float)N("metrics.lineGap",2)*zoom));
    const uint32_t base[]={UID_TEXT_BASE_COLORS(C)}, extra[]={UID_TEXT_EXTENDED_COLORS(C)}, gutter[]={UID_TEXT_GUTTER_COLORS(C)};
    APPLY(xuiTextEditSetColors(widget,base[0],base[1],base[2],base[3]));
    APPLY(xuiTextEditSetExtendedColors(widget,extra[0],extra[1],extra[2],extra[3],extra[4],extra[5],extra[6],extra[7],extra[8]));
    return xuiTextEditSetLineNumberColors(widget,gutter[0],gutter[1],gutter[2]);
}
#undef C

static int preview_style(xui_widget widget,const uid_document *document,uid_id id,int kind,float zoom)
{
#define PROPERTY(STYLE,TYPE,FIELD,VALUE) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=TYPE,.FIELD=VALUE}},
#define COLOR(FIELD,KEY,NAME,STYLE,DEFAULT) PROPERTY(STYLE,XUI_STYLE_VALUE_COLOR,iColor,(uint32_t)N(KEY,DEFAULT))
#define METRIC(FIELD,KEY,NAME,STYLE,DEFAULT,MIN,MAX) PROPERTY(STYLE,XUI_STYLE_VALUE_FLOAT,fFloat,(float)N(KEY,DEFAULT)*zoom)
    if (kind==UID_INPUT_SINGLE) {
        xui_style_property_t style[14];
        int count=0;
#define AUTHORED(FIELD,KEY,LABEL,STYLE,INITIAL) \
        if (uidLayoutHas(document,id,KEY)) style[count++]=(xui_style_property_t){.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
            .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)N(KEY,INITIAL)}};
        UID_SINGLE_INPUT_BASE_COLORS(AUTHORED)
        UID_SINGLE_INPUT_EXTENDED_COLORS(AUTHORED)
        UID_SINGLE_INPUT_ERROR_COLORS(AUTHORED)
#undef AUTHORED
        if (uidLayoutHas(document,id,"metrics.borderWidth")) {
            const xui_style_property_t width[]={METRIC(fBorderWidth,"metrics.borderWidth","边框宽度","input.border.width",1,0,128)};
            style[count++]=width[0];
        }
        return count ? xuiWidgetSetInlineStyle(widget,style,count) : XUI_OK;
    }
    if (kind==UID_INPUT_TAGS) {
        const xui_style_property_t style[]={UID_TAG_BASE_COLORS(COLOR) UID_TAG_EXTENDED_COLORS(COLOR) UID_TAG_METRICS(METRIC)};
        return xuiWidgetSetInlineStyle(widget,style,sizeof(style)/sizeof(*style));
    }
    if (kind==UID_INPUT_NUMBER) {
        const xui_style_property_t style[]={UID_NUMERIC_BASE_COLORS(COLOR) UID_NUMERIC_EXTENDED_COLORS(COLOR)
            UID_NUMERIC_SPINNER_COLORS(COLOR) UID_NUMERIC_METRICS(METRIC)};
        return xuiWidgetSetInlineStyle(widget,style,sizeof(style)/sizeof(*style));
    }
    const xui_style_property_t style[]={UID_TEXT_BASE_COLORS(COLOR) UID_TEXT_EXTENDED_COLORS(COLOR)
        UID_TEXT_GUTTER_COLORS(COLOR) UID_TEXT_METRICS(METRIC)};
    return xuiWidgetSetInlineStyle(widget,style,sizeof(style)/sizeof(*style));
#undef METRIC
#undef COLOR
#undef PROPERTY
}

int uidInputStyle(xui_widget widget,const uid_document *document,uid_id id,int kind,float zoom,int design)
{
    int result=kind==UID_INPUT_SINGLE ? single_style(widget,document,id,zoom) :
        kind==UID_INPUT_TAGS ? tag_style(widget,document,id,zoom) :
        kind==UID_INPUT_NUMBER ? numeric_style(widget,document,id,zoom) : text_style(widget,document,id,zoom);
    if (result) return result;
    if (kind==UID_INPUT_SINGLE && !uidLayoutHas(document,id,"data.menuTitles"))
        return design ? preview_style(widget,document,id,kind,zoom) : XUI_OK;
    uid_input_titles titles;
    result=uidInputTitlesGet(document,id,&titles);
    for (int i=0;!result && i<XUI_INPUT_MENU_COUNT;++i) {
        if (titles.text[i]) result=uidInputMenuSet(widget,kind,i,titles.text[i]);
    }
    uidInputTitlesClear(&titles);
    if (!result && design) result=preview_style(widget,document,id,kind,zoom);
    return result;
}
#undef T
#undef N
#undef APPLY
