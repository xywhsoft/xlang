#include "uid_button.h"
#include "uid_internal.h"
#include "uid_layout.h"
#include <limits.h>

#define COUNT(A) ((int)(sizeof(A)/sizeof((A)[0])))
static const uid_choice semantics[]={{"默认",0},{"主要",1},{"危险",2}};
static const uid_choice orientations[]={{"文字左侧",0},{"文字右侧",1},{"文字上方",2},{"文字下方",3}};
static const uid_choice anchors[]={{"内容右上角",0},{"按钮右上角",1},{"图标右上角",2},{"文字右上角",3}};
static const uid_choice alignment[]={{"左对齐",272},{"居中",273},{"右对齐",274}};

static int validate_patches(const uid_document *doc,uid_id node,const uid_value *value,void *user)
{
    (void)doc; (void)node; (void)user;
    uid_button_patches patches;
    int result=uidButtonPatchesRead(value->text,&patches);
    uidButtonPatchesClear(&patches);
    return result;
}

#define COLOR(KEY,LABEL,GROUP,DEFAULT) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={UID_COLOR,DEFAULT,NULL},.flags=UID_MULTIEDIT,.maximum=UINT32_MAX}
#define NUMBER(KEY,LABEL,GROUP,DEFAULT,MIN,MAX) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={UID_NUMBER,DEFAULT,NULL},.flags=UID_MULTIEDIT,.minimum=MIN,.maximum=MAX}
#define BOOL(KEY,LABEL,GROUP,DEFAULT) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={UID_BOOL,DEFAULT,NULL},.flags=UID_MULTIEDIT,.maximum=1}
#define ENUM(KEY,LABEL,GROUP,DEFAULT,CHOICES) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={UID_NUMBER,DEFAULT,NULL}, \
     .flags=UID_MULTIEDIT,.maximum=UINT32_MAX,.choices=CHOICES,.choice_count=COUNT(CHOICES)}
#define FILE_PROP(KEY,LABEL,GROUP) \
    {.id=KEY,.name=LABEL,.category=GROUP,.description=LABEL,.initial={UID_STRING,0,""},.flags=UID_CUSTOM_EDITOR}
#define STATE_FILL(KEY,LABEL,DEFAULT) COLOR(KEY,LABEL "填充","状态外观",DEFAULT)
#define STATE_BORDER(STATE,LABEL,FILL,DEFAULT,WIDTH,LINE,BORDER,COLOR_VALUE) \
    NUMBER(WIDTH,LABEL "边宽","状态边框",LINE,0,256),COLOR(BORDER,LABEL "边框","状态边框",COLOR_VALUE),

