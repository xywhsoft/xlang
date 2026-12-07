#include "ui/form_chart_view.h"
#include "ui/dialog.h"
#include "designer/uid/uid_chart.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, PLACE, CANCEL, APPLY, ACTIONS };
enum { NAME, X, Y, VALUE, SYMBOL_SIZE, RADIUS_MIN, RADIUS_MAX, DASH_FIRST, FIELDS=DASH_FIRST+UID_CHART_DASH_LIMIT };
enum { VISIBLE, FILL, SMOOTH, FLAGS };
enum { COLOR_MAIN, COLOR_FILL, COLOR_MIN, COLOR_MAX, COLORS };

struct xide_form_chart_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t modelId, revision;
    uid_chart_data data;
    char *initialPoints,*initialSeries;
    int mode, pointMode, seriesIndex, selected, syncing, placing;
    double firstX, firstY;
    int rowCount, pointRows[UID_CHART_POINT_LIMIT];
    xui_widget window, plot, list, seriesChoice, type, symbol, status;
    xui_widget inputs[FIELDS], flags[FLAGS], colors[COLORS], overrides[COLORS], buttons[ACTIONS];
};

static uid_chart_series *selectedSeries(xide_form_chart_view *view)
{
    int index=view->pointMode ? view->seriesIndex : view->selected;
    return index>=0 && index<view->data.series_count ? &view->data.series[index] : NULL;
}

static uid_chart_point *selectedPoint(xide_form_chart_view *view)
{
    return view->pointMode && view->selected>=0 && view->selected<view->rowCount ?
        &view->data.points[view->pointRows[view->selected]] : NULL;
}

