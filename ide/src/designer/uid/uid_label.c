#include "uid_label.h"
#include "uid_internal.h"
#include "uid_layout.h"
#include <math.h>

const uid_property_desc *uidLabelProperties(int *count)
{
    static const uid_choice alignment[]={
        {"左对齐",UID_LABEL_DEFAULT_FLAGS},
        {"居中",XUI_TEXT_ALIGN_CENTER|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP},
        {"右对齐",XUI_TEXT_ALIGN_RIGHT|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP},
    };
    static const uid_choice wrap[]={
        {"不换行",XUI_TEXT_WRAP_NONE},
        {"按词换行",XUI_TEXT_WRAP_WORD},
        {"按字符换行",XUI_TEXT_WRAP_CHAR},
    };
#define COLOR(METHOD,KEY,STORED,LABEL,STYLE,DEFAULT) \
    {.id=KEY,.name=LABEL,.category="外观",.description=LABEL,.initial={UID_COLOR,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT,.maximum=UINT32_MAX},
#define CHOICE(METHOD,KEY,LABEL,STYLE,DEFAULT,OPTIONS,TYPE) \
    {.id=KEY,.name=LABEL,.category="文字排版",.description=LABEL,.initial={UID_NUMBER,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT,.maximum=UINT32_MAX,.choices=OPTIONS,.choice_count=sizeof(OPTIONS)/sizeof(*OPTIONS)},
#define GAP(METHOD,KEY,LABEL,STYLE) \
    {.id=KEY,.name=LABEL,.category="文字排版",.description=LABEL,.initial={UID_NUMBER,0,NULL}, \
     .flags=UID_MULTIEDIT,.maximum=XUI_LAYOUT_UNBOUNDED},
    static const uid_property_desc properties[]={
        UID_LABEL_COLORS(COLOR)
        UID_LABEL_CHOICES(CHOICE)
        {.id="text.underline",.name="下划线",.category="文字排版",.description="为文字绘制下划线。",
         .initial={UID_BOOL,0,NULL},.flags=UID_MULTIEDIT,.maximum=1},
        UID_LABEL_GAPS(GAP)
    };
#undef GAP
#undef CHOICE
#undef COLOR
    *count=sizeof(properties)/sizeof(*properties);
    return properties;
}

#define HAS(KEY) uidLayoutHas(doc,id,KEY)
#define NUMBER(KEY,DEFAULT) uid_num(doc,id,KEY,DEFAULT)
#define SPACING(KEY) ((float)fmin(NUMBER(KEY,0)*zoom,XUI_LAYOUT_UNBOUNDED))
#define APPLY(KEY,CALL) do { if (HAS(KEY)) { int status=(CALL); if (status) return status; } } while (0);

int uidLabelApply(xui_widget label,const uid_document *doc,uid_id id,float zoom)
{
#define COLOR(METHOD,KEY,STORED,LABEL,STYLE,DEFAULT) \
    APPLY(STORED,xuiLabelSet##METHOD(label,(uint32_t)NUMBER(KEY,DEFAULT)))
#define CHOICE(METHOD,KEY,LABEL,STYLE,DEFAULT,OPTIONS,TYPE) \
    APPLY(KEY,xuiLabelSet##METHOD(label,(int)NUMBER(KEY,DEFAULT)))
#define GAP(METHOD,KEY,LABEL,STYLE) APPLY(KEY,xuiLabelSet##METHOD(label,SPACING(KEY)))
    UID_LABEL_COLORS(COLOR)
    UID_LABEL_CHOICES(CHOICE)
    APPLY("text.underline",xuiLabelSetUnderline(label,NUMBER("text.underline",0)!=0))
    UID_LABEL_GAPS(GAP)
#undef GAP
#undef CHOICE
#undef COLOR
    return XUI_OK;
}
#undef APPLY

int uidLabelPreviewStyles(const uid_document *doc,uid_id id,float zoom,xui_style_property_t *out)
{
    int count=0;
#define STYLE(KEY,NAME,TYPE,FIELD,VALUE) \
    if (HAS(KEY)) out[count++]=(xui_style_property_t){.iSize=sizeof(*out),.sName=NAME, \
        .tValue={.iSize=sizeof(xui_style_value_t),.iType=TYPE,.FIELD=VALUE}};
#define COLOR(METHOD,KEY,STORED,LABEL,NAME,DEFAULT) \
    STYLE(STORED,NAME,XUI_STYLE_VALUE_COLOR,iColor,(uint32_t)NUMBER(KEY,DEFAULT))
#define CHOICE(METHOD,KEY,LABEL,NAME,DEFAULT,OPTIONS,CTYPE) \
    STYLE(KEY,NAME,XUI_STYLE_VALUE_INT,iInt,(int)NUMBER(KEY,DEFAULT))
#define GAP(METHOD,KEY,LABEL,NAME) STYLE(KEY,NAME,XUI_STYLE_VALUE_FLOAT,fFloat,SPACING(KEY))
    UID_LABEL_COLORS(COLOR)
    UID_LABEL_CHOICES(CHOICE)
    STYLE("text.underline","text.underline",XUI_STYLE_VALUE_BOOL,iInt,NUMBER("text.underline",0)!=0)
    UID_LABEL_GAPS(GAP)
#undef GAP
#undef CHOICE
#undef COLOR
#undef STYLE
    return count;
}
#undef SPACING
#undef NUMBER
#undef HAS
