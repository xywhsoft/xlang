#include "uid_selection.h"
#include "uid_internal.h"
#include "uid_layout.h"
#include <math.h>
#include <string.h>

int uidSelectionKind(const char *type)
{
    if (!strcmp(type,"xui.checkbox")) return UID_SELECTION_CHECKBOX;
    if (!strcmp(type,"xui.radio")) return UID_SELECTION_RADIO;
    if (!strcmp(type,"xui.toggle")) return UID_SELECTION_TOGGLE;
    if (!strcmp(type,"xui.checkCard")) return UID_SELECTION_CARD;
    if (!strcmp(type,"xui.radioGroup")) return UID_SELECTION_GROUP;
    return 0;
}

const uid_property_desc *uidCheckboxProperties(int *count)
{
    static const uid_choice textAlign[]={
        {"左对齐",XUI_TEXT_ALIGN_LEFT|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP},
        {"居中",XUI_TEXT_ALIGN_CENTER|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP},
        {"右对齐",XUI_TEXT_ALIGN_RIGHT|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP}
    };
#define COLOR(KEY,LABEL,INITIAL) \
    {.id=KEY,.name=LABEL,.description=LABEL,.category="复选框外观",.initial={UID_COLOR,INITIAL,NULL},.flags=UID_MULTIEDIT,.maximum=UINT32_MAX},
#define RECT(KEY,LABEL,INITIAL) \
    {.id=KEY,.name=LABEL,.description=LABEL,.category="指示器裁剪",.initial={UID_NUMBER,INITIAL,NULL},.flags=UID_CUSTOM_EDITOR,.maximum=32768},
    static const uid_property_desc properties[]={
        {.id="behavior.useBuiltinAtlas",.name="内置状态图",.description="未指定状态图时使用内置图片。",
         .category="指示器",.initial={UID_BOOL,1,NULL},.flags=UID_MULTIEDIT,.maximum=1},
        {.id="data.indicatorSource",.name="编辑状态图",.description="选择图片并编辑两个状态的裁剪区域。",
         .category="指示器",.initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR},
        {.id="metrics.indicatorSize",.name="指示器尺寸",.category="指示器",.description="复选框指示器的边长。",
         .initial={UID_NUMBER,16,NULL},.flags=UID_MULTIEDIT,.maximum=4096},
        {.id="metrics.gap",.name="指示器与文字间距",.category="指示器",.description="指示器和标签之间的距离。",
         .initial={UID_NUMBER,7,NULL},.flags=UID_MULTIEDIT,.maximum=4096},
        {.id="text.flags",.name="文字对齐",.category="复选框外观",.description="复选框标签的对齐方式。",
         .initial={UID_NUMBER,XUI_TEXT_ALIGN_LEFT|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP,NULL},.flags=UID_MULTIEDIT,
         .maximum=UINT32_MAX,.choices=textAlign,.choice_count=sizeof(textAlign)/sizeof(*textAlign)},
        UID_SELECTION_TEXT_COLORS(COLOR)
        UID_RADIO_COLORS(COLOR)
        UID_INDICATOR_RECTS(RECT)
    };
#undef RECT
#undef COLOR
    *count=sizeof(properties)/sizeof(*properties);
    return properties;
}

int uidCheckboxLegacyDefault(const char *key,uid_value *out)
{
    /* Older IDE forms leave these properties at the native factory defaults. */
    static const struct { const char *key; uid_value value; } defaults[]={
        {"behavior.useBuiltinAtlas",{UID_BOOL,0,NULL}},
        {"metrics.indicatorSize",{UID_NUMBER,18,NULL}},
        {"metrics.gap",{UID_NUMBER,8,NULL}},
        {"appearance.disabledTextColor",{UID_COLOR,0x9CA3AFFFu,NULL}},
        {"appearance.accentColor",{UID_COLOR,0x2F80EDFFu,NULL}},
        {"appearance.borderColor",{UID_COLOR,0xB8C4D2FFu,NULL}},
        {"appearance.hoverBorderColor",{UID_COLOR,0x7FB5F3FFu,NULL}},
        {"appearance.focusColor",{UID_COLOR,0x2F80EDA0u,NULL}}
    };
    for (size_t i=0;i<sizeof(defaults)/sizeof(*defaults);++i) {
        if (strcmp(key,defaults[i].key)) continue;
        *out=defaults[i].value;
        return 1;
    }
    return 0;
}