static void status(xide_form_chart_view *view, const char *text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static void paint(xide_form_chart_view *view)
{
    int result=uidChartPopulate(view->plot,view->model,view->node,&view->data,1,0);
    status(view,result ? "无法预览图表。" : view->placing ? "单击绘图区，设置所选数据点的坐标。" : "");
}

static int inputNumber(xui_widget input, double minimum, double maximum, double fallback, double *value)
{
    const char *text=xuiInputGetText(input);
    if (!text || !*text) { *value=fallback; return 1; }
    char *end;
    double parsed=strtod(text,&end);
    if (end==text || *end || !isfinite(parsed) || parsed<minimum || parsed>maximum) return 0;
    *value=parsed;
    return 1;
}

static int inputText(xui_widget field, char **owner)
{
    const char *text=xuiInputGetText(field);
    if (!text || strlen(text)>UID_MAX_TEXT) return 0;
    if (!strcmp(*owner ? *owner : "",text)) return 1;
    char *copy=*text ? _strdup(text) : NULL;
    if (*text && !copy) return 0;
    free(*owner);
    *owner=copy;
    return 1;
}

static int collectPoint(xide_form_chart_view *view, uid_chart_point *point)
{
    uid_chart_point next=*point;
    if (!inputNumber(view->inputs[X],-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT,0,&next.x) ||
        !inputNumber(view->inputs[Y],-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT,0,&next.y) ||
        !inputNumber(view->inputs[VALUE],-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT,next.y,&next.value))
        return 0;
    next.has_value=*xuiInputGetText(view->inputs[VALUE])!=0;
    next.has_color=xuiCheckBoxGetChecked(view->overrides[COLOR_MAIN]);
    next.color=xuiColorPickerGetColor(view->colors[COLOR_MAIN]);
    if (!inputText(view->inputs[NAME],&next.label)) return 0;
    *point=next;
    return 1;
}

static int collectSeries(xide_form_chart_view *view, uid_chart_series *series)
{
    uid_chart_series next=*series;
    next.type=xuiComboBoxGetSelected(view->type);
    next.symbol=xuiComboBoxGetSelected(view->symbol);
    next.visible=xuiCheckBoxGetChecked(view->flags[VISIBLE]);
    next.fill=xuiCheckBoxGetChecked(view->flags[FILL]);
    next.smooth=xuiCheckBoxGetChecked(view->flags[SMOOTH]);
    if (!inputNumber(view->inputs[SYMBOL_SIZE],0,1e6,5,&next.symbol_size) ||
        !inputNumber(view->inputs[RADIUS_MIN],0,1e6,0,&next.radius_min) ||
        !inputNumber(view->inputs[RADIUS_MAX],0,1e6,0,&next.radius_max)) return 0;
    int *enabled[]={&next.has_color,&next.has_fill_color,&next.has_value_min_color,&next.has_value_max_color};
    uint32_t *color[]={&next.color,&next.fill_color,&next.value_min_color,&next.value_max_color};
    for (int i=0;i<COLORS;++i) {
        *enabled[i]=xuiCheckBoxGetChecked(view->overrides[i]);
        *color[i]=xuiColorPickerGetColor(view->colors[i]);
    }
    next.dash_count=0;
    for (int i=0;i<UID_CHART_DASH_LIMIT;++i) {
        xui_widget field=view->inputs[DASH_FIRST+i];
        const char *text=xuiInputGetText(field);
        if (!text || !*text) continue;
        if (!inputNumber(field,1e-6,1e6,0,&next.dash[next.dash_count])) return 0;
        ++next.dash_count;
    }
    if (!inputText(view->inputs[NAME],&next.name)) return 0;
    *series=next;
    return 1;
}

static int collect(xide_form_chart_view *view)
{
    uid_chart_series *series=selectedSeries(view);
    uid_chart_point *point=selectedPoint(view);
    int valid=view->pointMode ? !point || collectPoint(view,point) : !series || collectSeries(view,series);
    if (!valid) status(view,"请检查数值、名称或虚线段长度。");
    return valid;
}

static void setNumber(xui_widget field, double value, int present)
{
    char text[48]="";
    if (present) snprintf(text,sizeof(text),"%.17g",value);
    (void)xuiInputSetText(field,text);
}

static int rangeValues(xide_form_chart_view *view, double bounds[4])
{
    for (int i=0;i<4;++i)
        if (!inputNumber(view->inputs[i],-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT,NAN,&bounds[i]) ||
            !isfinite(bounds[i])) return 0;
    return 1;
}

static void rangeChanged(xui_widget widget, const char *text, void *user)
{
    (void)widget;
    (void)text;
    xide_form_chart_view *view=user;
    if (view->syncing) return;
    int brush=view->mode==XIDE_CHART_BRUSH, enabled=xuiCheckBoxGetChecked(view->flags[0]);
    double bounds[4];
    int valid=rangeValues(view,bounds);
    if (valid && enabled) valid=uidChartRangeValid(brush,bounds);
    (void)xuiWidgetSetEnabled(view->buttons[APPLY],valid);
    if (!valid) {
        status(view,brush ? "请填写有效坐标，选区在两条轴上都必须有宽度。" : "请填写有效坐标，两条轴的最小值必须小于最大值。");
        return;
    }
    if (brush) {
        if (enabled) (void)xuiChartSetBrushRange(view->plot,bounds[0],bounds[1],bounds[2],bounds[3]);
        else (void)xuiChartClearBrushRange(view->plot);
    } else {
        if (enabled) (void)xuiChartSetViewRange(view->plot,bounds[0],bounds[1],bounds[2],bounds[3]);
        else (void)xuiChartResetViewRange(view->plot);
    }
    status(view,view->placing==2 ? "单击绘图区中的另一个对角。" :
                view->placing ? "单击绘图区中的第一个对角。" : "");
}

static void rangeToggle(xui_widget widget, int state, void *user)
{
    (void)state;
    rangeChanged(widget,NULL,user);
}

static int positionRange(xui_widget widget, const xui_event_t *event, void *user)
{
    xide_form_chart_view *view=user;
    if (!view->placing || event->iPhase!=XUI_EVENT_PHASE_TARGET || event->iButton!=XUI_POINTER_BUTTON_LEFT)
        return XUI_OK;
    xui_rect_t world=xuiWidgetGetWorldRect(widget), plot=xuiChartGetPlotRect(widget);
    float px=event->fX-world.fX, py=event->fY-world.fY;
    double x,y;
    if (px<plot.fX || py<plot.fY || px>plot.fX+plot.fW || py>plot.fY+plot.fH ||
        xuiChartPixelToData(widget,px,py,&x,&y)!=XUI_OK ||
        fabs(x)>UID_CHART_COORD_LIMIT || fabs(y)>UID_CHART_COORD_LIMIT) return XUI_EVENT_DISPATCH_STOP;
    if (view->placing==1) {
        view->firstX=x;
        view->firstY=y;
        view->placing=2;
        status(view,"单击绘图区中的另一个对角。");
    } else {
        double bounds[]={fmin(x,view->firstX),fmax(x,view->firstX),fmin(y,view->firstY),fmax(y,view->firstY)};
        if (!uidChartRangeValid(0,bounds)) return XUI_EVENT_DISPATCH_STOP;
        view->placing=0;
        view->syncing=1;
        (void)xuiCheckBoxSetChecked(view->flags[0],1);
        for (int i=0;i<4;++i) setNumber(view->inputs[i],bounds[i],1);
        view->syncing=0;
        rangeChanged(NULL,NULL,view);
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static void rangeAction(xui_widget widget, void *user)
{
    xide_form_chart_view *view=user;
    if (widget==view->buttons[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    if (widget==view->buttons[PLACE]) {
        view->placing=!view->placing;
        status(view,view->placing ? "单击绘图区中的第一个对角。" : "");
        return;
    }
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开图表表单。");
        return;
    }
    double bounds[4];
    if (!rangeValues(view,bounds)) return;
    int result=uidChartSetViewport(view->model,view->node,view->mode==XIDE_CHART_BRUSH,
                                  xuiCheckBoxGetChecked(view->flags[0]),bounds);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用图表范围。");
}

static void setColor(xide_form_chart_view *view, int index, int present, uint32_t value)
{
    (void)xuiCheckBoxSetChecked(view->overrides[index],present);
    (void)xuiWidgetSetEnabled(view->colors[index],present);
    (void)xuiColorPickerSetColor(view->colors[index],value);
}

static void showSeriesFields(xide_form_chart_view *view, uid_chart_series *series)
{
    uid_chart_style style=uidChartStyle(view->model,view->node);
    int type=series ? (series->type ? series->type : style.seriesType) : 0;
    int line=type==XUI_CHART_SERIES_LINE, scatter=type==XUI_CHART_SERIES_SCATTER;
    (void)xuiWidgetSetVisible(view->type,series!=NULL);
    (void)xuiWidgetSetVisible(view->symbol,line || scatter);
    (void)xuiWidgetSetVisible(view->inputs[SYMBOL_SIZE],line || scatter);
    (void)xuiWidgetSetVisible(view->inputs[RADIUS_MIN],scatter);
    (void)xuiWidgetSetVisible(view->inputs[RADIUS_MAX],scatter);
    (void)xuiWidgetSetVisible(view->flags[VISIBLE],series!=NULL);
    (void)xuiWidgetSetVisible(view->flags[FILL],line);
    (void)xuiWidgetSetVisible(view->flags[SMOOTH],line);
    for (int i=0;i<UID_CHART_DASH_LIMIT;++i) (void)xuiWidgetSetVisible(view->inputs[DASH_FIRST+i],line);
    for (int i=0;i<COLORS;++i) {
        int visible=i==COLOR_MAIN ? series!=NULL : i==COLOR_FILL ? line : scatter;
        (void)xuiWidgetSetVisible(view->colors[i],visible);
        (void)xuiWidgetSetVisible(view->overrides[i],visible);
    }
    if (!series) return;
    uint32_t color=uidChartSeriesColor(&style,series);
    (void)xuiInputSetText(view->inputs[NAME],series->name ? series->name : "");
    (void)xuiComboBoxSetSelected(view->type,series->type);
    (void)xuiComboBoxSetSelected(view->symbol,series->symbol);
    (void)xuiCheckBoxSetChecked(view->flags[VISIBLE],series->visible);
    (void)xuiCheckBoxSetChecked(view->flags[FILL],series->fill);
    (void)xuiCheckBoxSetChecked(view->flags[SMOOTH],series->smooth);
    setNumber(view->inputs[SYMBOL_SIZE],series->symbol_size,1);
    setNumber(view->inputs[RADIUS_MIN],series->radius_min,series->radius_min>0);
    setNumber(view->inputs[RADIUS_MAX],series->radius_max,series->radius_max>0);
    setColor(view,COLOR_MAIN,series->has_color,color);
    setColor(view,COLOR_FILL,series->has_fill_color,series->has_fill_color ? series->fill_color : color);
    setColor(view,COLOR_MIN,series->has_value_min_color,series->has_value_min_color ? series->value_min_color : color);
    setColor(view,COLOR_MAX,series->has_value_max_color,series->has_value_max_color ? series->value_max_color : color);
    for (int i=0;i<UID_CHART_DASH_LIMIT;++i)
        setNumber(view->inputs[DASH_FIRST+i],series->dash[i],i<series->dash_count);
}

static void showPointFields(xide_form_chart_view *view, uid_chart_series *series, uid_chart_point *point)
{
    (void)xuiWidgetSetVisible(view->colors[COLOR_MAIN],point!=NULL);
    (void)xuiWidgetSetVisible(view->overrides[COLOR_MAIN],point!=NULL);
    for (int i=X;i<=VALUE;++i) (void)xuiWidgetSetVisible(view->inputs[i],point!=NULL);
    uid_chart_style style=uidChartStyle(view->model,view->node);
    int type=series ? (series->type ? series->type : style.seriesType) : 0;
    int numeric=style.xAxis==XUI_CHART_AXIS_VALUE || style.yAxis==XUI_CHART_AXIS_VALUE;
    int horizontal=type==XUI_CHART_SERIES_BAR && style.barDirection==XUI_CHART_BAR_HORIZONTAL;
    (void)xuiWidgetSetEnabled(view->buttons[PLACE],point && type!=XUI_CHART_SERIES_PIE && (numeric || horizontal));
    if (!point) return;
    (void)xuiInputSetText(view->inputs[NAME],point->label ? point->label : "");
    setNumber(view->inputs[X],point->x,1);
    setNumber(view->inputs[Y],point->y,1);
    setNumber(view->inputs[VALUE],point->value,point->has_value);
    setColor(view,COLOR_MAIN,point->has_color,point->has_color ? point->color : uidChartSeriesColor(&style,series));
}

static void showSelection(xide_form_chart_view *view)
{
    uid_chart_series *series=selectedSeries(view);
    uid_chart_point *point=selectedPoint(view);
    view->syncing=1;
    (void)xuiWidgetSetVisible(view->inputs[NAME],view->pointMode ? point!=NULL : series!=NULL);
    if (view->pointMode) showPointFields(view,series,point);
    else showSeriesFields(view,series);
    int count=view->pointMode ? view->rowCount : view->data.series_count;
    int canAdd=view->pointMode ? series && view->data.point_count<UID_CHART_POINT_LIMIT :
        view->data.series_count<UID_CHART_SERIES_LIMIT;
    (void)xuiWidgetSetEnabled(view->buttons[ADD],canAdd);
    (void)xuiWidgetSetEnabled(view->buttons[REMOVE],view->selected>=0);
    (void)xuiWidgetSetEnabled(view->buttons[UP],view->selected>0);
    (void)xuiWidgetSetEnabled(view->buttons[DOWN],view->selected>=0 && view->selected+1<count);
    view->syncing=0;
    xideDialogLayoutAll(view->app);
}

static int labelBytes(const char *text, int maximum)
{
    int length=(int)strlen(text);
    if (length<=maximum) return length;
    while (maximum>0 && ((unsigned char)text[maximum]&0xc0)==0x80) --maximum;
    return maximum;
}

static void refreshRows(xide_form_chart_view *view, int desired)
{
    char titles[UID_CHART_POINT_LIMIT][64];
    const char *labels[UID_CHART_POINT_LIMIT];
    int rows=0;
    if (view->pointMode) {
        uid_chart_series *series=selectedSeries(view);
        for (int i=0;series && i<view->data.point_count;++i) {
            const uid_chart_point *point=&view->data.points[i];
            if (point->series!=series->id) continue;
            view->pointRows[rows]=i;
            const char *label=point->label ? point->label : "";
            snprintf(titles[rows],sizeof(titles[rows]),"%d  %.*s  %.5g  /  %.5g",rows+1,labelBytes(label,22),label,point->x,point->y);
            labels[rows]=titles[rows];
            ++rows;
        }
    } else {
        for (;rows<view->data.series_count;++rows) {
            const uid_chart_series *series=&view->data.series[rows];
            const char *name=series->name ? series->name : "";
            snprintf(titles[rows],sizeof(titles[rows]),"%d  %.*s",rows+1,labelBytes(name,42),name);
            labels[rows]=titles[rows];
        }
    }
    view->rowCount=rows;
    view->selected=!rows ? -1 : desired<0 ? 0 : desired<rows ? desired : rows-1;
    view->placing=0;
    view->syncing=1;
    (void)xuiListViewSetItems(view->list,labels,rows);
    (void)xuiListViewSetSelected(view->list,view->selected);
    view->syncing=0;
    showSelection(view);
    paint(view);
}

static void listSelection(xui_widget widget, int index, void *user)
{
    (void)widget;
    xide_form_chart_view *view=user;
    if (view->syncing || index<0 || index>=view->rowCount || index==view->selected) return;
    if (!collect(view)) {
        view->syncing=1;
        (void)xuiListViewSetSelected(view->list,view->selected);
        view->syncing=0;
        return;
    }
    refreshRows(view,index);
}

static void edit(xui_widget widget, const char *text, void *user)
{
    (void)widget;
    (void)text;
    xide_form_chart_view *view=user;
    if (!view->syncing && collect(view)) paint(view);
}

static void choose(xui_widget widget, int index, int value, void *user)
{
    (void)value;
    xide_form_chart_view *view=user;
    if (view->syncing) return;
    if (!collect(view)) {
        if (widget==view->seriesChoice) {
            view->syncing=1;
            (void)xuiComboBoxSetSelected(widget,view->seriesIndex);
            view->syncing=0;
        }
        return;
    }
    if (widget==view->seriesChoice && index>=0 && index<view->data.series_count) {
        view->seriesIndex=index;
        refreshRows(view,0);
    } else if (widget==view->type) {
        showSelection(view);
        paint(view);
    } else paint(view);
}

static void editCheck(xui_widget widget, int state, void *user)
{
    xide_form_chart_view *view=user;
    for (int i=0;i<COLORS;++i)
        if (view->overrides[i]==widget) (void)xuiWidgetSetEnabled(view->colors[i],state);
    edit(widget,NULL,user);
}

static void editColor(xui_widget widget, uint32_t color, void *user)
{
    (void)color;
    edit(widget,NULL,user);
}

static int positionPoint(xui_widget widget, const xui_event_t *event, void *user)
{
    xide_form_chart_view *view=user;
    if (event->iPhase!=XUI_EVENT_PHASE_TARGET || event->iButton!=XUI_POINTER_BUTTON_LEFT)
        return XUI_OK;
    xui_rect_t bounds=xuiWidgetGetWorldRect(widget);
    float px=event->fX-bounds.fX, py=event->fY-bounds.fY;
    if (!view->placing) {
        xui_chart_hit_t item={.iSize=sizeof(item)};
        if (xuiChartHitTest(widget,px,py,&item)!=XUI_OK || item.iPart!=XUI_CHART_HIT_SERIES ||
            item.iSeries<0 || item.iSeries>=view->data.series_count || item.iItem<0)
            return XUI_OK;
        if (item.iSeries==view->seriesIndex && item.iItem==view->selected) return XUI_OK;
        if (collect(view)) {
            view->seriesIndex=item.iSeries;
            view->syncing=1;
            (void)xuiComboBoxSetSelected(view->seriesChoice,view->seriesIndex);
            view->syncing=0;
            refreshRows(view,item.iItem);
            (void)xuiListViewEnsureVisible(view->list,view->selected);
        }
        return XUI_EVENT_DISPATCH_STOP;
    }
    double x,y;
    if (xuiChartPixelToData(widget,px,py,&x,&y)!=XUI_OK) return XUI_EVENT_DISPATCH_STOP;
    xui_rect_t plot=xuiChartGetPlotRect(widget);
    if (px<plot.fX || py<plot.fY || px>plot.fX+plot.fW || py>plot.fY+plot.fH) return XUI_EVENT_DISPATCH_STOP;
    uid_chart_point *point=selectedPoint(view);
    uid_chart_series *series=selectedSeries(view);
    if (point && series && collect(view) && fabs(x)<=UID_CHART_COORD_LIMIT && fabs(y)<=UID_CHART_COORD_LIMIT) {
        uid_chart_style style=uidChartStyle(view->model,view->node);
        int type=series->type ? series->type : style.seriesType;
        if (type==XUI_CHART_SERIES_BAR && style.barDirection==XUI_CHART_BAR_HORIZONTAL) point->y=x;
        else {
            if (style.xAxis==XUI_CHART_AXIS_VALUE) point->x=x;
            if (style.yAxis==XUI_CHART_AXIS_VALUE) point->y=y;
        }
        refreshRows(view,view->selected);
    }
    return XUI_EVENT_DISPATCH_STOP;
}

static int insertSeries(xide_form_chart_view *view)
{
    int id=0;
    for (int i=0;i<view->data.series_count;++i)
        if (view->data.series[i].id>id) id=view->data.series[i].id;
    for (int i=0;i<view->data.point_count;++i)
        if (view->data.points[i].series>id) id=view->data.points[i].series;
    if (id==INT_MAX || view->data.series_count>=UID_CHART_SERIES_LIMIT) return -1;
    char *name=_strdup("新系列");
    if (!name) return -1;
    int index=view->data.series_count++;
    uidChartSeriesInit(&view->data.series[index],id+1);
    view->data.series[index].name=name;
    return index;
}

static void removePoint(uid_chart_data *data, int index)
{
    free(data->points[index].label);
    memmove(data->points+index,data->points+index+1,(size_t)(--data->point_count-index)*sizeof(data->points[0]));
}

static void removeSeries(uid_chart_data *data, int index)
{
    int id=data->series[index].id, wrote=0;
    for (int i=0;i<data->point_count;++i) {
        if (data->points[i].series==id) free(data->points[i].label);
        else data->points[wrote++]=data->points[i];
    }
    data->point_count=wrote;
    free(data->series[index].name);
    memmove(data->series+index,data->series+index+1,(size_t)(--data->series_count-index)*sizeof(data->series[0]));
}

static void apply(xide_form_chart_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开图表表单。");
        return;
    }
    char *series=NULL, *points=NULL;
    int result=uidChartPointsWrite(&view->data,&points);
    if (!result && !view->pointMode) result=uidChartSeriesWrite(&view->data,&series);
    if (!result) {
        uid_change changes[2];
        int count=0;
        if (strcmp(points,view->initialPoints))
            changes[count++]=(uid_change){view->node,"data.series",uidArray(points)};
        if (series && strcmp(series,view->initialSeries))
            changes[count++]=(uid_change){view->node,"data.seriesList",uidArray(series)};
        if (count) result=uidSetProperties(view->model,changes,count);
    }
    uidFree(points);
    uidFree(series);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用图表数据。");
}

static void action(xui_widget widget, void *user)
{
    xide_form_chart_view *view=user;
    if (widget==view->buttons[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    int index=view->selected;
    if (widget==view->buttons[REMOVE] && index>=0) {
        if (view->pointMode) removePoint(&view->data,view->pointRows[index]);
        else removeSeries(&view->data,index);
        refreshRows(view,index);
        return;
    }
    if (!collect(view)) return;
    if (widget==view->buttons[APPLY]) { apply(view); return; }
    if (widget==view->buttons[PLACE]) { view->placing=!view->placing; paint(view); return; }
    if (widget==view->buttons[ADD]) {
        if (view->pointMode) {
            uid_chart_series *series=selectedSeries(view);
            if (!series || view->data.point_count>=UID_CHART_POINT_LIMIT) return;
            view->data.points[view->data.point_count++]=(uid_chart_point){.series=series->id,.x=view->rowCount};
            index=view->rowCount;
        } else index=insertSeries(view);
        if (index>=0) refreshRows(view,index);
        else status(view,"无法添加图表系列。");
        return;
    }
    if (index<0) return;
    int next=index+(widget==view->buttons[UP] ? -1 : 1);
    if (next<0 || next>=view->rowCount) return;
    if (view->pointMode) {
        int a=view->pointRows[index], b=view->pointRows[next];
        uid_chart_point swap=view->data.points[a];
        view->data.points[a]=view->data.points[b];
        view->data.points[b]=swap;
    } else {
        uid_chart_series swap=view->data.series[index];
        view->data.series[index]=view->data.series[next];
        view->data.series[next]=swap;
    }
    refreshRows(view,next);
}

#define TRY(call) do { int result_=(call); if (result_!=XUI_OK) return result_; } while (0)
static int createInput(xide_form_chart_view *view, int index, const char *label, const char *placeholder)
{
    xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sPlaceholder=placeholder};
    xui_widget *input=&view->inputs[index];
    TRY(xuiInputCreate(view->app->context,input,&desc));
    TRY(xuiWidgetSetAccessibleName(*input,label));
    return xuiInputSetChange(*input,edit,view);
}

static int buildInput(xide_form_chart_view *view, int index, const char *label, const char *placeholder)
{
    TRY(createInput(view,index,label,placeholder));
    return xideDialogFormField(view->window,label,view->inputs[index],NULL,NULL);
}

static int buildChoice(xide_form_chart_view *view, xui_widget *out, const char *label, const char **items, int count)
{
    xui_combobox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    TRY(xuiComboBoxCreate(view->app->context,out,&desc));
    TRY(xuiWidgetSetAccessibleName(*out,label));
    if (count) TRY(xuiComboBoxSetItems(*out,items,count));
    TRY(xuiComboBoxSetSelect(*out,choose,view));
    return xideDialogFormField(view->window,label,*out,NULL,NULL);
}

static int buildCheck(xide_form_chart_view *view, xui_widget *out, const char *label)
{
    xui_checkbox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=label,.bUseBuiltinAtlas=1};
    TRY(xuiCheckBoxCreate(view->app->context,out,&desc));
    return xuiCheckBoxSetChange(*out,editCheck,view);
}

static int buildColor(xide_form_chart_view *view, int index, const char *label)
{
    xui_color_picker_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.bAlphaEnabled=1};
    xui_widget *color=&view->colors[index];
    TRY(xuiColorPickerCreate(view->app->context,color,&desc));
    TRY(xuiWidgetSetAccessibleName(*color,label));
    TRY(xuiColorPickerSetChange(*color,editColor,view));
    TRY(buildCheck(view,&view->overrides[index],"指定颜色"));
    return xideDialogFormField(view->window,label,*color,view->overrides[index],NULL);
}

static int buildSeriesFields(xide_form_chart_view *view)
{
    const char *types[]={"使用默认类型","折线","柱形","饼图","散点"};
    const char *symbols[]={"默认符号","圆形","方形","三角形","菱形","不显示符号"};
    TRY(buildInput(view,NAME,"系列名称",NULL));
    TRY(buildChoice(view,&view->type,"系列类型",types,5));
    TRY(buildCheck(view,&view->flags[VISIBLE],"显示系列"));
    TRY(buildCheck(view,&view->flags[FILL],"填充折线下方"));
    TRY(buildCheck(view,&view->flags[SMOOTH],"平滑折线"));
    TRY(xideDialogFormRow(view->window,view->flags,FLAGS,28,0));
    TRY(buildColor(view,COLOR_MAIN,"系列颜色"));
    TRY(buildColor(view,COLOR_FILL,"区域填充颜色"));
    TRY(buildChoice(view,&view->symbol,"符号形状",symbols,(int)(sizeof(symbols)/sizeof(*symbols))));
    TRY(buildInput(view,SYMBOL_SIZE,"符号尺寸",NULL));
    TRY(buildInput(view,RADIUS_MIN,"最小散点半径",NULL));
    TRY(buildInput(view,RADIUS_MAX,"最大散点半径",NULL));
    TRY(buildColor(view,COLOR_MIN,"低值颜色"));
    TRY(buildColor(view,COLOR_MAX,"高值颜色"));
    for (int i=0;i<UID_CHART_DASH_LIMIT;i+=2) {
        char label[48], length[32], gap[32];
        snprintf(label,sizeof(label),"虚线 %d",i/2+1);
        snprintf(length,sizeof(length),"线段长度 %d",i/2+1);
        snprintf(gap,sizeof(gap),"间隔长度 %d",i/2+1);
        TRY(createInput(view,DASH_FIRST+i,length,"线段长度"));
        TRY(createInput(view,DASH_FIRST+i+1,gap,"间隔长度"));
        TRY(xideDialogFormField(view->window,label,view->inputs[DASH_FIRST+i],view->inputs[DASH_FIRST+i+1],NULL));
    }
    return XUI_OK;
}

static int buildRangeFields(xide_form_chart_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    const char *flag=view->mode==XIDE_CHART_BRUSH ? "显示数据选区" : "使用固定坐标范围";
    xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=font,.sText=flag};
    TRY(xuiCheckBoxCreate(context,&view->flags[0],&check));
    TRY(xuiCheckBoxSetChange(view->flags[0],rangeToggle,view));
    TRY(xideDialogFormBlock(view->window,view->flags[0],28,0));
    const char *labels[]={"X 起点","X 终点","Y 起点","Y 终点"};
    for (int i=0;i<4;++i) {
        xui_input_desc_t input={.iSize=sizeof(input),.pFont=font};
        TRY(xuiInputCreate(context,&view->inputs[i],&input));
        TRY(xuiWidgetSetAccessibleName(view->inputs[i],labels[i]));
        TRY(xuiInputSetChange(view->inputs[i],rangeChanged,view));
    }
    TRY(xideDialogFormField(view->window,"X 范围",view->inputs[0],view->inputs[1],NULL));
    TRY(xideDialogFormField(view->window,"Y 范围",view->inputs[2],view->inputs[3],NULL));
    const char *actions[]={"在图表中选取","取消","应用"};
    for (int i=PLACE;i<=APPLY;++i) {
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=actions[i-PLACE]};
        TRY(xuiButtonCreate(context,&view->buttons[i],&button));
        TRY(xuiButtonSetClick(view->buttons[i],rangeAction,view));
    }
    TRY(xideDialogFormActions(view->window,view->buttons+PLACE,3));
    return xideDialogFormEnd(view->window);
}

