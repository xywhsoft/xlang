#include "uid_picker.h"
#include "uid_cascader.h"
#include "uid_combo.h"
#include "uid_internal.h"
#include "uid_table_edit_xui.h"
#include <math.h>
#include <string.h>

int uidColorPickerHex(const char *text,uint32_t *out)
{
    if (!text || *text!='#') return 0;
    size_t length=strlen(++text);
    if (length!=6 && length!=8) return 0;
    uint32_t color=0;
    for (size_t i=0;i<length;++i) {
        unsigned char ch=(unsigned char)text[i];
        if (ch>='A' && ch<='F') ch=(unsigned char)(ch-'A'+'a');
        int digit=ch>='0' && ch<='9' ? ch-'0' : ch>='a' && ch<='f' ? ch-'a'+10 : -1;
        if (digit<0) return 0;
        color=(color<<4)|(uint32_t)digit;
    }
    *out=length==6 ? (color<<8)|255u : color;
    return 1;
}

int uidColorPickerCreate(xui_context context,xui_font font,xui_widget *out)
{
    const xui_color_picker_desc_t desc={.iSize=sizeof(desc),.pFont=font,.iColor=UID_COLOR_DEFAULT,.bAlphaEnabled=1};
    return xuiColorPickerCreate(context,out,&desc);
}

#define N(KEY,DEFAULT) uid_num(document,id,KEY,DEFAULT)
#define APPLY(call) do { int result_=(call); if (result_) return result_; } while (0)

/* The protected SDK imposes minimum dimensions, and the standalone registry
   also contains older saved dimensions below those limits. */
void uidPickerPopupSize(const uid_document *document,uid_id id,const uid_date_picker_state *date,float zoom,float *width,float *height)
{
    float minimumWidth=408,minimumHeight=260;
    if (date) {
        minimumWidth=268;
        minimumHeight=290;
        switch (date->mode) {
        case XUI_DATE_PICKER_MODE_TIME:
        case XUI_DATE_PICKER_MODE_TIME_RANGE: minimumHeight=148; break;
        case XUI_DATE_PICKER_MODE_DATETIME: minimumWidth=420; break;
        case XUI_DATE_PICKER_MODE_DATE_RANGE: minimumWidth=380; break;
        case XUI_DATE_PICKER_MODE_DATETIME_RANGE: minimumWidth=380; minimumHeight=386; break;
        }
        if (date->nullable) minimumWidth=fmaxf(minimumWidth,324);
    }
    float authoredWidth=(float)N("metrics.popupWidth",date ? 280 : 260);
    float authoredHeight=(float)N("metrics.popupHeight",date ? 300 : 250);
    *width=authoredWidth>0 ? fmaxf(minimumWidth,authoredWidth*zoom) : 0;
    *height=authoredHeight>0 ? fmaxf(minimumHeight,authoredHeight*zoom) : 0;
}

static int inline_color_picker(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
#define COLOR(KEY,LABEL,NAME,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=NAME, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)N(KEY,DEFAULT)}},
    const xui_style_property_t props[]={
        UID_PICKER_COLORS(COLOR,"colorpicker") UID_PICKER_BORDER(COLOR,"colorpicker")
        UID_PICKER_ARROWS(COLOR,"colorpicker",0x2A5C88FFu,0x8694A4B4u) UID_COLOR_BUTTONS(COLOR)
        UID_PICKER_POPUP_COLORS(COLOR,"colorpicker") UID_PICKER_SEPARATOR(COLOR,"colorpicker")
        {.iSize=sizeof(xui_style_property_t),.sName="colorpicker.border.width",
         .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_FLOAT,.fFloat=(float)N("metrics.borderWidth",1)*zoom}}
    };
#undef COLOR
    return xuiWidgetSetInlineStyle(widget,props,sizeof(props)/sizeof(*props));
}

int uidColorPickerStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design)
{
    uint32_t color=(uint32_t)N("value.color",UID_COLOR_DEFAULT);
    if (N("value.useHex",0)) (void)uidColorPickerHex(uid_text(document,id,"value.hex","#317ED6FF"),&color);
    APPLY(xuiColorPickerSetAlphaEnabled(widget,N("behavior.alphaEnabled",1)!=0));
    APPLY(xuiColorPickerSetColor(widget,color));
    uid_color_palette palette;
    APPLY(uidColorPaletteGet(document,id,&palette));
    APPLY(xuiColorPickerSetPalette(widget,palette.colors,palette.count));
    float width,height;
    uidPickerPopupSize(document,id,NULL,zoom,&width,&height);
    APPLY(xuiColorPickerSetPopupSize(widget,width,height));
    APPLY(xuiColorPickerSetPopupPlacement(widget,(int)N("behavior.popupPlacement",0)));
    APPLY(xuiColorPickerSetMetrics(widget,(float)N("metrics.borderWidth",1)*zoom));
#define C(KEY,LABEL,NAME,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    const uint32_t base[]={UID_PICKER_COLORS(C,"colorpicker")};
    const uint32_t border[]={UID_PICKER_BORDER(C,"colorpicker")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"colorpicker",0x2A5C88FFu,0x8694A4B4u)};
    const uint32_t buttons[]={UID_COLOR_BUTTONS(C)};
    const uint32_t popup[]={UID_PICKER_POPUP_COLORS(C,"colorpicker") UID_PICKER_SEPARATOR(C,"colorpicker")};