int uidCheckboxColorsAuthored(const uid_document *doc,uid_id id)
{
#define HAS(KEY,LABEL,INITIAL) if (uidLayoutHas(doc,id,KEY)) return 1;
    UID_RADIO_COLORS(HAS)
#undef HAS
    return 0;
}

int uidSelectionMember(const char *type)
{
    int kind=uidSelectionKind(type);
    return kind==UID_SELECTION_RADIO || kind==UID_SELECTION_CARD;
}

int uidSelectionHasChildren(const uid_document *doc,uid_id group)
{
    for (int i=0;i<uidNodeCount(doc);++i) {
        uid_node_info node;
        if (uidNodeAt(doc,i,&node)==UID_OK && node.parent==group) return 1;
    }
    return 0;
}

int uidSelectionAuthoredIndex(const uid_document *doc,uid_id group)
{
    int selected=(int)uid_num(doc,group,"data.selected",0);
    int index=0;
    for (int i=0;selected>=0 && i<uidNodeCount(doc);++i) {
        uid_node_info node;
        if (uidNodeAt(doc,i,&node)!=UID_OK || node.parent!=group || !uidSelectionMember(node.type)) continue;
        if (index++==selected) return selected;
    }
    return -1;
}

int uidSelectionCreate(xui_context context,xui_font font,int kind,xui_widget *out)
{
    if (kind==UID_SELECTION_CHECKBOX) {
        const xui_checkbox_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiCheckBoxCreate(context,out,&desc);
    }
    if (kind==UID_SELECTION_RADIO) {
        const xui_radio_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiRadioCreate(context,out,&desc);
    }
    if (kind==UID_SELECTION_TOGGLE) {
        const xui_toggle_desc_t desc={.iSize=sizeof(desc),.pFont=font};
        return xuiToggleCreate(context,out,&desc);
    }
    if (kind==UID_SELECTION_GROUP) {
        const xui_radio_group_desc_t desc={.iSize=sizeof(desc),.iSelectedIndex=-1};
        return xuiRadioGroupCreate(context,out,&desc);
    }
    return kind==UID_SELECTION_CARD ? xuiCheckCardCreate(context,out,NULL) : UID_INVALID;
}

#define APPLY(call) do { int result_=(call); if (result_) return result_; } while (0)
#define N(KEY,DEFAULT) uid_num(doc,id,KEY,DEFAULT)
#define T(KEY,DEFAULT) uid_text(doc,id,KEY,DEFAULT)
#define C(KEY,LABEL,INITIAL) (uint32_t)N(KEY,INITIAL),
#define SIZE(KEY,LABEL,INITIAL) (float)N(KEY,INITIAL)*zoom,

static int applyRadio(xui_widget widget,const uid_document *doc,uid_id id,int group,float zoom)
{
    const uint32_t text[]={UID_SELECTION_TEXT_COLORS(C)};
    const uint32_t colors[]={UID_RADIO_COLORS(C)};
    APPLY(xuiRadioSetTextColor(widget,text[0]));
    APPLY(xuiRadioSetDisabledTextColor(widget,text[1]));
    APPLY(xuiRadioSetTextFlags(widget,(uint32_t)N("text.flags",272)));
    float size=(float)N("metrics.indicatorSize",16);
    APPLY(xuiRadioSetIndicatorSize(widget,(size>0 ? size : UID_RADIO_NATIVE_SIZE)*zoom));
    APPLY(xuiRadioSetGap(widget,(float)N(group ? "metrics.indicatorTextGap" : "metrics.gap",7)*zoom));
    APPLY(xuiRadioSetColors(widget,colors[0],colors[1],colors[2],colors[3]));
    return xuiRadioUseBuiltinAtlas(widget,(int)N("behavior.useBuiltinAtlas",1));
}

