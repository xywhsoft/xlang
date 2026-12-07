#include "designer/uid/uid_combo.h"
#include "ui/form_input_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_input_fields.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, OPEN_FIND, FIND_PICK, FIND_WHOLE, FIND_ORIGIN, FIND_RANGE, FIND_TAIL,
       SELECT_ALL, CARET_START, CANCEL, APPLY, ACTIONS };
enum { LOW, HIGH, CURRENT, STEP, PRECISION, RANGE_COUNT };
enum { PATTERN, REPLACEMENT };
enum { CHOICE_MODES, CHOICE_WINDOW, CHOICES };

static const char *const numberKeys[]={"value.min","value.max","value.value","value.step","value.precision"};
#define FLAG(KEY,LABEL,FLAG,DEFAULT) {KEY,LABEL,FLAG,DEFAULT},
static const struct {const char *key,*label; uint32_t flag; int initial;} findFlags[]={UID_TEXT_FIND_FLAGS(FLAG)};
#undef FLAG
enum { FIND_FLAGS=sizeof(findFlags)/sizeof(*findFlags) };

struct xide_form_input_view {
    xide_app *app;
    uid_document *model;
    uid_id id;
    uint64_t modelId,revision;
    int kind,part,selected,syncing;
    int tagRows[XUI_TAG_INPUT_TAG_CAPACITY],visibleTagCount,revealTag;
    int initialSelectionStart,initialSelectionEnd;
    int findPicking,findStart,findRangeStart,findRangeEnd;
    xui_widget window,host,preview,list,status,fields[XUI_INPUT_MENU_COUNT],checks[FIND_FLAGS],choices[CHOICES],actions[ACTIONS];
    uid_tag_items tags;
    char *initialMenuTitles;
};

static double number(const xide_form_input_view *view,const char *key,double fallback)
{
    uid_value value;
    return uidGetProperty(view->model,view->id,key,&value)==UID_OK ? value.number : fallback;
}

static const char *text(const xide_form_input_view *view,const char *key)
{
    uid_value value;
    return uidGetProperty(view->model,view->id,key,&value)==UID_OK ? value.text : "";
}

static void status(xide_form_input_view *view,const char *message)
{
    (void)xuiLabelSetText(view->status,message);
    xgeRenderRequest();
}

static int fieldNumber(xui_widget widget,double min,double max,int integer,double *out)
{
    const char *text=xuiInputGetText(widget);
    char *end;
    double value=strtod(text,&end);
    if (text==end || *end || !isfinite(value) || value<min || value>max || (integer && floor(value)!=value)) return 0;
    *out=value;
    return 1;
}

static void putNumber(xui_widget widget,double value)
{
    char text[48];
    snprintf(text,sizeof(text),"%.10g",value);
    (void)xuiInputSetText(widget,text);
}

static int readRange(xide_form_input_view *view,double values[RANGE_COUNT])
{
    for (int i=0;i<RANGE_COUNT;++i) {
        double min=i==STEP ? 0.000000001 : i==PRECISION ? 0 : -1e9;
        double max=i==PRECISION ? 9 : 1e9;
        if (!fieldNumber(view->fields[i],min,max,i==PRECISION,&values[i])) {
            status(view,"请输入有效数值和小数位数。");
            return 0;
        }
    }
    int integer=xuiCheckBoxGetChecked(view->checks[0]);
    if (values[LOW]>values[HIGH] || (integer && ceil(values[LOW])>floor(values[HIGH])) ||
        values[CURRENT]<values[LOW] || values[CURRENT]>values[HIGH]) {
        status(view,"请检查上下限及初始值。整数模式下范围须包含整数。");
        return 0;
    }
    return 1;
}

static int refreshRange(xide_form_input_view *view)
{
    double values[RANGE_COUNT];
    if (!readRange(view,values)) return 0;
    view->syncing=1;
    (void)xuiNumericInputSetInteger(view->preview,0);
    int result=xuiNumericInputSetRange(view->preview,(float)values[LOW],(float)values[HIGH]);
    if (!result) result=xuiNumericInputSetInteger(view->preview,xuiCheckBoxGetChecked(view->checks[0]));
    if (!result) result=xuiNumericInputSetStep(view->preview,(float)values[STEP]);
    if (!result) result=xuiNumericInputSetPrecision(view->preview,(int)values[PRECISION]);
    if (!result) result=xuiNumericInputSetValue(view->preview,(float)values[CURRENT]);
    view->syncing=0;
    status(view,result ? "无法应用当前范围。" : "");
    return result==XUI_OK;
}

