#ifndef XL_IMGUI_WIDGETS_H
#define XL_IMGUI_WIDGETS_H
#include "dcimgui.h"

/* Keep scalar widget storage on the stack for the duration of the call. */
static inline bool xl_imgui_checkbox(const char *label, bool value) {
    ImGui_Checkbox(label, &value);
    return value;
}

static inline int xl_imgui_slider_int(const char *label, int value, int low, int high) {
    ImGui_SliderInt(label, &value, low, high);
    return value;
}

static inline float xl_imgui_slider_float(const char *label, float value, float low, float high) {
    ImGui_SliderFloat(label, &value, low, high);
    return value;
}

static inline ImVec4 xl_imgui_edit_color(const char *label, ImVec4 color) {
    float rgba[] = {color.x, color.y, color.z, color.w};
    ImGui_ColorEdit4(label, rgba, ImGuiColorEditFlags_None);
    ImVec4 result = {rgba[0], rgba[1], rgba[2], rgba[3]};
    return result;
}

typedef float (*XlImGuiSample)(void*, int);
typedef struct {
    XlImGuiSample sample;
    void *data;
    ImGuiContext *owner;
} XlImGuiSeries;

/* Another context can become current inside the synchronous xlang callback. */
static inline float xl_imgui_sample(void *user, int i) {
    XlImGuiSeries *series = (XlImGuiSeries *)user;
    float result = series->sample(series->data, i);
    if (ImGui_GetCurrentContext() != series->owner) ImGui_SetCurrentContext(series->owner);
    return result;
}

static inline void xl_imgui_plot_lines(const char *label, XlImGuiSample fn, void *data, int count) {
    XlImGuiSeries series = {fn, data, ImGui_GetCurrentContext()};
    ImGui_PlotLinesCallback(label, xl_imgui_sample, &series, count);
}

static inline void xl_imgui_plot_histogram(const char *label, XlImGuiSample fn, void *data, int count) {
    XlImGuiSeries series = {fn, data, ImGui_GetCurrentContext()};
    ImGui_PlotHistogramCallback(label, xl_imgui_sample, &series, count);
}
#endif