static int applyCheckbox(xui_widget widget,const uid_document *doc,uid_id id,float zoom)
{
    APPLY(xuiCheckBoxSetText(widget,T("text","CheckBox")));
    APPLY(xuiCheckBoxSetChecked(widget,(int)N("checked",0)));
    APPLY(xuiCheckBoxSetTextColor(widget,(uint32_t)N("appearance.textColor",0x233246FFu)));
    if (uidLayoutHas(doc,id,"appearance.disabledTextColor"))
        APPLY(xuiCheckBoxSetDisabledTextColor(widget,(uint32_t)N("appearance.disabledTextColor",0x8C9AAFFFu)));
    if (uidLayoutHas(doc,id,"text.flags"))
        APPLY(xuiCheckBoxSetTextFlags(widget,(uint32_t)N("text.flags",272)));
    if (uidLayoutHas(doc,id,"metrics.indicatorSize")) {
        float size=(float)N("metrics.indicatorSize",16);
        APPLY(xuiCheckBoxSetIndicatorSize(widget,(size>0 ? size : 18)*zoom));
    }
    if (uidLayoutHas(doc,id,"metrics.gap"))
        APPLY(xuiCheckBoxSetGap(widget,(float)N("metrics.gap",7)*zoom));
    if (uidCheckboxColorsAuthored(doc,id)) {
        const uint32_t colors[]={UID_RADIO_COLORS(C)};
        APPLY(xuiCheckBoxSetColors(widget,colors[0],colors[1],colors[2],colors[3]));
    }
    if (uidLayoutHas(doc,id,"behavior.useBuiltinAtlas"))
        APPLY(xuiCheckBoxUseBuiltinAtlas(widget,(int)N("behavior.useBuiltinAtlas",0)));
    return UID_OK;
}

int uidSelectionApply(xui_widget widget,const uid_document *doc,uid_id id,int kind,float zoom)
{
    int checked=(int)N("checked",0);
    if (kind==UID_SELECTION_CHECKBOX) return applyCheckbox(widget,doc,id,zoom);
    if (kind==UID_SELECTION_RADIO) {
        APPLY(xuiRadioSetText(widget,T("text","Radio")));
        APPLY(xuiRadioSetChecked(widget,checked));
        return applyRadio(widget,doc,id,0,zoom);
    }
    if (kind==UID_SELECTION_TOGGLE) {
        const uint32_t text[]={UID_SELECTION_TEXT_COLORS(C)},inner[]={UID_TOGGLE_INNER(C)},colors[]={UID_TOGGLE_COLORS(C)};
        const float metrics[]={UID_TOGGLE_METRICS(SIZE)};
        APPLY(xuiToggleSetText(widget,T("text","Toggle")));
        APPLY(xuiToggleSetChecked(widget,checked));
        APPLY(xuiToggleSetTextColor(widget,text[0]));
        APPLY(xuiToggleSetDisabledTextColor(widget,text[1]));
        APPLY(xuiToggleSetInnerText(widget,T("text.uncheckedText","Off"),T("text.checkedText","On")));
        APPLY(xuiToggleSetInnerTextColor(widget,inner[0],inner[1]));
        APPLY(xuiToggleSetTrackSize(widget,metrics[0]>0 ? metrics[0] : UID_TOGGLE_NATIVE_WIDTH*zoom,
            metrics[1]>0 ? metrics[1] : UID_TOGGLE_NATIVE_HEIGHT*zoom));
        APPLY(xuiToggleSetThumbSize(widget,metrics[2]>0 ? metrics[2] : UID_TOGGLE_NATIVE_THUMB*zoom));
        APPLY(xuiToggleSetGap(widget,metrics[3]));
        APPLY(xuiToggleSetInnerTextMetrics(widget,metrics[4],metrics[5]));
        APPLY(xuiToggleSetColors(widget,colors[0],colors[1],colors[2],colors[3]));
        return xuiToggleUseBuiltinAtlas(widget,(int)N("behavior.useBuiltinAtlas",1));
    }
    if (kind==UID_SELECTION_CARD) {
        const float min[]={UID_CARD_MINIMUM(SIZE)},padding[]={UID_CARD_PADDING(SIZE)},metrics[]={UID_CARD_METRICS(SIZE)};
        const uint32_t colors[]={UID_CARD_COLORS(C)},states[]={UID_CARD_STATE_COLORS(C)};
        APPLY(xuiCheckCardSetChecked(widget,checked));
        APPLY(xuiWidgetSetLayoutType(widget,XUI_LAYOUT_MANUAL));
        APPLY(xuiWidgetSetMinSize(widget,((xui_vec2_t){min[0],min[1]})));
        APPLY(xuiWidgetSetPadding(widget,((xui_thickness_t){
            lround(padding[0]),lround(padding[1]),lround(padding[2]),lround(padding[3])})));
        APPLY(xuiCheckCardSetMetrics(widget,metrics[0],metrics[1],metrics[2],metrics[3]));
        APPLY(xuiCheckCardSetColors(widget,colors[0],colors[1],colors[2],colors[3],colors[4],
            colors[5],colors[6],colors[7],colors[8]));
        return xuiCheckCardSetStateColors(widget,states[0],states[1]);
    }
    if (kind==UID_SELECTION_GROUP) {
        int orientation=N("behavior.orientation",XUI_ORIENTATION_VERTICAL)==XUI_ORIENTATION_HORIZONTAL ?
            XUI_RADIO_GROUP_HORIZONTAL : XUI_RADIO_GROUP_VERTICAL;
        APPLY(xuiRadioGroupSetOrientation(widget,orientation));
        return xuiRadioGroupSetGap(widget,(float)N("metrics.gap",8)*zoom);
    }
    return UID_INVALID;
}

