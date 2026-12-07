#include "uid_panel.h"
#include "uid_display_fields.h"
#include "uid_internal.h"
#include "uid_layout.h"

const uid_property_desc *uidPanelProperties(int *count)
{
    static const uid_choice alignment[]={
        {"左对齐",UID_PANEL_TITLE_FLAGS},
        {"居中",XUI_TEXT_ALIGN_CENTER|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP},
        {"右对齐",XUI_TEXT_ALIGN_RIGHT|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP},
    };
#define COLOR(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    {.id=KEY,.name=LABEL,.description=LABEL,.category="面板外观",.initial={UID_COLOR,INITIAL,NULL},.flags=UID_MULTIEDIT,.maximum=UINT32_MAX},
#define METRIC(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    {.id=KEY,.name=LABEL,.description=LABEL,.category="面板尺寸",.initial={UID_NUMBER,INITIAL,NULL},.flags=UID_MULTIEDIT,.maximum=4096},
#define CROP(FIELD,KEY,LABEL,GROUP,INITIAL,MIN,MAX) \
    {.id=KEY,.name=LABEL,.description=LABEL,.category="图标裁剪",.initial={UID_NUMBER,INITIAL,NULL},.flags=UID_CUSTOM_EDITOR,.minimum=MIN,.maximum=MAX},
    static const uid_property_desc properties[]={
        {.id="data.iconSource",.name="编辑标题图标",.description="选择图片并在原图上裁剪。",
         .category="标题图标",.initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR},
        COLOR(TitleColor,"appearance.titleColor","标题文字颜色","text.color",0x233246FFu,0)
        COLOR(Border,"appearance.borderColor","边框颜色","panel.border.color",0x9EB6D1FFu,0)
        UID_PANEL_COLORS(COLOR)
        METRIC(Border,"appearance.borderWidth","边框宽度","panel.border.width",1,1)
        UID_PANEL_METRICS(METRIC)
        {.id="text.flags",.name="标题对齐",.description="标题文字的水平对齐方式。",
         .category="面板外观",.initial={UID_NUMBER,UID_PANEL_TITLE_FLAGS,NULL},.flags=UID_MULTIEDIT,
         .maximum=UINT32_MAX,.choices=alignment,.choice_count=sizeof(alignment)/sizeof(*alignment)},
        {.id="behavior.clientClip",.name="裁剪内容区",.description="隐藏超出内容区的子控件部分。",
         .category="面板布局",.initial={UID_BOOL,1,NULL},.flags=UID_MULTIEDIT,.maximum=1},
        UID_ARTWORK_CROP(CROP,"icon")
    };
#undef CROP
#undef METRIC
#undef COLOR
    *count=sizeof(properties)/sizeof(*properties);
    return properties;
}

int uidPanelLegacyDefault(const char *key,uid_value *out)
{
#define COLOR(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) {KEY,{UID_COLOR,LEGACY,NULL}},
#define METRIC(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) {KEY,{UID_NUMBER,LEGACY,NULL}},
    static const struct { const char *key; uid_value value; } defaults[]={
        UID_PANEL_COLORS(COLOR)
        UID_PANEL_METRICS(METRIC)
        COLOR(Border,"appearance.borderColor","","",0,0x7FC4E5FFu)
    };
#undef METRIC
#undef COLOR
    for (size_t i=0;i<sizeof(defaults)/sizeof(*defaults);++i) {
        if (strcmp(key,defaults[i].key)) continue;
        *out=defaults[i].value;
        return 1;
    }
    return 0;
}

#define HAS(KEY) uidLayoutHas(doc,id,KEY)
#define NUM(KEY,INITIAL) uid_num(doc,id,KEY,INITIAL)
#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)