#undef C
    APPLY(xuiColorPickerSetColors(widget,base[0],base[1],base[2],base[3],base[4],base[5]));
    APPLY(xuiColorPickerSetBorderColors(widget,border[0],border[1],border[2]));
    APPLY(xuiColorPickerSetArrowColors(widget,arrows[0],arrows[1]));
    APPLY(xuiColorPickerSetButtonColors(widget,buttons[0],buttons[1],buttons[2]));
    APPLY(xuiColorPickerSetPopupColors(widget,popup[0],popup[1],popup[2],popup[3],popup[4],popup[5],popup[6],popup[7],popup[8]));
    return design ? inline_color_picker(widget,document,id,zoom) : XUI_OK;
}

static int passive_popup(xui_widget widget,xui_widget popup,xui_widget focus)
{
    if (!popup) return XUI_OK;
    xui_context context=xuiWidgetGetContext(widget);
    APPLY(xuiPopupSetClosePolicy(popup,XUI_POPUP_OUTSIDE_IGNORE,XUI_POPUP_OWNER_PASSTHROUGH,XUI_POPUP_ESCAPE_IGNORE));
    APPLY(xuiPopupSetFocusPolicy(popup,XUI_POPUP_FOCUS_NONE,NULL));
    APPLY(xuiWidgetSetHitTestVisible(popup,0));
    /* Canvas previews must sit below property dialogs and their menus. */
    APPLY(xuiWidgetSetLayer(popup,XUI_LAYER_NORMAL,0));
    if (focus && focus!=xuiGetFocusWidget(context)) (void)xuiSetFocusWidget(context,focus);
    return XUI_OK;
}

int uidColorPickerOpenPreview(xui_widget widget)
{
    xui_widget focus=xuiGetFocusWidget(xuiWidgetGetContext(widget));
    int result=xuiColorPickerOpen(widget);
    return result ? result : passive_popup(widget,xuiColorPickerGetPopupWidget(widget),focus);
}

int uidDatePickerOpenPreview(xui_widget widget)
{
    xui_widget focus=xuiGetFocusWidget(xuiWidgetGetContext(widget));
    int result=xuiDatePickerOpen(widget);
    return result ? result : passive_popup(widget,xuiDatePickerGetPopupWidget(widget),focus);
}

int uidComboOpenPreview(xui_widget widget)
{
    xui_widget focus=xuiGetFocusWidget(xuiWidgetGetContext(widget));
    int result=xuiComboBoxOpen(widget);
    return result ? result : passive_popup(widget,xuiComboBoxGetPopupWidget(widget),focus);
}

int uidCascaderOpenPreview(xui_widget widget)
{
    xui_widget focus=xuiGetFocusWidget(xuiWidgetGetContext(widget));
    int result=xuiCascaderOpen(widget);
    return result ? result : passive_popup(widget,xuiCascaderGetPopupWidget(widget),focus);
}

int uidDatePickerCreate(xui_context context,xui_font font,xui_widget *out)
{
    const xui_date_picker_desc_t desc={.iSize=sizeof(desc),.pFont=font,.bNullable=1};
    return xuiDatePickerCreate(context,out,&desc);
}

int uidDatePickerIsRange(int mode)
{
    return mode==XUI_DATE_PICKER_MODE_DATE_RANGE || mode==XUI_DATE_PICKER_MODE_TIME_RANGE ||
        mode==XUI_DATE_PICKER_MODE_DATETIME_RANGE;
}

static int64_t picker_date(const uid_document *document,uid_id id,const char *key,const char *fallback,int mode)
{
    const char *text=uid_text(document,id,key,fallback);
    int64_t value;
    int clock=mode==XUI_DATE_PICKER_MODE_TIME || mode==XUI_DATE_PICKER_MODE_TIME_RANGE;
    if (clock && uidTableEditorParseDate(text,XUI_DATE_PICKER_MODE_TIME,&value)) return value;
    if (uidTableEditorParseDate(text,XUI_DATE_PICKER_MODE_DATE,&value)) return clock ? xrtTimePart(value) : value;
    if (!uidTableEditorParseDate(fallback,XUI_DATE_PICKER_MODE_DATE,&value)) return 0;
    if (clock) return xrtTimePart(value);
    int64_t time;
    if ((mode==XUI_DATE_PICKER_MODE_DATETIME || mode==XUI_DATE_PICKER_MODE_DATETIME_RANGE) &&
        uidTableEditorParseDate(text,XUI_DATE_PICKER_MODE_TIME,&time)) return xrtDatePart(value)+time;
    return value;
}

