#include "ui/form_date_picker_view.h"
#include "designer/uid/uid_picker.h"
#include "designer/uid/uid_table_edit_xui.h"
#include "ui/dialog.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { VALUE, MINIMUM, MAXIMUM, DATE_FIELD_COUNT };
enum { CANCEL, APPLY, ACTION_COUNT };
static const int64_t spanUnits[]={XRT_TIME_SECOND,XRT_TIME_MINUTE,XRT_TIME_HOUR,XRT_TIME_DAY};
static const char *spanLabels[]={"秒","分钟","小时","天"};

struct xide_form_date_picker_view {
    uid_document *model;
    uid_id node;
    uint64_t modelId, revision;
    int mode;
    xui_widget window, date[DATE_FIELD_COUNT], use[DATE_FIELD_COUNT], amount, unit, status, actions[ACTION_COUNT];
};

static int singleMode(int mode)
{
    if (mode==XUI_DATE_PICKER_MODE_DATE_RANGE) return XUI_DATE_PICKER_MODE_DATE;
    if (mode==XUI_DATE_PICKER_MODE_TIME_RANGE) return XUI_DATE_PICKER_MODE_TIME;
    if (mode==XUI_DATE_PICKER_MODE_DATETIME_RANGE) return XUI_DATE_PICKER_MODE_DATETIME;
    return mode;
}

static void closeView(xide_form_date_picker_view *view)
{
    for (int i=0;i<DATE_FIELD_COUNT;++i) (void)xuiDatePickerClose(view->date[i]);
    (void)xideDialogSetOpen(view->window,0);
}

static void cancelView(xui_widget widget,void *user)
{
    (void)widget;
    closeView(user);
}

static void setFieldEnabled(xui_widget widget,int checked,void *user)
{
    xide_form_date_picker_view *view=user;
    for (int i=0;i<DATE_FIELD_COUNT;++i) {
        if (widget!=view->use[i]) continue;
        (void)xuiWidgetSetEnabled(view->date[i],checked);
        if (!checked) (void)xuiDatePickerClose(view->date[i]);
        break;
    }
}

static void apply(xide_form_date_picker_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        (void)xuiLabelSetText(view->status,"窗体已更新，请重新打开日期编辑器。");
        return;
    }
    const char *number=xuiInputGetText(view->amount);
    char *end;
    double magnitude=strtod(number,&end);
    int unit=xuiComboBoxGetSelected(view->unit);
    if (number==end || *end || unit<0 || unit>3 || !isfinite(magnitude) ||
        magnitude<0 || magnitude>315537897599999.0/spanUnits[unit]) {
        (void)xuiLabelSetText(view->status,"请输入有效的默认跨度。");
        return;
    }

    int hasValue=xuiCheckBoxGetChecked(view->use[VALUE]);
    int hasMin=xuiCheckBoxGetChecked(view->use[MINIMUM]),hasMax=xuiCheckBoxGetChecked(view->use[MAXIMUM]);
    xtime low=xuiDatePickerGetValue(view->date[MINIMUM]), high=xuiDatePickerGetValue(view->date[MAXIMUM]);
    xtime start=0, finish=0;
    int range=uidDatePickerIsRange(view->mode);
    if (range) {
        if (xuiDatePickerGetRangeValue(view->date[VALUE],&start,&finish)!=XUI_OK && hasValue) {
            (void)xuiLabelSetText(view->status,"请先选择开始和结束时间。");
            return;
        }
    } else start=finish=xuiDatePickerGetValue(view->date[VALUE]);
    if ((hasMin && hasMax && low>high) ||
        (hasValue && ((hasMin && start<low) || (hasMax && finish>high)))) {
        (void)xuiLabelSetText(view->status,"请检查上下限和初始值是否一致。");
        return;
    }
    char minimum[48],maximum[48],first[48],last[48],span[40];
    uidTableEditorFormatDate(low,view->mode,minimum,sizeof(minimum));
    uidTableEditorFormatDate(high,view->mode,maximum,sizeof(maximum));
    uidTableEditorFormatDate(start,view->mode,first,sizeof(first));
    uidTableEditorFormatDate(finish,view->mode,last,sizeof(last));
    int64_t duration=llround(magnitude*spanUnits[unit]);
    snprintf(span,sizeof(span),"%.3fs",duration/(double)XRT_TIME_SECOND);
    uid_date_picker_state initial;
    uidDatePickerReadState(view->model,view->node,&initial);
    uid_change changes[8];
    int count=0;
    if (hasValue!=initial.hasValue)
        changes[count++]=(uid_change){view->node,"value.hasValue",uidBool(hasValue)};
    if (hasMin!=initial.hasMin)
        changes[count++]=(uid_change){view->node,"limits.hasMin",uidBool(hasMin)};
    if (hasMax!=initial.hasMax)
        changes[count++]=(uid_change){view->node,"limits.hasMax",uidBool(hasMax)};
    if (low!=initial.minimum || (hasMin && !initial.hasMin))
        changes[count++]=(uid_change){view->node,"limits.min",uidString(minimum)};
    if (high!=initial.maximum || (hasMax && !initial.hasMax))
        changes[count++]=(uid_change){view->node,"limits.max",uidString(maximum)};
    if (duration!=initial.span)
        changes[count++]=(uid_change){view->node,"value.defaultRangeSpan",uidString(span)};
    if (hasValue && (!initial.hasValue || start!=(range ? initial.start : initial.value)))
        changes[count++]=(uid_change){view->node,range ? "value.rangeStart" : "value.value",uidString(first)};
    if (hasValue && range && (!initial.hasValue || finish!=initial.end))
        changes[count++]=(uid_change){view->node,"value.rangeEnd",uidString(last)};
    int result=count ? uidSetProperties(view->model,changes,count) : UID_OK;
    if (result) (void)xuiLabelSetText(view->status,"无法保存日期设置。");
    else closeView(view);
}