static void sampleNumber(xui_widget widget,float value,void *user)
{
    (void)widget;
    xide_form_input_view *view=user;
    if (view->syncing) return;
    view->syncing=1;
    putNumber(view->fields[CURRENT],value);
    view->syncing=0;
}

static xui_find_options_t findOptions(const xide_form_input_view *view)
{
    xui_find_options_t options={.iSize=sizeof(options),.sPattern=xuiInputGetText(view->fields[PATTERN]),
        .sReplacement=xuiInputGetText(view->fields[REPLACEMENT]),.iStartOffset=view->findStart,
        .iRangeStart=view->findRangeStart,.iRangeEnd=view->findRangeEnd ? view->findRangeEnd : -1};
    for (int i=0;i<FIND_FLAGS;++i)
        if (xuiCheckBoxGetChecked(view->checks[i])) options.iFlags|=findFlags[i].flag;
    return options;
}

static int refreshFind(xide_form_input_view *view,int open)
{
    if (view->findPicking) return 1;
    xui_find_options_t options=findOptions(view);
    int start=(int)number(view,"value.selectionStart",0),end=(int)number(view,"value.selectionEnd",0);
    (void)xuiTextEditSetSelection(view->preview,start,end);
    (void)xuiTextEditGetSelection(view->preview,&start,&end);
    uidTextFindScope(&options,start,end);
    int hasRange=uidTextFindHasRange(&options);
    const char *scope=hasRange ?
        (options.iRangeEnd<0 ? "指定位置到文末" : "指定范围") :
        (options.iFlags&XUI_FIND_SELECTION) ? "尚未选择范围" : "正文全文";
    int mode=xuiComboBoxGetSelected(view->choices[CHOICE_MODES]);
    int result=uidTextFindPreview(view->preview,&options,mode);
    int noMatch=result==XUI_ERROR_NOT_FOUND ||
        (result==XUI_ERROR_UNSUPPORTED && (hasRange || !(options.iFlags&XUI_FIND_SELECTION)));
    if (result==XUI_OK && mode && *options.sPattern) {
        int matches=0;
        int first=hasRange ? options.iRangeStart : 0;
        int last=hasRange ? options.iRangeEnd : -1;
        (void)xuiFindCollectText(xuiTextEditGetText(view->preview),-1,options.sPattern,
            first,last,options.iFlags,NULL,0,&matches,NULL,0);
        char message[96];
        snprintf(message,sizeof(message),"%s · %d 处匹配",scope,matches);
        status(view,message);
    } else status(view,noMatch ? "没有匹配项。" :
                  result!=XUI_OK ? "请检查查找表达式与范围。" : scope);
    if (open) {
        int window=xuiComboBoxGetSelected(view->choices[CHOICE_WINDOW]);
        if (!window) { status(view,"请选择要预览的窗口。"); return 0; }
        if (uidTextFindWindow(view->preview,&options,window)!=XUI_OK) {
            status(view,"无法打开原生查找窗口。");
            return 0;
        }
    }
    return 1;
}

static void setFindPicking(xide_form_input_view *view,int picking)
{
    view->findPicking=picking;
    (void)xuiButtonSetText(view->actions[FIND_PICK],picking ? "返回查找结果" : "选择查找位置…");
    for (int i=FIND_ORIGIN;i<=FIND_TAIL;++i) (void)xuiWidgetSetEnabled(view->actions[i],picking);
    (void)xuiWidgetSetEnabled(view->actions[OPEN_FIND],!picking);
    (void)xuiWidgetSetEnabled(view->actions[APPLY],!picking);
    if (!picking) return;
    xui_find_options_t options=findOptions(view);
    (void)uidTextFindWindow(view->preview,&options,0);
    (void)xuiTextEditClearFind(view->preview);
    uidTextFindScope(&options,(int)number(view,"value.selectionStart",0),(int)number(view,"value.selectionEnd",0));
    int start=options.iStartOffset,end=start;
    if (uidTextFindHasRange(&options)) {
        start=options.iRangeStart;
        end=options.iRangeEnd<0 ? (int)strlen(xuiTextEditGetText(view->preview)) : options.iRangeEnd;
    }
    (void)xuiSetFocusWidget(view->app->context,view->preview);
    (void)xuiTextEditSetSelection(view->preview,start,end);
    status(view,"拖选一段正文作为查找范围，或单击设置查找位置。");
}