static const uid_property_desc properties[]={
    {.id="event.onClick",.name="旧版点击消息",.category="按钮行为",.description="没有绑定点击处理函数时输出此消息。",
     .initial={UID_STRING,0,""}},
    BOOL("behavior.selectable","点击可切换选中状态","按钮行为",0),
    BOOL("behavior.selected","初始选中","按钮行为",0),
    ENUM("behavior.semantic","按钮语义","按钮行为",0,semantics),
    COLOR("appearance.textColor","文字颜色","按钮文字",0x233246FFu),
    COLOR("appearance.disabledTextColor","禁用时文字颜色","按钮文字",0x8C9AAFFFu),
    ENUM("text.flags","文字对齐","按钮文字",273,alignment),
    STATE_FILL("appearance.normalColor","普通",0xF8FBFFFFu),
    STATE_FILL("appearance.hoverColor","悬停",0xEAF3FFFFu),
    STATE_FILL("appearance.activeColor","按下",0xD9EAFEFFu),
    STATE_FILL("appearance.disabledColor","禁用",0xEEF2F7FFu),
    STATE_FILL("appearance.checkedColor","选中",0xD9EAFEFFu),
    UID_BUTTON_STATES_FIELDS(STATE_BORDER)
    {.id="data.statePatches",.name="编辑状态贴图",.category="状态外观",.description="为六种按钮状态设置贴图、裁剪和固定边。",
     .initial={UID_ARRAY,0,"[]"},.flags=UID_CUSTOM_EDITOR,.validate=validate_patches},
    FILE_PROP("data.iconSource","编辑图标","按钮图标"),
    COLOR("appearance.iconColor","图标着色","按钮图标",0x233246FFu),
    ENUM("behavior.iconPlacement","图标位置","按钮图标",0,orientations),
    NUMBER("metrics.iconSize","图标尺寸","按钮图标",16,0,4096),
    NUMBER("metrics.iconGap","图标与文字间距","按钮图标",6,0,4096),
    NUMBER("icon.x","图标裁剪 X","按钮图标",0,0,32768),
    NUMBER("icon.y","图标裁剪 Y","按钮图标",0,0,32768),
    NUMBER("icon.w","图标裁剪宽度","按钮图标",0,0,32768),
    NUMBER("icon.h","图标裁剪高度","按钮图标",0,0,32768),
    BOOL("badge.visible","显示徽标","按钮徽标",0),
    ENUM("badge.anchor","徽标锚点","按钮徽标",0,anchors),
    NUMBER("badge.offsetX","徽标水平偏移","按钮徽标",0,-4096,4096),
    NUMBER("badge.offsetY","徽标垂直偏移","按钮徽标",0,-4096,4096),
    NUMBER("metrics.badgeSize","徽标大小","按钮徽标",12,0,4096),
    FILE_PROP("data.badgeSource","编辑徽标图片","按钮徽标"),
    NUMBER("badge.sourceX","徽标裁剪 X","按钮徽标",0,0,32768),
    NUMBER("badge.sourceY","徽标裁剪 Y","按钮徽标",0,0,32768),
    NUMBER("badge.sourceW","徽标裁剪宽度","按钮徽标",0,0,32768),
    NUMBER("badge.sourceH","徽标裁剪高度","按钮徽标",0,0,32768)
};
#undef STATE_BORDER
#undef STATE_FILL
#undef FILE_PROP
#undef COLOR
#undef NUMBER
#undef BOOL
#undef ENUM

const uid_property_desc *uidButtonProperties(int *count)
{
    *count=COUNT(properties);
    return properties;
}

int uidButtonIsProperty(const char *key)
{
    for (int i=0;i<COUNT(properties);++i) if (!strcmp(key,properties[i].id)) return 1;
    return 0;
}

static const uid_button_visual visuals[]={
#define ROW(STATE,LABEL,FILL,DEFAULT,WIDTH,LINE,BORDER,COLOR_VALUE) {STATE,LABEL,FILL,WIDTH,BORDER},
    UID_BUTTON_STATES_FIELDS(ROW)
#undef ROW
};

const uid_button_visual *uidButtonVisuals(void) { return visuals; }

int uidButtonVisualAuthored(const uid_document *doc,uid_id node,const uid_button_visual *v)
{
    return uidLayoutHas(doc,node,v->fill) || uidLayoutHas(doc,node,v->width) || uidLayoutHas(doc,node,v->border);
}

int uidButtonPatchIndex(uint32_t state)
{
    for (int i=0;i<UID_BUTTON_STATES;++i) if (visuals[i].state==state) return i;
    return -1;
}

uid_button_patch uidButtonPatchDefault(void)
{
    return (uid_button_patch){.slice={4,4,4,4},.color=0xFFFFFFFFu};
}

void uidButtonPatchesClear(uid_button_patches *set)
{
    for (int i=0;i<UID_BUTTON_STATES;++i) {
        free(set->items[i].source);
        set->items[i]=uidButtonPatchDefault();
    }
}

int uidButtonPatchesGet(const uid_document *doc,uid_id node,uid_button_patches *set)
{
    uid_value value;
    *set=(uid_button_patches){0};
    int result=uidGetProperty(doc,node,"data.statePatches",&value);
    return result ? result : uidButtonPatchesRead(value.text,set);
}

xui_rect_t uidButtonSourceRect(const double crop[4])
{
    int width=(int)lround(crop[2]),height=(int)lround(crop[3]);
    return width>0 && height>0 ? (xui_rect_t){(int)lround(crop[0]),(int)lround(crop[1]),width,height} : (xui_rect_t){0};
}

