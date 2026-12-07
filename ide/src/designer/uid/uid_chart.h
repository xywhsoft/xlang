#ifndef UID_CHART_MODEL_H
#define UID_CHART_MODEL_H

#include "uidesign.h"
#include "xui.h"

#define UID_CHART_SERIES_LIMIT 16
#define UID_CHART_POINT_LIMIT 2048
#define UID_CHART_DASH_LIMIT 8
#define UID_CHART_COORD_LIMIT 1e12
/* Existing form files use 0 for the native default. */
#define UID_CHART_SYMBOL_HIDDEN 5

#define UID_CHART_CHOICES(F) \
    F(seriesType,"data.seriesType","默认图表类型",1,chartTypes) \
    F(xAxis,"behavior.xAxis","X 轴类型",1,chartAxes) \
    F(yAxis,"behavior.yAxis","Y 轴类型",1,chartAxes) \
    F(barMode,"behavior.barMode","柱形排列",0,chartBars) \
    F(barDirection,"behavior.barDirection","柱形方向",0,chartDirections) \
    F(pieMode,"behavior.pieMode","饼图模式",0,chartPies)
#define UID_CHART_BOOLS(F) \
    F(legendVisible,"behavior.legendVisible","显示图例",1) \
    F(tooltipVisible,"behavior.tooltipVisible","显示提示",1) \
    F(animation,"behavior.animation","启用动画",0) \
    F(useViewRange,"viewport.useViewRange","使用固定坐标范围",0) \
    F(useBrushRange,"viewport.useBrushRange","显示数据选区",0)
#define UID_CHART_INTS(F) \
    F(lodThreshold,"behavior.lodThreshold","简化绘制阈值","行为",800,0,2147483647)
#define UID_CHART_PADDING(F) \
    F(fLeft,"metrics.paddingLeft","左边距","尺寸",38,0,4096) \
    F(fTop,"metrics.paddingTop","上边距","尺寸",28,0,4096) \
    F(fRight,"metrics.paddingRight","右边距","尺寸",18,0,4096) \
    F(fBottom,"metrics.paddingBottom","下边距","尺寸",34,0,4096)
#define UID_CHART_NUMBERS(F) \
    F(animationDuration,"behavior.animationDuration","动画时长（秒）","行为",0.25,0,3600) \
    F(pieInnerRadius,"metrics.pieInnerRadius","环形图内半径比例","尺寸",0,0,0.999999)
#define UID_CHART_RANGES(F) \
    F(minX,"viewport.minX","X 轴最小值","范围",0,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT) \
    F(maxX,"viewport.maxX","X 轴最大值","范围",10,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT) \
    F(minY,"viewport.minY","Y 轴最小值","范围",0,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT) \
    F(maxY,"viewport.maxY","Y 轴最大值","范围",10,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT) \
    F(brushMinX,"viewport.brushMinX","选区 X 起点","范围",0,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT) \
    F(brushMaxX,"viewport.brushMaxX","选区 X 终点","范围",0,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT) \
    F(brushMinY,"viewport.brushMinY","选区 Y 起点","范围",0,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT) \
    F(brushMaxY,"viewport.brushMaxY","选区 Y 终点","范围",0,-UID_CHART_COORD_LIMIT,UID_CHART_COORD_LIMIT)
#define UID_CHART_COLORS(F) \
    F(backgroundColor,"appearance.backgroundColor","背景",0xFFFFFFFFu) \
    F(plotColor,"appearance.plotColor","绘图区",0xF7FAFEFFu) \
    F(gridColor,"appearance.gridColor","网格",0xD9E3EFFFu) \
    F(axisColor,"appearance.axisColor","坐标轴",0x6B7F95FFu) \
    F(textColor,"appearance.textColor","文字",0x233246FFu) \
    F(tooltipColor,"appearance.tooltipColor","提示背景",0x233246EBu) \
    F(tooltipTextColor,"appearance.tooltipTextColor","提示文字",0xFFFFFFFFu) \
    F(seriesColor,"appearance.seriesColor","默认系列颜色",0x317ED6FFu)

#define UID_CHART_INITIAL_SERIES "[{\"id\":1,\"name\":\"Series\",\"visible\":true,\"fill\":true,\"fillColor\":830395968,\"smooth\":true}]"
#define UID_CHART_INITIAL_POINTS \
    "[{\"series\":1,\"label\":\"A\",\"x\":0,\"y\":2},{\"series\":1,\"label\":\"B\",\"x\":1,\"y\":5}," \
    "{\"series\":1,\"label\":\"C\",\"x\":2,\"y\":3},{\"series\":1,\"label\":\"D\",\"x\":3,\"y\":7}]"

typedef struct uid_chart_series {
    int id, type, visible, fill, smooth, symbol, dash_count;
    double symbol_size, radius_min, radius_max, dash[UID_CHART_DASH_LIMIT];
    uint32_t color, fill_color, value_min_color, value_max_color;
    int has_color, has_fill_color, has_value_min_color, has_value_max_color;
    char *name;
} uid_chart_series;

typedef struct uid_chart_point {
    int series, has_value, has_color;
    double x, y, value;
    uint32_t color;
    char *label;
} uid_chart_point;

static inline xui_chart_point_t uidChartNativePoint(const uid_chart_point *point, uint32_t seriesColor) {
    return (xui_chart_point_t){point->x,point->y,point->has_value ? point->value : point->y,
                               point->label,point->has_color ? point->color : seriesColor};
}

typedef struct uid_chart_data {
    int series_count, point_count;
    uid_chart_series series[UID_CHART_SERIES_LIMIT];
    uid_chart_point points[UID_CHART_POINT_LIMIT];
} uid_chart_data;

typedef struct uid_chart_style {
#define INT(FIELD,...) int FIELD;
#define NUM(FIELD,...) double FIELD;
#define COLOR(FIELD,...) uint32_t FIELD;
    UID_CHART_CHOICES(INT) UID_CHART_BOOLS(INT) UID_CHART_INTS(INT)
    UID_CHART_NUMBERS(NUM) UID_CHART_RANGES(NUM)
    UID_CHART_COLORS(COLOR)
#undef COLOR
#undef NUM
#undef INT
    xui_thickness_t padding;
} uid_chart_style;

void uidChartSeriesInit(uid_chart_series *series, int id);
void uidChartDataClear(uid_chart_data *data);
int uidChartSeriesRead(const char *json, uid_chart_data *data);
int uidChartPointsRead(const char *json, uid_chart_data *data);
int uidChartSeriesWrite(const uid_chart_data *data, char **json);
int uidChartPointsWrite(const uid_chart_data *data, char **json);
int uidChartDataGet(const uid_document *document, uid_id node, uid_chart_data *data);
uid_chart_style uidChartStyle(const uid_document *document, uid_id node);
int uidChartSetViewport(uid_document *document, uid_id node, int brush, int enabled, const double bounds[4]);
static inline int uidChartRangeValid(int brush, const double bounds[4]) {
    if (brush) return bounds[0]!=bounds[1] && bounds[2]!=bounds[3];
    return bounds[0]<bounds[1] && bounds[2]<bounds[3];
}
uint32_t uidChartSeriesColor(const uid_chart_style *style, const uid_chart_series *series);
int uidChartPopulate(xui_widget chart, const uid_document *document, uid_id node,
                     const uid_chart_data *data, float zoom, int animate);

#endif
