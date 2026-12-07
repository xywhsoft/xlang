#include "uid_combo.h"
#include "uid_input_fields.h"
#include "uid_internal.h"

int uidComboSelectable(const uid_combo_items *items,int index)
{
    return index>=0 && index<items->count && items->items[index].bEnabled && !items->items[index].bSeparator;
}

int uidComboIndexForValue(const uid_combo_items *items,int value)
{
    for (int i=0;i<items->count;++i)
        if (uidComboSelectable(items,i) && items->items[i].iValue==value) return i;
    return -1;
}

int uidComboInitial(const uid_document *document,uid_id id,const uid_combo_items *items)
{
    if (uid_num(document,id,"data.noSelection",0)) return -1;
    if (uid_num(document,id,"behavior.useValue",0))
        return uidComboIndexForValue(items,(int)uid_num(document,id,"data.selectedValue",1));
    int index=(int)uid_num(document,id,"data.selected",0);
    return uidComboSelectable(items,index) ? index : -1;
}

int uidComboCreate(xui_context context,xui_font font,xui_widget *out)
{
    const xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=font,.iSelected=-1};
    return xuiComboBoxCreate(context,out,&desc);
}

#define APPLY(call) do { int result_=(call); if (result_) return result_; } while (0)
#define N(KEY,DEFAULT) uid_num(document,id,KEY,DEFAULT)

float uidComboRowHeight(const uid_document *document,uid_id id,float zoom)
{
    double height=N("metrics.itemHeight",24);
    return (float)(height>0 ? height : 24)*zoom;
}

int uidComboStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design)
{
    APPLY(xuiComboBoxSetPlaceholder(widget,uid_text(document,id,"text.placeholder","Select or type")));
    APPLY(xuiComboBoxSetPopupPlacement(widget,(int)N("behavior.popupPlacement",0)));
    APPLY(xuiComboBoxSetPopupHeight(widget,(float)N("metrics.popupHeight",0)*zoom));
    APPLY(xuiComboBoxSetPopupMaxHeight(widget,(float)N("metrics.popupMaxHeight",240)*zoom));
    APPLY(xuiComboBoxSetMetrics(widget,uidComboRowHeight(document,id,zoom),(float)N("metrics.borderWidth",1)*zoom));
#define C(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    const uint32_t base[]={UID_PICKER_COLORS(C,"combobox")},border[]={UID_PICKER_BORDER(C,"combobox")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"combobox",0x34475DFFu,0x9AA8BAFFu)};
    const uint32_t buttons[]={UID_COMBO_BUTTONS(C)},popup[]={UID_COMBO_POPUP(C)};
#undef C
    APPLY(xuiComboBoxSetColors(widget,base[0],base[1],base[2],base[3],base[4],base[5]));
    APPLY(xuiComboBoxSetBorderColors(widget,border[0],border[1],border[2]));
    APPLY(xuiComboBoxSetArrowColors(widget,arrows[0],arrows[1]));
    APPLY(xuiComboBoxSetButtonColors(widget,buttons[0],buttons[1],buttons[2]));
    APPLY(xuiComboBoxSetPopupColors(widget,popup[0],popup[1],popup[2],popup[3],popup[4],popup[5],popup[6],popup[7]));
    if (!design) return XUI_OK;
#define C(KEY,LABEL,STYLE,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
        .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)N(KEY,DEFAULT)}},
    const xui_style_property_t props[]={
        UID_COMBO_COLORS(C)
        {.iSize=sizeof(xui_style_property_t),.sName="combobox.border.width",
         .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_FLOAT,.fFloat=(float)N("metrics.borderWidth",1)*zoom}}
    };
#undef C
    return xuiWidgetSetInlineStyle(widget,props,sizeof(props)/sizeof(*props));
}

int uidComboApply(xui_widget widget,const uid_document *document,uid_id id)
{
    uid_combo_items items;
    int result=uidComboItemsGet(document,id,&items);
    if (result) return result;
    result=xuiComboBoxSetItemData(widget,items.items,items.count);
    int selected=uidComboInitial(document,id,&items);
    uidComboItemsClear(&items);
    if (result) return result;
    APPLY(xuiComboBoxSetSelected(widget,selected));
    int mode=(int)N("behavior.mode",XUI_COMBOBOX_MODE_SELECT);
    APPLY(xuiComboBoxSetMode(widget,mode));
    if (mode==XUI_COMBOBOX_MODE_EDIT)
        APPLY(xuiComboBoxSetText(widget,uid_text(document,id,"text.inputText","")));
    APPLY(xuiComboBoxSetMaxLength(widget,(int)N("text.maxLength",0)));

    uid_input_titles titles;
    result=uidInputTitlesGet(document,id,&titles);
    for (int i=0;!result && i<XUI_INPUT_MENU_COUNT;++i)
        if (titles.text[i]) result=xuiComboBoxSetInputMenuTitle(widget,i,titles.text[i]);
    uidInputTitlesClear(&titles);
    return result;
}