int uidDatePickerReadState(const uid_document *document,uid_id id,uid_date_picker_state *state)
{
    *state=(uid_date_picker_state){0};
    state->mode=(int)N("behavior.mode",0);
    state->nullable=N("behavior.nullable",1)!=0;
    state->hasValue=N("value.hasValue",1)!=0;
    state->hasMin=N("limits.hasMin",0)!=0;
    state->hasMax=N("limits.hasMax",0)!=0;
    state->value=picker_date(document,id,"value.value",UID_DATE_VALUE,state->mode);
    state->start=picker_date(document,id,"value.rangeStart",UID_DATE_VALUE,state->mode);
    state->end=picker_date(document,id,"value.rangeEnd",UID_DATE_RANGE_END,state->mode);
    state->minimum=picker_date(document,id,"limits.min",UID_DATE_MINIMUM,state->mode);
    state->maximum=picker_date(document,id,"limits.max",UID_DATE_MAXIMUM,state->mode);
    if (state->hasMin && state->hasMax && state->minimum>state->maximum) {
        int64_t swap=state->minimum;
        state->minimum=state->maximum;
        state->maximum=swap;
    }
    if (state->start>state->end) {
        int64_t swap=state->start;
        state->start=state->end;
        state->end=swap;
    }
    (void)uidParseDuration(uid_text(document,id,"value.defaultRangeSpan","1d"),XRT_TIME_SECOND,&state->span);
    return UID_OK;
}

static int inline_date_picker(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
#define COLOR(KEY,LABEL,NAME,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=NAME, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)N(KEY,DEFAULT)}},
    const xui_style_property_t props[]={
        UID_PICKER_COLORS(COLOR,"datepicker") UID_PICKER_BORDER(COLOR,"datepicker")
        UID_PICKER_ARROWS(COLOR,"datepicker",0x3C5268FFu,0x96A2AEFFu) UID_PICKER_POPUP_COLORS(COLOR,"datepicker")
        UID_DATE_POPUP_STATUS(COLOR) UID_PICKER_SEPARATOR(COLOR,"datepicker")
        {.iSize=sizeof(xui_style_property_t),.sName="datepicker.border.width",
         .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_FLOAT,.fFloat=(float)N("metrics.borderWidth",1)*zoom}}
    };
#undef COLOR
    return xuiWidgetSetInlineStyle(widget,props,sizeof(props)/sizeof(*props));
}

int uidDatePickerStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design)
{
    uid_date_picker_state state;
    uidDatePickerReadState(document,id,&state);
    APPLY(xuiDatePickerSetMode(widget,state.mode));
    APPLY(xuiDatePickerSetNullable(widget,state.nullable));
    APPLY(xuiDatePickerSetFormat(widget,uid_text(document,id,"text.format","yyyy-mm-dd")));
    APPLY(xuiDatePickerSetRangeSeparator(widget,uid_text(document,id,"text.rangeSeparator"," - ")));
    APPLY(xuiDatePickerSetShowSecond(widget,N("behavior.showSecond",0)!=0));
    APPLY(xuiDatePickerSetFirstDayOfWeek(widget,(int)N("behavior.firstDayOfWeek",1)));
    APPLY(xuiDatePickerSetLimitRange(widget,state.hasMin,state.minimum,state.hasMax,state.maximum));
    APPLY(xuiDatePickerSetDefaultRangeSpan(widget,state.span));
    if (state.hasValue) {
        if (uidDatePickerIsRange(state.mode)) APPLY(xuiDatePickerSetRangeValue(widget,state.start,state.end));
        else APPLY(xuiDatePickerSetValue(widget,state.value));
    } else if (state.nullable) APPLY(xuiDatePickerClearValue(widget));
    float width,height;
    uidPickerPopupSize(document,id,&state,zoom,&width,&height);
    APPLY(xuiDatePickerSetPopupSize(widget,width,height));
    APPLY(xuiDatePickerSetPopupPlacement(widget,(int)N("behavior.popupPlacement",0)));
    APPLY(xuiDatePickerSetMetrics(widget,(float)N("metrics.borderWidth",1)*zoom));
#define C(KEY,LABEL,NAME,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    const uint32_t base[]={UID_PICKER_COLORS(C,"datepicker")}, border[]={UID_PICKER_BORDER(C,"datepicker")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"datepicker",0x3C5268FFu,0x96A2AEFFu)};
    const uint32_t popup[]={UID_PICKER_POPUP_COLORS(C,"datepicker") UID_DATE_POPUP_STATUS(C) UID_PICKER_SEPARATOR(C,"datepicker")};
#undef C
    APPLY(xuiDatePickerSetColors(widget,base[0],base[1],base[2],base[3],base[4],base[5]));
    APPLY(xuiDatePickerSetBorderColors(widget,border[0],border[1],border[2]));
    APPLY(xuiDatePickerSetArrowColors(widget,arrows[0],arrows[1]));
    APPLY(xuiDatePickerSetPopupColors(widget,popup[0],popup[1],popup[2],popup[3],popup[4],popup[5],
        popup[6],popup[7],popup[8],popup[9],popup[10]));
    return design ? inline_date_picker(widget,document,id,zoom) : XUI_OK;
}

#undef APPLY
#undef N
