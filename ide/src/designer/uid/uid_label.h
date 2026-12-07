#ifndef UID_LABEL_H
#define UID_LABEL_H

#include "uidesign.h"
#include <xui.h>

#define UID_LABEL_DEFAULT_FLAGS (XUI_TEXT_ALIGN_LEFT|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP)
#define UID_LABEL_COLORS(F) \
    F(TextColor,"appearance.textColor","textColor","文字颜色","text.color",0x233246FFu) \
    F(DisabledTextColor,"appearance.disabledTextColor","appearance.disabledTextColor","禁用文字颜色","text.disabled_color",0x8C9AAFFFu)
#define UID_LABEL_CHOICES(F) \
    F(TextFlags,"text.flags","文字对齐","text.flags",UID_LABEL_DEFAULT_FLAGS,alignment,uint) \
    F(WrapMode,"text.wrapMode","换行方式","text.wrap",XUI_TEXT_WRAP_NONE,wrap,int)
#define UID_LABEL_GAPS(F) \
    F(LineGap,"text.lineGap","行距","text.line_gap") \
    F(ParagraphGap,"text.paragraphGap","段距","text.paragraph_gap")
#define UID_LABEL_INLINE_LIMIT 7

const uid_property_desc *uidLabelProperties(int *count);
int uidLabelApply(xui_widget,const uid_document *,uid_id,float zoom);
int uidLabelPreviewStyles(const uid_document *,uid_id,float zoom,xui_style_property_t *);

#endif