int uidSelectionSetImage(xui_widget widget,int kind,xui_surface surface,const xui_rect_t crops[2])
{
    if (kind==UID_SELECTION_CHECKBOX) return xuiCheckBoxSetIndicatorSurface(widget,surface,crops[0],surface,crops[1]);
    if (kind==UID_SELECTION_TOGGLE) return xuiToggleSetIndicatorSurface(widget,surface,crops[0],surface,crops[1]);
    return xuiRadioSetIndicatorSurface(widget,surface,crops[0],surface,crops[1]);
}

void uidSelectionReadCrops(const uid_document *doc,uid_id id,xui_rect_t crops[2])
{
#define COORD(KEY,LABEL,INITIAL) (int)lround(N(KEY,INITIAL)),
    const int values[]={UID_INDICATOR_RECTS(COORD)};
#undef COORD
    for (int i=0;i<2;++i) {
        const int *r=values+i*4;
        crops[i]=r[2]>0 && r[3]>0 ? (xui_rect_t){r[0],r[1],r[2],r[3]} : (xui_rect_t){0};
    }
}

int uidSelectionOptionsGet(const uid_document *doc,uid_id id,uid_list_rows *rows)
{
    uid_value value;
    *rows=(uid_list_rows){0};
    int result=uidGetProperty(doc,id,"data.options",&value);
    return result ? result : uidListRowsRead(value.text,rows);
}

int uidSelectionOptionsIndex(const uid_document *doc,uid_id id,const uid_list_rows *rows)
{
    int index=(int)N("data.selected",0);
    return index>=0 && index<rows->count ? index : -1;
}

int uidSelectionAddOptions(xui_widget group,xui_font font,const uid_document *doc,uid_id id,float zoom,xui_surface image)
{
    uid_list_rows rows;
    int result=uidSelectionOptionsGet(doc,id,&rows);
    if (result) return result;
    xui_rect_t crops[2];
    uidSelectionReadCrops(doc,id,crops);
    for (int i=0;!result && i<rows.count;++i) {
        const xui_radio_desc_t desc={.iSize=sizeof(desc),.sText=rows.items[i].text,.pFont=font};
        xui_widget radio=NULL;
        result=xuiRadioGroupAddOption(group,&radio,&desc);
        if (!result) result=applyRadio(radio,doc,id,1,zoom);
        if (!result && image) result=uidSelectionSetImage(radio,UID_SELECTION_RADIO,image,crops);
        if (!result) result=xuiWidgetSetEnabled(radio,rows.items[i].enabled);
    }
    if (!result) result=uidSelectionSelectMember(group,uidSelectionOptionsIndex(doc,id,&rows));
    uidListRowsClear(&rows);
    return result;
}

xui_widget uidSelectionNextMember(xui_widget group,xui_widget previous)
{
    xui_context context=xuiWidgetGetContext(group);
    xui_widget_type radio=xuiRadioGetType(context),card=xuiCheckCardGetType(context);
    xui_widget child=previous ? xuiWidgetGetNextSibling(previous) : xuiWidgetGetFirstChild(group);
    for (;child;child=xuiWidgetGetNextSibling(child)) {
        xui_widget_type type=xuiWidgetGetType(child);
        if (type==radio || type==card) return child;
    }
    return NULL;
}

int uidSelectionSelectMember(xui_widget group,int index)
{
    for (xui_widget child=NULL;index>=0 && (child=uidSelectionNextMember(group,child));) {
        if (index--==0)
            return xuiRadioGroupSetSelectedWidget(group,child);
    }
    return xuiRadioGroupSetSelectedIndex(group,-1);
}