static void selectFindScope(xide_form_input_view *view,int action)
{
    int start,end;
    if (action==FIND_WHOLE) {
        view->findRangeStart=0;
        view->findRangeEnd=0;
    } else {
        if (!view->findPicking || xuiTextEditGetSelection(view->preview,&start,&end)!=XUI_OK) return;
        if (action==FIND_ORIGIN) view->findStart=start;
        else {
            if (action==FIND_RANGE && start==end) {
                status(view,"请先在正文中选中文字。");
                return;
            }
            view->findRangeStart=start;
            view->findRangeEnd=action==FIND_TAIL ? 0 : end;
        }
    }
    if (action!=FIND_ORIGIN) {
        for (int i=0;i<FIND_FLAGS;++i)
            if (findFlags[i].flag==XUI_FIND_SELECTION)
                (void)xuiCheckBoxSetChecked(view->checks[i],view->findRangeStart || view->findRangeEnd);
    }
    setFindPicking(view,0);
    (void)refreshFind(view,0);
}

static void sampleTags(xide_form_input_view *view)
{
    int result=uidTagItemsApply(view->preview,&view->tags,view->tagRows);
    view->visibleTagCount=result ? 0 : xuiTagInputGetTagCount(view->preview);
    status(view,result ? "无法刷新标签。" : view->visibleTagCount<view->tags.count ?
           "部分标签在当前规则下不显示，仍保存在清单中。" : "");
}

static int collectTag(xide_form_input_view *view)
{
    if (view->selected<0) return 1;
    const char *label=xuiInputGetText(view->fields[0]);
    if (!*label) { status(view,"请输入标签文字。"); return 0; }
    if (!strcmp(view->tags.items[view->selected],label)) return 1;
    char *copy=_strdup(label);
    if (!copy) { status(view,"无法暂存标签。"); return 0; }
    free(view->tags.items[view->selected]);
    view->tags.items[view->selected]=copy;
    return 1;
}

static void showTags(xide_form_input_view *view)
{
    view->syncing=1;
    const char *labels[XUI_TAG_INPUT_TAG_CAPACITY];
    for (int i=0;i<view->tags.count;++i) labels[i]=view->tags.items[i];
    (void)xuiListViewSetItems(view->list,labels,view->tags.count);
    (void)xuiListViewSetSelected(view->list,view->selected);
    int row=view->selected;
    view->revealTag=row+1;
    (void)xuiInputSetText(view->fields[0],row>=0 ? labels[row] : "");
    (void)xuiWidgetSetEnabled(view->fields[0],row>=0);
    (void)xuiWidgetSetEnabled(view->actions[ADD],view->tags.count<XUI_TAG_INPUT_TAG_CAPACITY);
    (void)xuiWidgetSetEnabled(view->actions[REMOVE],row>=0);
    (void)xuiWidgetSetEnabled(view->actions[UP],row>0);
    (void)xuiWidgetSetEnabled(view->actions[DOWN],row>=0 && row+1<view->tags.count);
    view->syncing=0;
    sampleTags(view);
}

static void selectTag(xui_widget widget,int index,void *user)
{
    xide_form_input_view *view=user;
    if (view->syncing || index<0 || index>=view->tags.count || index==view->selected) return;
    if (collectTag(view)) {
        view->selected=index;
        showTags(view);
    } else {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->selected);
        view->syncing=0;
    }
}