int uidPanelApply(xui_widget panel,const uid_document *doc,uid_id id,float zoom)
{
    TRY(xuiPanelSetTitleColor(panel,(uint32_t)NUM("appearance.titleColor",0x233246FFu)));
#define COLOR(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    if (HAS(KEY)) TRY(xuiPanelSet##METHOD(panel,(uint32_t)NUM(KEY,INITIAL)));
    UID_PANEL_COLORS(COLOR)
#undef COLOR
#define METRIC(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    if (HAS(KEY)) TRY(xuiPanelSet##METHOD(panel,(float)NUM(KEY,INITIAL)*zoom));
    UID_PANEL_METRICS(METRIC)
#undef METRIC
    if (HAS("appearance.borderWidth") || HAS("appearance.borderColor"))
        TRY(xuiPanelSetBorder(panel,(float)NUM("appearance.borderWidth",1)*zoom,
                             (uint32_t)NUM("appearance.borderColor",0x9EB6D1FFu)));
    if (HAS("text.flags")) TRY(xuiPanelSetTitleAlign(panel,(uint32_t)NUM("text.flags",UID_PANEL_TITLE_FLAGS)));
    if (HAS("behavior.clientClip")) TRY(xuiPanelSetClientClip(panel,NUM("behavior.clientClip",1)!=0));
    return XUI_OK;
}
#undef TRY

int uidPanelInlineStyles(const uid_document *doc,uid_id id,float zoom,xui_style_property_t *out)
{
    int count=0;
#define PROPERTY(FLAG,NAME,TYPE,FIELD,VALUE) \
    if (FLAG) out[count++]=(xui_style_property_t){.iSize=sizeof(xui_style_property_t),.sName=NAME, \
        .tValue={.iSize=sizeof(xui_style_value_t),.iType=TYPE,.FIELD=VALUE}};
#define COLOR(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    PROPERTY(HAS(KEY),STYLE,XUI_STYLE_VALUE_COLOR,iColor,(uint32_t)NUM(KEY,INITIAL))
#define METRIC(METHOD,KEY,LABEL,STYLE,INITIAL,LEGACY) \
    PROPERTY(HAS(KEY),STYLE,XUI_STYLE_VALUE_FLOAT,fFloat,(float)NUM(KEY,INITIAL)*zoom)
    UID_PANEL_CHROME_COLORS(COLOR)
    COLOR(Border,"appearance.borderColor","","panel.border.color",0x9EB6D1FFu,0)
    UID_PANEL_METRICS(METRIC)
    METRIC(Border,"appearance.borderWidth","","panel.border.width",1,1)
    PROPERTY(HAS("behavior.clientClip"),"panel.client.clip",XUI_STYLE_VALUE_BOOL,iInt,NUM("behavior.clientClip",1)!=0)
#undef METRIC
#undef COLOR
#undef PROPERTY
    return count;
}

int uidPanelTitlePreview(xui_widget panel,const uid_document *doc,uid_id id)
{
    xui_style_property_t entries[3];
    int count=0;
    xui_style_property_t inherited={.iSize=sizeof(inherited)};
#define TITLE(KEY,NAME,TYPE,FIELD,FALLBACK) \
    if (HAS(KEY) && xuiWidgetGetInlineStyleProperty(panel,NAME,&inherited)!=XUI_OK) \
        entries[count++]=(xui_style_property_t){.iSize=sizeof(xui_style_property_t),.sName=NAME, \
            .tValue={.iSize=sizeof(xui_style_value_t),.iType=TYPE,.FIELD=(uint32_t)NUM(KEY,FALLBACK)}};
    TITLE("textColor","text.color",XUI_STYLE_VALUE_COLOR,iColor,0x233246FFu)
    TITLE("appearance.disabledTitleColor","text.disabled_color",XUI_STYLE_VALUE_COLOR,iColor,0x8C9AAFFFu)
    TITLE("text.flags","text.flags",XUI_STYLE_VALUE_INT,iInt,UID_PANEL_TITLE_FLAGS)
#undef TITLE
    return count ? xuiWidgetSetInlineStyle(xuiPanelGetTitleWidget(panel),entries,count) : XUI_OK;
}
#undef HAS
#undef NUM
