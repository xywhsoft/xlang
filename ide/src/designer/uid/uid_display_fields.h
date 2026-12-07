#ifndef UID_DISPLAY_FIELDS_H
#define UID_DISPLAY_FIELDS_H
#include <stddef.h>
#include "uid_game.h"

#define UID_STEP_MAX_STEPS 16
#define UID_STEP_INITIAL_ROWS "[{\"id\":1,\"text\":\"Start\",\"enabled\":true},{\"id\":2,\"text\":\"Edit\",\"enabled\":true},{\"id\":3,\"text\":\"Done\",\"enabled\":true}]"
#define UID_QR_DEFAULT_VALUE "https://xui.local"

/* The native QR encoder uses byte mode with error correction level M. */
static inline size_t uidQrByteCapacity(int version) {
    static const size_t capacities[]={0,14,26,42,62,84,106,122,152,180,213};
    return version>=1 && version<=10 ? capacities[version] : 0;
}

int uidQrSetEncoding(uid_document *document, uid_id node, const char *text, int minimum, int maximum);

static inline int uidStepCurrent(int current, int count) {
    return count<=0 || current<0 ? 0 : current<count ? current : count-1;
}

static inline int uidStepAt(xui_widget widget, float x, float y) {
    int count=xuiStepBarGetStepCount(widget);
    for (int i=0;i<count;++i) {
        xui_rect_t rect=xuiStepBarGetIndicatorRect(widget,i);
        if (x>=rect.fX && x<rect.fX+rect.fW && y>=rect.fY && y<rect.fY+rect.fH) return i;
    }
    for (int i=0;i<count;++i) {
        xui_rect_t rect=xuiStepBarGetStepRect(widget,i);
        if (x>=rect.fX && x<rect.fX+rect.fW && y>=rect.fY && y<rect.fY+rect.fH) return i;
    }
    return -1;
}

int uidStepPreviewStyle(xui_widget widget, const uid_document *document, uid_id id);

#define UID_PROGRESS_NUMBERS(F) \
    F(fMin,"value.min","最小值","数值",0,-1e30,1e30) \
    F(fMax,"value.max","最大值","数值",100,-1e30,1e30) \
    F(fValue,"value.value","当前值","数值",42,-1e30,1e30)
#define UID_PROGRESS_COLORS(F) \
    F(iTrackColor,"appearance.trackColor","轨道颜色",0xE3EAF2FFu) \
    F(iFillColor,"appearance.fillColor","填充颜色",0x317ED6FFu) \
    F(iTextColor,"appearance.textColor","轨道上的文字",0x233246FFu) \
    F(iFillTextColor,"appearance.fillTextColor","填充上的文字",0xFFFFFFFFu)
#define UID_PROGRESS_CHOICES(F) \
    F(iTextFlags,"text.flags","文字对齐",272,textAlignment) \
    F(iFillDirection,"behavior.fillDirection","填充方向",0,progressDirections) \
    F(iFillPatchMode,"behavior.fillPatchMode","填充贴图效果",0,progressFillModes)

#define UID_STEP_NUMBERS(F) \
    F(fBarHeight,"metrics.barHeight","进度线高度","尺寸",4,0,4096) \
    F(fDotRadius,"metrics.dotRadius","标记半径","尺寸",8,0,4096) \
    F(fLineWidth,"metrics.lineWidth","连接线宽度","尺寸",2,0,4096)
#define UID_STEP_MARKER_COLORS(F) \
    F(iDoneColor,"appearance.doneColor","已完成",0x317ED6FFu) \
    F(iActiveColor,"appearance.activeColor","当前步骤",0xD64856FFu) \
    F(iPendingColor,"appearance.pendingColor","待完成",0xB8C5D3FFu) \
    F(iLineColor,"appearance.lineColor","连接线",0xD5DEE8FFu)
#define UID_STEP_TEXT_COLORS(F) \
    F(iTextColor,"appearance.textColor","普通文字",0x233246FFu) \
    F(iActiveTextColor,"appearance.activeTextColor","当前步骤文字",0xD64856FFu) \
    F(iPendingTextColor,"appearance.pendingTextColor","待完成文字",0x6B7F95FFu)
#define UID_STEP_COLORS(F) \
    UID_STEP_MARKER_COLORS(F) \
    UID_STEP_TEXT_COLORS(F) \
    F(iBackgroundColor,"appearance.backgroundColor","背景",0x00000000u)

#define UID_QR_NUMBERS(F) \
    F(fPadding,"metrics.padding","留白","尺寸",8,0,4096) \
    F(fIconSize,"metrics.iconSize","图标尺寸（0 为自动）","尺寸",0,0,4096) \
    F(iMinVersion,"behavior.minVersion","最小版本","编码",1,1,10) \
    F(iMaxVersion,"behavior.maxVersion","最大版本","编码",10,1,10)