static void action(xui_widget widget,void *user)
{
    xide_form_date_picker_view *view=user;
    if (widget==view->actions[APPLY]) apply(view);
    else closeView(view);
}

#define TRY(call) do { int result_=(call); if (result_) return result_; } while (0)
static int build(xide_form_date_picker_view *view,xide_app *app)
{
    TRY(xideDialogCreate(app,&view->window,"编辑 DatePicker 初始值与限制",650,420,14));
    TRY(xideDialogSetCancel(view->window,cancelView,view));
    TRY(xideDialogFormBegin(view->window,570,350));
    const char *const names[]={"初始选择","最小可选值","最大可选值"};
    for (int i=0;i<DATE_FIELD_COUNT;++i) {
        xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=app->uiFont,.sText=names[i],.bUseBuiltinAtlas=1};
        TRY(xuiCheckBoxCreate(app->context,&view->use[i],&check));
        TRY(xuiCheckBoxSetChange(view->use[i],setFieldEnabled,view));
        TRY(uidDatePickerCreate(app->context,app->uiFont,&view->date[i]));
        TRY(xuiWidgetSetAccessibleName(view->date[i],names[i]));
        TRY(xideDialogFormField(view->window,names[i],view->date[i],view->use[i],NULL));
    }
    xui_input_desc_t input={.iSize=sizeof(input),.pFont=app->uiFont,.iMaxLength=32};
    TRY(xuiInputCreate(app->context,&view->amount,&input));
    TRY(xuiWidgetSetAccessibleName(view->amount,"跨度数值"));
    TRY(xideDialogFormField(view->window,"默认跨度",view->amount,NULL,NULL));
    xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=app->uiFont};
    TRY(xuiComboBoxCreate(app->context,&view->unit,&combo));
    TRY(xuiComboBoxSetItems(view->unit,spanLabels,4));
    TRY(xuiWidgetSetAccessibleName(view->unit,"跨度单位"));
    TRY(xideDialogFormField(view->window,"跨度单位",view->unit,NULL,NULL));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont};
    TRY(xuiLabelCreate(app->context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,24,0));
    const char *const captions[]={"取消","应用"};
    for (int i=0;i<ACTION_COUNT;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=app->uiFont,.sText=captions[i]};
        TRY(xuiButtonCreate(app->context,&view->actions[i],&button));
        TRY(xuiButtonSetClick(view->actions[i],action,view));
    }
    TRY(xideDialogFormActions(view->window,view->actions,2));
    return xideDialogFormEnd(view->window);
}

