#ifndef UID_CANVAS_MODEL_H
#define UID_CANVAS_MODEL_H

#include "uidesign.h"
#include "uid_scroll_controls.h"
#include "xui.h"

#define UID_CANVAS_FIELDS(NUMBER, COLOR, CHOICE, BOOL) \
    NUMBER(fCanvasWidth,"metrics.canvasWidth","画布宽度","画布",520,1,8192) \
    NUMBER(fCanvasHeight,"metrics.canvasHeight","画布高度","画布",360,1,8192) \
    NUMBER(fOffsetX,"value.offsetX","初始水平偏移","布局",0,0,8192) \
    NUMBER(fOffsetY,"value.offsetY","初始垂直偏移","布局",0,0,8192) \
    CHOICE(iPolicyX,"behavior.policyX","水平滚动条",0,scrollPolicyChoices) \
    CHOICE(iPolicyY,"behavior.policyY","垂直滚动条",0,scrollPolicyChoices) \
    CHOICE(iScrollbarMode,"behavior.scrollbarMode","滚动条样式",1,scrollModeChoices) \
    CHOICE(iWheelAxis,"behavior.wheelAxis","滚轮方向",2,wheelAxisChoices) \
    CHOICE(iCornerMode,"behavior.cornerMode","滚动条交角",1,cornerModeChoices) \
    BOOL(bContentDragEnabled,"behavior.contentDrag","允许拖动内容滚动",1) \
    BOOL(bPenEnabled,"behavior.penEnabled","允许运行时涂画",0) \
    NUMBER(fScrollbarSize,"metrics.scrollbarSize","滚动条尺寸","尺寸",14,0,4096) \
    NUMBER(fMinThumbSize,"metrics.minThumbSize","滑块最小尺寸","尺寸",24,0,4096) \
    NUMBER(fButtonSize,"metrics.buttonSize","滚动条按钮尺寸","尺寸",0,0,4096) \
    NUMBER(fWheelStep,"metrics.wheelStep","滚轮步长","尺寸",48,1,4096) \
    NUMBER(fPenWidth,"metrics.penWidth","画笔宽度","尺寸",2,0,4096) \
    COLOR(iClearColor,"appearance.clearColor","画布底色",0xFFFFFFFFu) \
    COLOR(iBorderColor,"appearance.borderColor","边框和轮廓",0x9EB6D1FFu) \
    COLOR(iPenColor,"appearance.penColor","画笔和填充",0x317ED6FFu) \
    UID_SCROLL_COLORS(COLOR)

enum uid_canvas_kind {
    UID_CANVAS_CLEAR, UID_CANVAS_CLEAR_RECT, UID_CANVAS_IMAGE, UID_CANVAS_POINT,
    UID_CANVAS_LINE, UID_CANVAS_RECT, UID_CANVAS_RECT_FILL, UID_CANVAS_CIRCLE, UID_CANVAS_CIRCLE_FILL,
    UID_CANVAS_TRIANGLE, UID_CANVAS_TRIANGLE_FILL, UID_CANVAS_TEXT, UID_CANVAS_KIND_COUNT
};

#define UID_CANVAS_COORDINATES(F) \
    F(X,"x","X",-32768,32768) F(Y,"y","Y",-32768,32768) \
    F(W,"width","宽度",0,32768) F(H,"height","高度",0,32768) \
    F(X2,"x2","第二点 X",-32768,32768) F(Y2,"y2","第二点 Y",-32768,32768) \
    F(X3,"x3","第三点 X",-32768,32768) F(Y3,"y3","第三点 Y",-32768,32768) \
    F(SRC_X,"sourceX","裁剪 X",-32768,32768) F(SRC_Y,"sourceY","裁剪 Y",-32768,32768) \
    F(SRC_W,"sourceWidth","裁剪宽度",0,32768) F(SRC_H,"sourceHeight","裁剪高度",0,32768) \
    F(RADIUS,"radius","半径",0,32768) F(SIZE,"size","点大小",0,4096) F(WIDTH,"lineWidth","线宽",0,4096)
#define UID_CANVAS_COORD_ENUM(ID,KEY,LABEL,MIN,MAX) UID_CANVAS_##ID,
enum { UID_CANVAS_COORDINATES(UID_CANVAS_COORD_ENUM) UID_CANVAS_COORD_COUNT };
#undef UID_CANVAS_COORD_ENUM

#define UID_CANVAS_MAX_COMMANDS 256
#define UID_CANVAS_DEFAULT_COMMANDS \
    "[{\"kind\":\"line\",\"x\":20,\"y\":20,\"x2\":180,\"y2\":120,\"lineWidth\":2,\"color\":830396159}," \
    "{\"kind\":\"rectFill\",\"x\":48,\"y\":58,\"width\":96,\"height\":54,\"color\":3622436863}," \
    "{\"kind\":\"rect\",\"x\":48,\"y\":58,\"width\":96,\"height\":54,\"lineWidth\":1,\"color\":2662781439}," \
    "{\"kind\":\"circleFill\",\"x\":182,\"y\":86,\"radius\":24,\"color\":830396159}," \
    "{\"kind\":\"text\",\"x\":18,\"y\":126,\"width\":220,\"height\":28,\"text\":\"Canvas preview\",\"color\":877092351}]"

typedef struct uid_canvas_command {
    enum uid_canvas_kind kind;
    double coordinate[UID_CANVAS_COORD_COUNT];
    uint32_t color, flags;
    int has_color, has_flags, has_width;
    char *source, *text;
} uid_canvas_command;

typedef struct uid_canvas_commands {
    int count;
    uid_canvas_command items[UID_CANVAS_MAX_COMMANDS];
} uid_canvas_commands;

typedef struct uid_canvas_kind_info {
    const char *key, *label;
    unsigned coordinates;
} uid_canvas_kind_info;

typedef struct uid_canvas_target {
    int index;
    xui_vec2_t point;
} uid_canvas_target;

const uid_canvas_kind_info *uidCanvasKindInfo(enum uid_canvas_kind kind);
void uidCanvasCommandInit(uid_canvas_command *command, enum uid_canvas_kind kind);
void uidCanvasCommandClear(uid_canvas_command *command);
void uidCanvasCommandsClear(uid_canvas_commands *commands);
int uidCanvasCommandsRead(const char *json, uid_canvas_commands *out);
int uidCanvasCommandsWrite(const uid_canvas_commands *commands, char **out);
uint32_t uidCanvasCommandColor(const uid_document *document, uid_id node, const uid_canvas_command *command);
float uidCanvasCommandWidth(const uid_document *document, uid_id node, const uid_canvas_command *command);
uint32_t uidCanvasCommandFlags(const uid_canvas_command *command);
void uidCanvasCommandTranslate(uid_canvas_command *command, double dx, double dy);
typedef char *(*uid_canvas_asset_path)(const char *source, void *user);
int uidCanvasViewportPoint(xui_widget canvas, float x, float y, float zoom, xui_vec2_t *point);
int uidCanvasHitCommand(xui_widget canvas, const uid_document *document, uid_id node,
                       const uid_canvas_commands *commands, xui_vec2_t point, float zoom,
                       uid_canvas_asset_path resolve, void *user);
int uidCanvasReplay(xui_widget canvas, const uid_document *document, uid_id node,
                    const uid_canvas_commands *commands, float zoom, xui_font font,
                    uid_canvas_asset_path resolve, void *user);

#endif