xui_nine_patch_t uidButtonNativePatch(const uid_button_patch *row,xui_surface surface)
{
    return (xui_nine_patch_t){.iSize=sizeof(xui_nine_patch_t),.pSurface=surface,.tSrc=uidButtonSourceRect(row->crop),
        .tSlice={(int)lround(row->slice[0]),(int)lround(row->slice[1]),
                 (int)lround(row->slice[2]),(int)lround(row->slice[3])},.iMode=row->mode,.iColor=row->color};
}

int uidButtonSelection(const uid_document *doc,uid_id node,int *selectable,int *selected)
{
    if (!uidLayoutHas(doc,node,"behavior.selectable") && !uidLayoutHas(doc,node,"behavior.selected")) return 0;
    *selected=uid_num(doc,node,"behavior.selected",0)!=0;
    *selectable=uidLayoutHas(doc,node,"behavior.selectable") ? uid_num(doc,node,"behavior.selectable",0)!=0 : *selected;
    return 1;
}

#define TRY(CALL) do { int result_=(CALL); if (result_) return result_; } while (0)
int uidButtonApply(xui_widget widget,const uid_document *doc,uid_id node,float zoom)
{
#define N(KEY,DEFAULT) uid_num(doc,node,KEY,DEFAULT)
#define HAS(KEY) uidLayoutHas(doc,node,KEY)
    int selectable,selected;
    if (uidButtonSelection(doc,node,&selectable,&selected)) {
        TRY(xuiButtonSetSelectable(widget,selectable));
        if (selectable) TRY(xuiButtonSetSelected(widget,selected));
    }
    if (HAS("behavior.semantic")) {
        TRY(xuiButtonSetSemantic(widget,(int)N("behavior.semantic",0)));
        TRY(xuiButtonSetTextColor(widget,(uint32_t)N("textColor",0x233246FFu)));
    }
    if (HAS("appearance.disabledTextColor")) TRY(xuiButtonSetDisabledTextColor(widget,(uint32_t)N("appearance.disabledTextColor",0x8C9AAFFFu)));
    if (HAS("text.flags")) TRY(xuiButtonSetTextFlags(widget,(uint32_t)N("text.flags",273)));
    for (int i=0;i<UID_BUTTON_STATES;++i) {
        const uid_button_visual *v=&visuals[i];
        if (!uidButtonVisualAuthored(doc,node,v)) continue;
        uint32_t fill,border;
        float width;
        TRY(xuiButtonGetStateVisual(widget,v->state,&fill,&width,&border));
        if (HAS(v->fill)) fill=(uint32_t)N(v->fill,fill);
        if (HAS(v->width)) width=(float)N(v->width,width)*zoom;
        if (HAS(v->border)) border=(uint32_t)N(v->border,border);
        TRY(xuiButtonSetStateVisual(widget,v->state,fill,width,border));
    }
    if (HAS("appearance.iconColor")) TRY(xuiButtonSetIconColor(widget,(uint32_t)N("appearance.iconColor",0x233246FFu)));
    if (HAS("behavior.iconPlacement") || HAS("metrics.iconSize") || HAS("metrics.iconGap"))
        TRY(xuiButtonSetIconLayout(widget,(int)N("behavior.iconPlacement",0),
            (float)N("metrics.iconSize",16)*zoom,(float)N("metrics.iconGap",6)*zoom));
    if (HAS("badge.visible")) TRY(xuiButtonSetBadgeVisible(widget,N("badge.visible",0)!=0));
    if (HAS("badge.anchor")) TRY(xuiButtonSetBadgeAnchor(widget,(int)N("badge.anchor",0)));
    if (HAS("badge.offsetX") || HAS("badge.offsetY"))
        TRY(xuiButtonSetBadgeOffset(widget,(float)N("badge.offsetX",0)*zoom,(float)N("badge.offsetY",0)*zoom));
    if (HAS("metrics.badgeSize")) TRY(xuiButtonSetBadgeSize(widget,(float)N("metrics.badgeSize",12)*zoom));
#undef HAS
#undef N
    return UID_OK;
}
#undef TRY