static int seed(xide_form_date_picker_view *view,const uid_document *document,uid_id id)
{
    uid_date_picker_state state;
    uidDatePickerReadState(document,id,&state);
    view->mode=state.mode;
    for (int i=0;i<DATE_FIELD_COUNT;++i) {
        xui_widget widget=view->date[i];
        (void)xuiWidgetSetEnabled(widget,1);
        TRY(xuiDatePickerClearLimits(widget));
        TRY(xuiDatePickerSetMode(widget,i==VALUE ? state.mode : singleMode(state.mode)));
        TRY(xuiDatePickerSetNullable(widget,0));
        TRY(xuiDatePickerSetShowSecond(widget,1));
        static const char *const formats[]={"yyyy-mm-dd","hh:nn:ss","yyyy-mm-dd hh:nn:ss"};
        TRY(xuiDatePickerSetFormat(widget,formats[singleMode(state.mode)]));
    }
    if (uidDatePickerIsRange(state.mode)) TRY(xuiDatePickerSetRangeValue(view->date[VALUE],state.start,state.end));
    else TRY(xuiDatePickerSetValue(view->date[VALUE],state.value));
    TRY(xuiDatePickerSetValue(view->date[MINIMUM],state.minimum));
    TRY(xuiDatePickerSetValue(view->date[MAXIMUM],state.maximum));
    const int enabled[]={state.hasValue,state.hasMin,state.hasMax};
    for (int i=0;i<DATE_FIELD_COUNT;++i) {
        TRY(xuiCheckBoxSetChecked(view->use[i],enabled[i]));
        TRY(xuiWidgetSetEnabled(view->date[i],enabled[i]));
    }
    int unit=3;
    while (unit>0 && (!state.span || state.span%spanUnits[unit])) --unit;
    char amount[36];
    snprintf(amount,sizeof(amount),"%.3f",(double)state.span/spanUnits[unit]);
    TRY(xuiInputSetText(view->amount,amount));
    TRY(xuiComboBoxSetSelected(view->unit,unit));
    return xuiLabelSetText(view->status,"使用日历或时间选择器设置初始值与可选范围。");
}
#undef TRY

int xideFormDatePickerViewOpen(xide_form_date_picker_view **owner,xide_app *app,uid_document *document,uid_id id,xui_widget focus)
{
    xide_form_date_picker_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        if (build(view,app)!=XUI_OK) { xideFormDatePickerViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormDatePickerViewIsOpen(view)) return UID_BUSY;
    int result=seed(view,document,id);
    if (result) return result;
    view->model=document;
    view->node=id;
    view->modelId=uidDocumentId(document);
    view->revision=uidDocumentRevision(document);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1);
}

int xideFormDatePickerViewIsOpen(const xide_form_date_picker_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormDatePickerViewDestroy(xide_form_date_picker_view *view)
{
    if (!view) return;
    const xui_widget widgets[]={view->amount,view->unit,view->status,view->actions[CANCEL],view->actions[APPLY]};
    for (size_t i=0;i<sizeof(widgets)/sizeof(*widgets);++i)
        if (widgets[i] && !xuiWidgetGetParent(widgets[i])) (void)xuiWidgetDestroy(widgets[i]);
    for (int i=0;i<DATE_FIELD_COUNT;++i) {
        if (view->date[i] && !xuiWidgetGetParent(view->date[i])) (void)xuiWidgetDestroy(view->date[i]);
        if (view->use[i] && !xuiWidgetGetParent(view->use[i])) (void)xuiWidgetDestroy(view->use[i]);
    }
    xideDialogDestroy(view->window);
    free(view);
}
