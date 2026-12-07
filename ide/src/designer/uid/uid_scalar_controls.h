#ifndef UID_SCALAR_CONTROLS_H
#define UID_SCALAR_CONTROLS_H

/* The XGE registry keys double as migration keys. Each field is used by the
   document schema, native preview and xlang constructor. */
#define UID_SEPARATOR_FIELDS(NUMBER, COLOR, CHOICE) \
    COLOR(iColor, "appearance.color", "线条颜色", 0x9EB6D1FFu) \
    NUMBER(fThickness, "metrics.thickness", "线宽", "外观", 1, 0, 4096) \
    CHOICE(iOrientation, "behavior.orientation", "方向", 0, orientationChoices) \
    CHOICE(iAlign, "behavior.align", "对齐", 1, alignChoices) \
    CHOICE(iLineStyle, "behavior.lineStyle", "线型", 0, lineStyleChoices)

#define UID_SCROLLBAR_FIELDS(NUMBER, COLOR, CHOICE) \
    NUMBER(fMin, "value.min", "最小值", "数值", 0, -1e30, 1e30) \
    NUMBER(fMax, "value.max", "最大值", "数值", 100, -1e30, 1e30) \
    NUMBER(fValue, "value.value", "当前值", "数值", 30, -1e30, 1e30) \
    NUMBER(fPage, "value.page", "一页大小", "数值", 20, 0, 1e30) \
    NUMBER(fSmallStep, "value.smallStep", "步长", "数值", 1, 0, 1e30) \
    NUMBER(fLargeStep, "value.largeStep", "大步长", "数值", 10, 0, 1e30) \
    CHOICE(iOrientation, "behavior.orientation", "方向", 0, orientationChoices) \
    CHOICE(iMode, "behavior.mode", "显示模式", 0, scrollModeChoices) \
    CHOICE(iButtonMode, "behavior.buttonMode", "按钮显示", 0, scrollButtonChoices) \
    NUMBER(fThickness, "metrics.thickness", "厚度", "外观", 14, 0, 4096) \
    NUMBER(fMinThumbSize, "metrics.minThumbSize", "滑块最小长度", "外观", 24, 0, 4096) \
    NUMBER(fButtonSize, "metrics.buttonSize", "按钮大小", "外观", 16, 0, 4096) \
    COLOR(iTrackColor, "appearance.trackColor", "轨道颜色", 0xE4EBF3FFu) \
    COLOR(iThumbColor, "appearance.thumbColor", "滑块颜色", 0xAAB8C8FFu) \
    COLOR(iHoverColor, "appearance.hoverColor", "悬停颜色", 0x8EA6C0FFu) \
    COLOR(iActiveColor, "appearance.activeColor", "拖动颜色", 0x6F89A6FFu) \
    COLOR(iFocusColor, "appearance.focusColor", "焦点颜色", 0x5B9BE8FFu) \
    COLOR(iDisabledColor, "appearance.disabledColor", "禁用颜色", 0xCED7E2FFu) \
    COLOR(iButtonColor, "appearance.buttonColor", "按钮颜色", 0xEFF5FCFFu) \
    COLOR(iButtonIconColor, "appearance.buttonIconColor", "按钮图标颜色", 0x34475DFFu)

#define UID_SLIDER_RANGE_FIELDS(NUMBER) \
    NUMBER(fMin, "value.min", "最小值", "数值", 0, -1e30, 1e30) \
    NUMBER(fMax, "value.max", "最大值", "数值", 100, -1e30, 1e30)
#define UID_SLIDER_STEP_FIELDS(NUMBER) \
    NUMBER(fStep, "value.step", "步长", "数值", 1, 0, 1e30) \
    NUMBER(fPageStep, "value.pageStep", "大步长", "数值", 10, 0, 1e30)
#define UID_SLIDER_VISUAL_FIELDS(NUMBER, COLOR, CHOICE) \
    CHOICE(iOrientation, "behavior.orientation", "方向", 0, orientationChoices) \
    NUMBER(fTrackSize, "metrics.trackSize", "轨道厚度", "外观", 4, 0, 4096) \
    NUMBER(fKnobSize, "metrics.knobSize", "滑块直径", "外观", 16, 0, 4096) \
    COLOR(iTrackColor, "appearance.trackColor", "轨道颜色", 0xD5DEE8FFu) \
    COLOR(iFillColor, "appearance.fillColor", "填充颜色", 0x317ED6FFu) \
    COLOR(iKnobColor, "appearance.knobColor", "滑块颜色", 0xFFFFFFFFu) \
    COLOR(iKnobBorderColor, "appearance.knobBorderColor", "滑块边框颜色", 0x8EA6C0FFu) \
    COLOR(iFocusColor, "appearance.focusColor", "焦点颜色", 0x5B9BE8FFu) \
    COLOR(iDisabledColor, "appearance.disabledColor", "禁用颜色", 0xB7C3D0FFu)
#define UID_SLIDER_FIELDS(NUMBER, COLOR, CHOICE) \
    UID_SLIDER_RANGE_FIELDS(NUMBER) \
    NUMBER(fValue, "value.value", "当前值", "数值", 35, -1e30, 1e30) \
    UID_SLIDER_STEP_FIELDS(NUMBER) \
    UID_SLIDER_VISUAL_FIELDS(NUMBER, COLOR, CHOICE) \
    NUMBER(fTrackRadius, "metrics.trackRadius", "轨道圆角", "外观", 2, -1, 4096)
#define UID_RANGE_SLIDER_FIELDS(NUMBER, COLOR, CHOICE) \
    UID_SLIDER_RANGE_FIELDS(NUMBER) \
    NUMBER(fStart, "value.start", "起始值", "数值", 25, -1e30, 1e30) \
    NUMBER(fEnd, "value.end", "结束值", "数值", 75, -1e30, 1e30) \
    UID_SLIDER_STEP_FIELDS(NUMBER) \
    NUMBER(fMinInterval, "value.minInterval", "最小区间", "数值", 0, 0, 1e30) \
    NUMBER(fMaxInterval, "value.maxInterval", "最大区间（0 为不限）", "数值", 0, 0, 1e30) \
    UID_SLIDER_VISUAL_FIELDS(NUMBER, COLOR, CHOICE)

/* type, model ID, XGE ID, toolbox label, name prefix, size, descriptor,
   factory, properties, value-change argument count */
#define UID_SCALAR_CONTROLS(CONTROL) \
    CONTROL(Separator, "xui.separator", "separator", "Separator", "separator", 180, 8, \
            SeparatorDesc, xui_separator_desc_t, separator, xuiSeparatorCreate, UID_SEPARATOR_FIELDS, 0) \
    CONTROL(ScrollBar, "xui.scrollBar", "scrollbar", "ScrollBar", "scrollBar", 180, 18, \
            ScrollbarDesc, xui_scrollbar_desc_t, scrollBar, xuiScrollBarCreate, UID_SCROLLBAR_FIELDS, 1) \
    CONTROL(Slider, "xui.slider", "slider", "Slider", "slider", 180, 28, \
            SliderDesc, xui_slider_desc_t, slider, xuiSliderCreate, UID_SLIDER_FIELDS, 1) \
    CONTROL(RangeSlider, "xui.rangeSlider", "range_slider", "RangeSlider", "rangeSlider", 190, 30, \
            RangeSliderDesc, xui_range_slider_desc_t, rangeSlider, xuiRangeSliderCreate, UID_RANGE_SLIDER_FIELDS, 2)

#endif