static int buildView(xide_form_chart_view *view)
{
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    const char *titles[]={"Chart 系列","Chart 数据点","Chart 坐标范围","Chart 数据选区"};
    int range=view->mode>=XIDE_CHART_VIEWPORT;
    TRY(xideDialogCreate(view->app,&view->window,titles[view->mode],720,range ? 590 : 760,14));
    TRY(xideDialogFormBegin(view->window,530,500));
    xui_chart_desc_t chart={.iSize=sizeof(chart),.pFont=font};
    TRY(xuiChartCreate(context,&view->plot,&chart));
    TRY(xuiWidgetSetAccessibleName(view->plot,"图表预览"));
    if (range || view->pointMode)
        TRY(xuiWidgetSetEventHandler(view->plot,XUI_EVENT_POINTER_DOWN,range ? positionRange : positionPoint,view));
    TRY(xideDialogFormBlock(view->window,view->plot,245,1));
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&view->status,&label));
    TRY(xideDialogFormBlock(view->window,view->status,22,0));
    if (range) return buildRangeFields(view);
    if (view->pointMode) TRY(buildChoice(view,&view->seriesChoice,"所属系列",NULL,0));
    xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=26};
    TRY(xuiListViewCreate(context,&view->list,&list));
    TRY(xuiWidgetSetAccessibleName(view->list,view->pointMode ? "数据点顺序" : "系列顺序"));
    TRY(xuiListViewSetSelect(view->list,listSelection,view));
    TRY(xideDialogFormBlock(view->window,view->list,94,1));
    const char *labels[]={"添加","删除","上移","下移","在图表中放置","取消","应用"};
    for (int i=0;i<ACTIONS;++i) {
        if (i==PLACE && !view->pointMode) continue;
        xui_button_desc_t button={.iSize=sizeof(button),.pFont=font,.sText=labels[i]};
        TRY(xuiButtonCreate(context,&view->buttons[i],&button));
        TRY(xuiButtonSetClick(view->buttons[i],action,view));
    }
    TRY(xideDialogFormRow(view->window,view->buttons,view->pointMode ? 5 : 4,32,0));
    if (view->pointMode) {
        TRY(buildInput(view,NAME,"数据标签",NULL));
        TRY(buildInput(view,X,"X 坐标",NULL));
        TRY(buildInput(view,Y,"Y 坐标",NULL));
        TRY(buildInput(view,VALUE,"数据值","使用 Y 坐标"));
        TRY(buildColor(view,COLOR_MAIN,"数据点颜色"));
    } else TRY(buildSeriesFields(view));
    TRY(xideDialogFormActions(view->window,view->buttons+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormChartViewOpen(xide_form_chart_view **owner, xide_app *app, uid_document *model, uid_id node,
                         int mode, xui_widget focus, const xui_chart_hit_t *target)
{
    if (mode<0 || mode>=XIDE_CHART_FORMS) return UID_INVALID;
    int points=mode==XIDE_CHART_POINTS, range=mode>=XIDE_CHART_VIEWPORT;
    xide_form_chart_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->mode=mode;
        view->pointMode=points;
        if (buildView(view)!=XUI_OK) { xideFormChartViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormChartViewIsOpen(view)) return UID_BUSY;
    uidChartDataClear(&view->data);
    int result=uidChartDataGet(model,node,&view->data);
    uidFree(view->initialPoints);
    uidFree(view->initialSeries);
    view->initialPoints=view->initialSeries=NULL;
    if (!result && !range) result=uidChartPointsWrite(&view->data,&view->initialPoints);
    if (!result && mode==XIDE_CHART_SERIES) result=uidChartSeriesWrite(&view->data,&view->initialSeries);
    if (result!=UID_OK) return result;
    if (target && (target->iSeries<0 || target->iSeries>=view->data.series_count)) return UID_NOT_FOUND;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    view->seriesIndex=target ? target->iSeries : view->data.series_count ? 0 : -1;
    view->placing=0;
    if (range) {
        uid_chart_style s=uidChartStyle(model,node);
        int brush=mode==XIDE_CHART_BRUSH;
        const double bounds[]={brush ? s.brushMinX : s.minX,brush ? s.brushMaxX : s.maxX,
                               brush ? s.brushMinY : s.minY,brush ? s.brushMaxY : s.maxY};
        view->syncing=1;
        (void)xuiCheckBoxSetChecked(view->flags[0],brush ? s.useBrushRange : s.useViewRange);
        for (int i=0;i<4;++i) setNumber(view->inputs[i],bounds[i],1);
        view->syncing=0;
        paint(view);
        rangeChanged(NULL,NULL,view);
    }
    if (points) {
        const char *names[UID_CHART_SERIES_LIMIT];
        char labels[UID_CHART_SERIES_LIMIT][64];
        for (int i=0;i<view->data.series_count;++i) {
            const char *name=view->data.series[i].name ? view->data.series[i].name : "";
            snprintf(labels[i],sizeof(labels[i]),"%d  %.*s",i+1,labelBytes(name,42),name);
            names[i]=labels[i];
        }
        view->syncing=1;
        (void)xuiComboBoxSetItems(view->seriesChoice,names,view->data.series_count);
        (void)xuiComboBoxSetSelected(view->seriesChoice,view->seriesIndex);
        view->syncing=0;
    }
    if (!range) {
        int item=target ? (points ? target->iItem : target->iSeries) : 0;
        refreshRows(view,item);
        if (target && item!=view->selected) return UID_NOT_FOUND;
    }
    (void)xideDialogSetFocusRestore(view->window,focus);
    if (xideDialogSetOpen(view->window,1)!=XUI_OK) return UID_ERROR;
    if (target && view->selected>=0) (void)xuiListViewEnsureVisible(view->list,view->selected);
    return UID_OK;
}

int xideFormChartViewIsOpen(const xide_form_chart_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

static void destroyUnattached(const xui_widget *items, size_t count)
{
    for (size_t i=0;i<count;++i)
        if (items[i] && !xuiWidgetGetParent(items[i])) (void)xuiWidgetDestroy(items[i]);
}

void xideFormChartViewDestroy(xide_form_chart_view *view)
{
    if (!view) return;
    xui_widget parts[]={view->plot,view->list,view->seriesChoice,view->type,view->symbol,view->status};
    destroyUnattached(parts,sizeof(parts)/sizeof(*parts));
    destroyUnattached(view->inputs,FIELDS);
    destroyUnattached(view->flags,FLAGS);
    destroyUnattached(view->colors,COLORS);
    destroyUnattached(view->overrides,COLORS);
    destroyUnattached(view->buttons,ACTIONS);
    if (view->window) xideDialogDestroy(view->window);
    uidChartDataClear(&view->data);
    uidFree(view->initialPoints);
    uidFree(view->initialSeries);
    free(view);
}