static int previewClick(xui_widget widget,const xui_event_t *event,void *user)
{
    (void)widget;
    xide_form_input_view *view=user;
    if (view->part!=XIDE_INPUT_TAGS || event->iButton!=XUI_POINTER_BUTTON_LEFT) return XUI_OK;
    xui_rect_t bounds=xuiWidgetGetWorldRect(view->preview);
    int index=uidTagHit(view->preview,event->fX-bounds.fX,event->fY-bounds.fY,NULL);
    if (index<0 || index>=view->visibleTagCount) return XUI_OK;
    selectTag(view->list,view->tagRows[index],view);
    return XUI_EVENT_DISPATCH_STOP;
}

static void changed(xui_widget widget,const char *value,void *user)
{
    (void)value;
    xide_form_input_view *view=user;
    if (view->syncing || !view->preview) return;
    if (view->part==XIDE_INPUT_TAGS && collectTag(view)) sampleTags(view);
    else if (view->part==XIDE_INPUT_RANGE) (void)refreshRange(view);
    else if (view->part==XIDE_INPUT_FIND) (void)refreshFind(view,0);
    else if (view->part==XIDE_INPUT_MENU) {
        for (int i=0;i<XUI_INPUT_MENU_COUNT;++i)
            if (view->fields[i]==widget)
                (void)uidInputMenuSet(view->preview,view->kind,i,xuiInputGetText(widget));
    }
}

static void choice(xui_widget widget,int index,int value,void *user)
{
    (void)index;
    (void)value;
    changed(widget,NULL,user);
}

static void checked(xui_widget widget,int state,void *user)
{
    (void)state;
    changed(widget,NULL,user);
}

static void closeView(xide_form_input_view *view)
{
    if (view->part==XIDE_INPUT_FIND && view->preview) {
        xui_find_options_t options={0};
        (void)uidTextFindWindow(view->preview,&options,0);
    }
    (void)xideDialogSetOpen(view->window,0);
}

static void cancelView(xui_widget widget,void *user)
{
    (void)widget;
    closeView(user);
}

static void apply(xide_form_input_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开属性表单。");
        return;
    }
    uid_change changes[12+FIND_FLAGS];
    int count=0,result=UID_OK;
    char *json=NULL;
    uid_id id=view->id;
#define CHANGE(KEY,VALUE) changes[count++]=(uid_change){id,KEY,VALUE}
    if (view->part==XIDE_INPUT_TAGS) {
        if (!collectTag(view)) return;
        result=uidTagItemsWrite(&view->tags,&json);
        CHANGE("data.tags",uidArray(json));
    } else if (view->part==XIDE_INPUT_MENU) {
        uid_input_titles titles={0};
        for (int i=0;i<XUI_INPUT_MENU_COUNT;++i) titles.text[i]=(char*)xuiInputGetText(view->fields[i]);
        result=uidInputTitlesWrite(&titles,&json);
        if (!result && strcmp(json,view->initialMenuTitles)) CHANGE("data.menuTitles",uidArray(json));
    } else if (view->part==XIDE_INPUT_RANGE) {
        double values[RANGE_COUNT];
        if (!readRange(view,values)) return;
        for (int i=0;i<RANGE_COUNT;++i) CHANGE(numberKeys[i],uidNumber(values[i]));
        CHANGE("value.integer",uidBool(xuiCheckBoxGetChecked(view->checks[0])));
        CHANGE("behavior.textOverride",uidBool(0));
    } else if (view->part==XIDE_INPUT_TEXT) {
        int start=0,end=0;
        (void)xuiTextEditGetSelection(view->preview,&start,&end);
        CHANGE("data.text",uidString(xuiTextEditGetText(view->preview)));
        CHANGE("value.selectionStart",uidNumber(start));
        CHANGE("value.selectionEnd",uidNumber(end));
    } else if (view->part==XIDE_INPUT_SELECTION) {
        int start,end;
        result=xuiInputGetSelection(view->preview,&start,&end);
        if (!result && (start!=view->initialSelectionStart || end!=view->initialSelectionEnd)) {
            CHANGE("value.selectionStart",uidNumber(start));
            CHANGE("value.selectionEnd",uidNumber(end));
        }
    } else {
        xui_find_options_t options=findOptions(view);
        CHANGE("find.pattern",uidString(options.sPattern));
        CHANGE("find.replacement",uidString(options.sReplacement));
        CHANGE("find.startOffset",uidNumber(options.iStartOffset));
        CHANGE("find.rangeStart",uidNumber(options.iRangeStart));
        CHANGE("find.rangeEnd",uidNumber(options.iRangeEnd>0 ? options.iRangeEnd : 0));
        CHANGE("find.previewMode",uidNumber(xuiComboBoxGetSelected(view->choices[CHOICE_MODES])));
        CHANGE("behavior.findWindow",uidNumber(xuiComboBoxGetSelected(view->choices[CHOICE_WINDOW])));
        for (int i=0;i<FIND_FLAGS;++i) CHANGE(findFlags[i].key,uidBool((options.iFlags&findFlags[i].flag)!=0));
    }