#define UID_QR_COLORS(F) \
    F(iForegroundColor,"appearance.foregroundColor","前景",0x111827FFu) \
    F(iBackgroundColor,"appearance.backgroundColor","背景",0xFFFFFFFFu)

#define UID_ARTWORK_CROP(F,P) \
    F(fX,P ".x","裁剪 X","裁剪",0,0,32768) \
    F(fY,P ".y","裁剪 Y","裁剪",0,0,32768) \
    F(fW,P ".w","裁剪宽度","裁剪",0,0,32768) \
    F(fH,P ".h","裁剪高度","裁剪",0,0,32768)
#define UID_ARTWORK_SLICES(F,P) \
    F(fLeft,P ".sliceLeft","左固定边","九宫格",4,0,32768) \
    F(fTop,P ".sliceTop","上固定边","九宫格",4,0,32768) \
    F(fRight,P ".sliceRight","右固定边","九宫格",4,0,32768) \
    F(fBottom,P ".sliceBottom","下固定边","九宫格",4,0,32768)

#define UID_IMAGE_CROP(F) \
    F(fX,"source.x","裁剪 X","裁剪",0,-32768,32768) \
    F(fY,"source.y","裁剪 Y","裁剪",0,-32768,32768) \
    F(fW,"source.w","裁剪宽度","裁剪",0,0,32768) \
    F(fH,"source.h","裁剪高度","裁剪",0,0,32768)
#define UID_IMAGE_DEST(F) \
    F(fX,"custom.x","目标 X","自定义区域",0,-32768,32768) \
    F(fY,"custom.y","目标 Y","自定义区域",0,-32768,32768) \
    F(fW,"custom.w","目标宽度","自定义区域",0,0,32768) \
    F(fH,"custom.h","目标高度","自定义区域",0,0,32768)
#define UID_IMAGE_CHOICES(F) \
    F(iMode,"behavior.mode","显示模式",2,imageModes) \
    F(iAlignX,"behavior.alignX","水平对齐",1,imageAlign) \
    F(iAlignY,"behavior.alignY","垂直对齐",1,imageAlign)
#define UID_IMAGE_COLORS(F) F(iColor,"appearance.tintColor","着色",0xFFFFFFFFu)

enum { UID_ARTWORK_ICON, UID_ARTWORK_TRACK, UID_ARTWORK_FILL, UID_ARTWORK_IMAGE, UID_ARTWORK_BREADCRUMB,
       UID_ARTWORK_INDICATOR,
#define JOYSTICK(PART,SOURCE,LABEL,PREFIX) UID_ARTWORK_JOYSTICK_##PART,
       UID_JOYSTICK_IMAGES(JOYSTICK)
#undef JOYSTICK
       UID_ARTWORK_BUTTON_BADGE, UID_ARTWORK_PANEL_ICON, UID_ARTWORK_COUNT };
typedef struct uid_artwork_fields {
    const char *source;
    const char *crop[4], *slice[4];
    const char *tint, *mode;
} uid_artwork_fields;

static inline const uid_artwork_fields *uidArtworkFields(int kind) {
#define KEY(FIELD,ID,LABEL,GROUP,DEFAULT,MIN,MAX) ID,
    static const uid_artwork_fields fields[] = {
        {"data.iconSource",{UID_ARTWORK_CROP(KEY,"icon")},{0},NULL,NULL},
        {"data.trackPatchSource",{UID_ARTWORK_CROP(KEY,"trackPatch")},
         {UID_ARTWORK_SLICES(KEY,"trackPatch")},"trackPatch.color","trackPatch.mode"},
        {"data.fillPatchSource",{UID_ARTWORK_CROP(KEY,"fillPatch")},
         {UID_ARTWORK_SLICES(KEY,"fillPatch")},"fillPatch.color","fillPatch.mode"},
        {"data.source",{UID_IMAGE_CROP(KEY)},{UID_IMAGE_DEST(KEY)},"appearance.tintColor","behavior.mode"},
        {"data.separatorIconSource",{UID_ARTWORK_CROP(KEY,"separatorIcon")},{0},NULL,NULL},
        {"data.indicatorSource",{"unchecked.x","unchecked.y","unchecked.w","unchecked.h"},
         {"checked.x","checked.y","checked.w","checked.h"},NULL,NULL},
#define JOYSTICK(PART,SOURCE,LABEL,PREFIX) {SOURCE,{UID_ARTWORK_CROP(KEY,PREFIX)},{0},NULL,NULL},
        UID_JOYSTICK_IMAGES(JOYSTICK)
#undef JOYSTICK
        {"data.badgeSource",{"badge.sourceX","badge.sourceY","badge.sourceW","badge.sourceH"},{0},NULL,NULL},
        {"data.iconSource",{UID_ARTWORK_CROP(KEY,"icon")},{0},NULL,NULL},
    };
#undef KEY
    return &fields[kind];
}

#endif
