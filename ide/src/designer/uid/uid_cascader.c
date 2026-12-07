#include "uid_cascader.h"
#include "uid_internal.h"

int uidCascaderPath(const uid_tree_items *tree,int id,int anyLevel,int values[XUI_CASCADER_PATH_CAPACITY])
{
    int index=uidTreeFind(tree,id);
    if (index<0 || (!anyLevel && uidTreeHasChildren(tree,id))) return 0;
    int depth=uidTreeDepth(tree,index)+1;
    if (depth>XUI_CASCADER_PATH_CAPACITY) return 0;
    for (int i=depth-1; i>=0; --i) {
        const uid_tree_item *item=&tree->items[index];
        if (!item->enabled) return 0;
        values[i]=item->value;
        index=uidTreeFind(tree,item->parent);
    }
    return depth;
}

int uidCascaderPopulate(xui_widget widget,const uid_tree_items *tree,int selected)
{
    xui_cascader_item_t items[XUI_CASCADER_ITEM_CAPACITY];
    for (int i=0; i<tree->count; ++i) {
        const uid_tree_item *item=&tree->items[i];
        items[i]=(xui_cascader_item_t){.sText=item->text,.iValue=item->value,.iParent=uidTreeFind(tree,item->parent),
            .iFlags=(item->enabled ? 0u : XUI_CASCADER_ITEM_DISABLED)|(item->leaf ? XUI_CASCADER_ITEM_LEAF : 0u)};
    }
    int result=xuiCascaderSetItems(widget,items,tree->count);
    if (result) return result;
    int values[XUI_CASCADER_PATH_CAPACITY];
    int depth=uidCascaderPath(tree,selected,xuiCascaderGetSelectAnyLevel(widget),values);
    return xuiCascaderSetSelectedPath(widget,values,depth);
}

int uidCascaderItemsGet(const uid_document *document,uid_id id,uid_tree_items *tree)
{
    uid_value items;
    return uidGetProperty(document,id,"data.items",&items)==UID_OK && items.kind==UID_ARRAY ?
        uidCascaderItemsRead(items.text,tree) : UID_INVALID;
}

int uidCascaderApply(xui_widget widget,const uid_document *document,uid_id id)
{
    uid_tree_items tree;
    int result=uidCascaderItemsGet(document,id,&tree);
    if (result) return result;
    result=uidCascaderPopulate(widget,&tree,(int)uid_num(document,id,"data.selectedPath",3));
    uidTreeItemsClear(&tree);
    return result;
}

#define APPLY(call) do { int result_=(call); if (result_) return result_; } while (0)
#define N(KEY,DEFAULT) uid_num(document,id,KEY,DEFAULT)

uid_cascader_metrics uidCascaderMetrics(const uid_document *document,uid_id id,float zoom)
{
    float itemHeight=(float)N("metrics.itemHeight",24);
    float columnWidth=(float)N("metrics.columnWidth",150);
    float popupMaxHeight=(float)N("metrics.popupMaxHeight",240);
    /* A zero supplied to the standalone constructor uses the native default. */
    return (uid_cascader_metrics){
        .itemHeight=(itemHeight>0 ? itemHeight : 32)*zoom,
        .borderWidth=(float)N("metrics.borderWidth",1)*zoom,
        .columnWidth=(columnWidth>0 ? columnWidth : 120)*zoom,
        .popupHeight=(float)N("metrics.popupHeight",0)*zoom,
        .popupMaxHeight=(popupMaxHeight>0 ? popupMaxHeight : 224)*zoom
    };
}

int uidCascaderStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom,int design)
{
    APPLY(xuiCascaderSetPlaceholder(widget,uid_text(document,id,"text.placeholder","Select path")));
    APPLY(xuiCascaderSetSeparator(widget,uid_text(document,id,"text.separator","/")));
    APPLY(xuiCascaderSetShowAllLevels(widget,(int)N("behavior.showAllLevels",1)));
    APPLY(xuiCascaderSetClearable(widget,(int)N("behavior.clearable",1)));
    APPLY(xuiCascaderSetSelectAnyLevel(widget,(int)N("behavior.selectAnyLevel",0)));
    APPLY(xuiCascaderSetExpandTrigger(widget,(int)N("behavior.expandTrigger",0)));
    APPLY(xuiCascaderSetPopupPlacement(widget,(int)N("behavior.popupPlacement",0)));
    uid_cascader_metrics metrics=uidCascaderMetrics(document,id,zoom);
    APPLY(xuiCascaderSetPopupSize(widget,metrics.columnWidth,metrics.popupHeight,metrics.popupMaxHeight));
    APPLY(xuiCascaderSetMetrics(widget,metrics.itemHeight,metrics.borderWidth));

#define C(KEY,LABEL,STYLE,DEFAULT) (uint32_t)N(KEY,DEFAULT),
    const uint32_t placeholder[]={UID_CASCADER_PLACEHOLDER(C)},base[]={UID_PICKER_COLORS(C,"cascader")};
    const uint32_t border[]={UID_PICKER_BORDER(C,"cascader")};
    const uint32_t arrows[]={UID_PICKER_ARROWS(C,"cascader",0x8C9AAFFFu,0x8C9AAFFFu)};
    const uint32_t buttons[]={UID_CASCADER_BUTTONS(C)},popup[]={UID_CASCADER_POPUP(C)};
#undef C
    APPLY(xuiCascaderSetColors(widget,base[0],placeholder[0],base[1],base[2],base[3],base[4],base[5]));
    APPLY(xuiCascaderSetBorderColors(widget,border[0],border[1],border[2]));
    APPLY(xuiCascaderSetArrowColors(widget,arrows[0],arrows[1]));
    APPLY(xuiCascaderSetButtonColors(widget,buttons[0],buttons[1],buttons[2]));
    APPLY(xuiCascaderSetPopupColors(widget,popup[0],popup[1],popup[2],popup[3],popup[4],popup[5],
        popup[6],popup[7],popup[8],popup[9],popup[10]));
    if (design) {
#define C(KEY,LABEL,STYLE,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
    .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=(uint32_t)N(KEY,DEFAULT)}},
        const xui_style_property_t props[]={
            UID_CASCADER_COLORS(C)
            {.iSize=sizeof(xui_style_property_t),.sName="cascader.border.width",
             .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_FLOAT,.fFloat=metrics.borderWidth}}
        };
#undef C
        return xuiWidgetSetInlineStyle(widget,props,sizeof(props)/sizeof(*props));
    }
    return XUI_OK;
}