#undef CHANGE
    if (!result && count) result=uidSetProperties(view->model,changes,count);
    uidFree(json);
    if (!result) closeView(view);
    else status(view,"无法保存输入控件属性。");
}

static void action(xui_widget widget,void *user)
{
    xide_form_input_view *view=user;
    if (widget==view->actions[CANCEL]) { closeView(view); return; }
    if (widget==view->actions[APPLY]) { apply(view); return; }
    if (widget==view->actions[OPEN_FIND]) { (void)refreshFind(view,1); return; }
    if (view->part==XIDE_INPUT_FIND) {
        if (widget==view->actions[FIND_PICK]) {
            setFindPicking(view,!view->findPicking);
            (void)refreshFind(view,0);
        } else for (int i=FIND_WHOLE;i<=FIND_TAIL;++i)
            if (widget==view->actions[i]) { selectFindScope(view,i); break; }
        return;
    }
    if (view->part==XIDE_INPUT_SELECTION) {
        (void)xuiSetFocusWidget(view->app->context,view->preview);
        if (widget==view->actions[SELECT_ALL]) (void)xuiInputSelectAll(view->preview);
        else (void)xuiInputSetSelection(view->preview,0,0);
        return;
    }
    int index=view->selected;
    if (widget==view->actions[REMOVE] && index>=0) {
        free(view->tags.items[index]);
        memmove(view->tags.items+index,view->tags.items+index+1,(size_t)(--view->tags.count-index)*sizeof(view->tags.items[0]));
        if (index>=view->tags.count) view->selected=view->tags.count-1;
    } else {
        if (!collectTag(view)) return;
        if (widget==view->actions[ADD] && view->tags.count<XUI_TAG_INPUT_TAG_CAPACITY) {
            char *label=_strdup("新标签");
            if (!label) { status(view,"无法添加标签。"); return; }
            view->selected=view->tags.count;
            view->tags.items[view->tags.count++]=label;
        } else if (index>=0) {
            int next=index+(widget==view->actions[UP] ? -1 : 1);
            if (next<0 || next>=view->tags.count) return;
            char *label=view->tags.items[index];
            view->tags.items[index]=view->tags.items[next];
            view->tags.items[next]=label;
            view->selected=next;
        }
    }
    showTags(view);
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int makeAction(xide_form_input_view *view,int index,const char *caption)
{
    xui_button_desc_t button={.iSize=sizeof(button),.pFont=view->app->uiFont,.sText=caption};
    TRY(xuiButtonCreate(view->app->context,&view->actions[index],&button));
    return xuiButtonSetClick(view->actions[index],action,view);
}

static int makeInput(xide_form_input_view *view,int index,const char *name,const char *placeholder)
{
    xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.iMaxLength=UID_MAX_TEXT,.sPlaceholder=placeholder};
    TRY(xuiInputCreate(view->app->context,&view->fields[index],&desc));
    TRY(xuiWidgetSetAccessibleName(view->fields[index],name));
    TRY(xuiInputSetChange(view->fields[index],changed,view));
    return xideDialogFormField(view->window,name,view->fields[index],NULL,NULL);
}

static int makeCheck(xide_form_input_view *view,int index,const char *name)
{
    xui_checkbox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=name,.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(view->app->context,&view->checks[index],&desc));
    return xuiCheckBoxSetChange(view->checks[index],checked,view);
}

static int makeChoice(xide_form_input_view *view,int index,const char *name,const char **labels,int count)
{
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    TRY(xuiComboBoxCreate(view->app->context,&view->choices[index],&desc));
    TRY(xuiComboBoxSetItems(view->choices[index],labels,count));
    TRY(xuiWidgetSetAccessibleName(view->choices[index],name));
    TRY(xuiComboBoxSetSelect(view->choices[index],choice,view));
    return xideDialogFormField(view->window,name,view->choices[index],NULL,NULL);
}

static int build(xide_form_input_view *view)
{
    const char *titles[]={"TagInput 初始标签","输入控件右键菜单","NumericInput 初始值与范围","TextEdit 多行内容",
                          "TextEdit 查找与替换","Input 初始选区"};
    const float heights[]={446,530,510,490,748,248}, previews[]={86,70,42,350,158,42};
    int part=view->part;
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    TRY(xideDialogCreate(view->app,&view->window,titles[part],650,heights[part],14));
    if (part==XIDE_INPUT_FIND) TRY(xideDialogSetModal(view->window,0));
    TRY(xideDialogSetCancel(view->window,cancelView,view));
    TRY(xideDialogFormBegin(view->window,580,heights[part]-60));
    TRY(xuiWidgetCreate(context,&view->host));
    TRY(xuiWidgetSetLayoutType(view->host,XUI_LAYOUT_OVERLAY));
    TRY(xuiWidgetSetEventHandler(view->host,XUI_EVENT_POINTER_DOWN,previewClick,view));
    TRY(xideDialogFormBlock(view->window,view->host,previews[part],1));
    if (part==XIDE_INPUT_TAGS) {
        xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
        TRY(xuiListViewCreate(context,&view->list,&list));
        TRY(xuiListViewSetSelect(view->list,selectTag,view));
        TRY(xuiWidgetSetAccessibleName(view->list,"标签顺序"));
        TRY(xideDialogFormBlock(view->window,view->list,108,1));
        const char *actions[]={"添加标签","删除标签","上移","下移"};
        for (int i=0;i<4;++i) TRY(makeAction(view,i,actions[i]));
        TRY(xideDialogFormRow(view->window,view->actions,4,30,0));
        TRY(makeInput(view,0,"标签文字",""));
    } else if (part==XIDE_INPUT_MENU) {
        for (int i=0;i<XUI_INPUT_MENU_COUNT;++i)
            TRY(makeInput(view,i,uidInputMenuLabels[i],"留空使用默认标题"));
    } else if (part==XIDE_INPUT_RANGE) {
        const char *names[]={"最小值","最大值","初始值","步长","小数位数"};
        for (int i=0;i<RANGE_COUNT;++i) TRY(makeInput(view,i,names[i],""));
        TRY(makeCheck(view,0,"仅输入整数"));
        TRY(xideDialogFormRow(view->window,view->checks,1,26,0));
    } else if (part==XIDE_INPUT_SELECTION) {
        TRY(makeAction(view,SELECT_ALL,"全选"));
        TRY(makeAction(view,CARET_START,"光标移到开头"));
        TRY(xideDialogFormRow(view->window,view->actions+SELECT_ALL,2,30,0));
    } else if (part==XIDE_INPUT_FIND) {
        TRY(makeAction(view,FIND_PICK,"选择查找位置…"));
        TRY(makeAction(view,FIND_WHOLE,"查找全文"));
        TRY(xideDialogFormRow(view->window,view->actions+FIND_PICK,2,30,0));
        TRY(makeAction(view,FIND_ORIGIN,"从此处查找"));
        TRY(makeAction(view,FIND_RANGE,"使用所选范围"));
        TRY(makeAction(view,FIND_TAIL,"从此处到文末"));
        TRY(xideDialogFormRow(view->window,view->actions+FIND_ORIGIN,3,30,0));
        TRY(makeInput(view,PATTERN,"查找内容",""));
        TRY(makeInput(view,REPLACEMENT,"替换文字",""));
        for (int i=0;i<FIND_FLAGS;++i) TRY(makeCheck(view,i,findFlags[i].label));
        TRY(xideDialogFormRow(view->window,view->checks,4,26,0));
        TRY(xideDialogFormRow(view->window,view->checks+4,FIND_FLAGS-4,26,0));
        const char *modes[]={"关闭","下一处","上一处","全部匹配"};
        const char *windows[]={"无","查找","替换"};
        TRY(makeChoice(view,CHOICE_MODES,"高亮方式",modes,4));
        TRY(makeChoice(view,CHOICE_WINDOW,"窗口类型",windows,3));
        TRY(makeAction(view,OPEN_FIND,"预览原生窗口"));
        TRY(xideDialogFormRow(view->window,view->actions+OPEN_FIND,1,30,0));
    }
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    TRY(makeAction(view,CANCEL,"取消"));
    TRY(makeAction(view,APPLY,"应用"));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormInputViewOpen(xide_form_input_view **owner,xide_app *app,uid_document *model,uid_id id,int kind,int part,xui_widget focus,int tagIndex)
{
    xide_form_input_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->part=part;
        if (build(view)!=XUI_OK) { xideFormInputViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormInputViewIsOpen(view)) return UID_BUSY;
    if (view->preview) (void)xuiWidgetDestroy(view->preview);
    view->preview=NULL;
    uidTagItemsClear(&view->tags);
    view->model=model;
    view->id=id;
    view->kind=kind;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    int result=kind==UID_INPUT_COMBO ? uidComboCreate(app->context,app->uiFont,&view->preview) :
        uidInputCreate(app->context,app->uiFont,kind,&view->preview);
    if (!result && kind==UID_INPUT_SINGLE) result=xuiInputSetText(view->preview,text(view,"text"));
    if (!result && kind==UID_INPUT_COMBO) {
        result=uidComboStyle(view->preview,model,id,1,0);
        if (!result) result=uidComboApply(view->preview,model,id);
        if (!result) result=xuiComboBoxSetMode(view->preview,XUI_COMBOBOX_MODE_EDIT);
    } else if (!result) result=uidInputStyle(view->preview,model,id,kind,1,1);
    if (!result) result=xuiWidgetSetSizeMode(view->preview,XUI_SIZE_FILL,XUI_SIZE_FILL);
    if (!result) result=xuiWidgetAddChild(view->host,view->preview);
    if (result) return result;
    view->syncing=1;
    const char *name=part==XIDE_INPUT_SELECTION ? "初始文字选区" :
        kind==UID_INPUT_TAGS ? "TagInput 预览" : kind==UID_INPUT_NUMBER ? "NumericInput 预览" :
        kind==UID_INPUT_COMBO ? "ComboBox 预览" : kind==UID_INPUT_SINGLE ? "Input 预览" : "TextEdit 预览";
    (void)xuiWidgetSetAccessibleName(view->preview,name);
    status(view,"");
    if (part==XIDE_INPUT_TAGS) {
        (void)xuiWidgetSetHitTestVisible(view->preview,0);
        result=uidTagItemsGet(model,id,&view->tags);
        if (!result) {
            view->selected=tagIndex>=0 && tagIndex<view->tags.count ? tagIndex : view->tags.count ? 0 : -1;
            showTags(view);
        }
    } else if (part==XIDE_INPUT_MENU) {
        uid_input_titles titles;
        result=uidInputTitlesGet(model,id,&titles);
        uidFree(view->initialMenuTitles);
        view->initialMenuTitles=NULL;
        if (!result) result=uidInputTitlesWrite(&titles,&view->initialMenuTitles);
        if (!result) {
            for (int i=0;i<XUI_INPUT_MENU_COUNT;++i)
                (void)xuiInputSetText(view->fields[i],titles.text[i] ? titles.text[i] : "");
            status(view,"可在上方控件中试用右键菜单。");
        }
        uidInputTitlesClear(&titles);
    } else if (part==XIDE_INPUT_RANGE) {
        const double defaults[]={0,100,25,1,2};
        for (int i=0;i<RANGE_COUNT;++i) putNumber(view->fields[i],number(view,numberKeys[i],defaults[i]));
        (void)xuiCheckBoxSetChecked(view->checks[0],number(view,"value.integer",0)!=0);
        (void)xuiNumericInputSetReadonly(view->preview,0);
        (void)xuiNumericInputSetSpinnerVisible(view->preview,1);
        (void)xuiNumericInputSetChange(view->preview,sampleNumber,view);
    } else if (part==XIDE_INPUT_TEXT) {
        (void)xuiTextEditSetReadonly(view->preview,0);
        (void)xuiTextEditSetMaxLength(view->preview,UID_MAX_TEXT);
        (void)xuiTextEditSetText(view->preview,text(view,"data.text"));
        (void)xuiTextEditSetSelection(view->preview,(int)number(view,"value.selectionStart",0),(int)number(view,"value.selectionEnd",0));
    } else if (part==XIDE_INPUT_SELECTION) {
        result=xuiInputSetReadonly(view->preview,1);
        if (!result) result=xuiInputGetSelection(view->preview,&view->initialSelectionStart,&view->initialSelectionEnd);
        status(view,"拖动选择文字，或单击设置光标位置。");
    } else {
        (void)xuiTextEditSetReadonly(view->preview,1);
        (void)xuiInputSetText(view->fields[PATTERN],text(view,"find.pattern"));
        (void)xuiInputSetText(view->fields[REPLACEMENT],text(view,"find.replacement"));
        view->findStart=(int)number(view,"find.startOffset",0);
        view->findRangeStart=(int)number(view,"find.rangeStart",0);
        view->findRangeEnd=(int)number(view,"find.rangeEnd",0);
        setFindPicking(view,0);
        for (int i=0;i<FIND_FLAGS;++i)
            (void)xuiCheckBoxSetChecked(view->checks[i],number(view,findFlags[i].key,findFlags[i].initial)!=0);
        (void)xuiComboBoxSetSelected(view->choices[CHOICE_MODES],(int)number(view,"find.previewMode",0));
        (void)xuiComboBoxSetSelected(view->choices[CHOICE_WINDOW],(int)number(view,"behavior.findWindow",0));
    }
    view->syncing=0;
    if (result) return result;
    (void)xideDialogSetFocusRestore(view->window,focus);
    result=xideDialogSetOpen(view->window,1);
    if (!result && part==XIDE_INPUT_SELECTION) (void)xuiSetFocusWidget(app->context,view->preview);
    if (!result && part==XIDE_INPUT_RANGE) (void)refreshRange(view);
    if (!result && part==XIDE_INPUT_FIND) {
        (void)refreshFind(view,0);
        if (xuiComboBoxGetSelected(view->choices[CHOICE_WINDOW])>0) (void)refreshFind(view,1);
    }
    return result;
}

int xideFormInputViewIsOpen(const xide_form_input_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormInputViewAfterLayout(xide_form_input_view *view)
{
    if (!xideFormInputViewIsOpen(view) || !view->revealTag) return;
    (void)xuiListViewEnsureVisible(view->list,view->revealTag-1);
    view->revealTag=0;
}

void xideFormInputViewDestroy(xide_form_input_view *view)
{
    if (!view) return;
    if (view->preview && !xuiWidgetGetParent(view->preview)) (void)xuiWidgetDestroy(view->preview);
    const xui_widget base[]={view->host,view->list,view->status};
    for (size_t i=0;i<sizeof(base)/sizeof(*base);++i)
        if (base[i] && !xuiWidgetGetParent(base[i])) (void)xuiWidgetDestroy(base[i]);
    for (int i=0;i<XUI_INPUT_MENU_COUNT;++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0;i<FIND_FLAGS;++i)
        if (view->checks[i] && !xuiWidgetGetParent(view->checks[i])) (void)xuiWidgetDestroy(view->checks[i]);
    for (int i=0;i<CHOICES;++i)
        if (view->choices[i] && !xuiWidgetGetParent(view->choices[i])) (void)xuiWidgetDestroy(view->choices[i]);
    for (int i=0;i<ACTIONS;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidTagItemsClear(&view->tags);
    uidFree(view->initialMenuTitles);
    free(view);
}
