#ifndef UID_SECTION_FIELDS_H
#define UID_SECTION_FIELDS_H

#include "uidesign.h"
#include "xui.h"
#include <string.h>

xui_rect_t uidTabIconSource(const uid_section *page);

typedef struct uid_window_host {
    uid_id owner;
    int kind, index, first, limit;
    int dock_id;
} uid_window_host;

/* A floating Window uses its authored slot to measure its startup position. */
static inline int uidWindowHostPath(const uid_document *document, uid_id id,
                                   uid_window_host hosts[UID_MAX_NODES], int *count) {
    uid_node_info node;
    *count=0;
    int result=uidNodeGet(document,id,&node);
    while (result==UID_OK && node.parent) {
        uid_node_info owner;
        result=uidNodeGet(document,node.parent,&owner);
        if (result) return result;
        int kind=uidSectionKind(owner.type);
        if (kind) {
            uid_sections sections;
            result=uidSectionsGet(document,owner.id,kind,&sections);
            if (result) return result;
            int index=uidSectionIndex(&sections,uidSectionSlotId(node.slot)), limit=sections.count;
            uidSectionsClear(&sections);
            if (index<0 || *count==UID_MAX_NODES) return UID_INVALID;
            uid_value mode;
            int multiple=kind==UID_SECTION_ACCORDION &&
                (uidGetProperty(document,owner.id,"behavior.mode",&mode)!=UID_OK || mode.number!=XUI_ACCORDION_MODE_SINGLE);
            hosts[(*count)++]=(uid_window_host){
                .owner=owner.id,.kind=kind,.index=index,
                .first=multiple ? index : 0,.limit=multiple ? index+1 : limit
            };
        } else if (!strcmp(owner.type,"xui.dockPanel")) {
            int dock_id=uidDockSlotId(node.slot);
            if (!dock_id || *count==UID_MAX_NODES) return UID_INVALID;
            uid_value value;
            uid_dock_windows windows;
            result=uidGetProperty(document,owner.id,"windows",&value);
            if (!result) result=uidDockWindowsRead(value.text,&windows);
            if (result) return result;
            int index=uidDockWindowIndex(&windows,dock_id);
            uidDockWindowsClear(&windows);
            if (index<0) return UID_INVALID;
            hosts[(*count)++]=(uid_window_host){.owner=owner.id,.index=index,.dock_id=dock_id};
        }
        node=owner;
    }
    return result;
}

#define UID_TABS_METRICS(F) \
    F("metrics.tabWidth","页签宽度",92,1,4096) \
    F("metrics.tabHeight","页签高度",30,1,4096)
#define UID_ACCORDION_METRICS(F) \
    F("metrics.headerHeight","标题高度",28,1,4096) \
    F("metrics.spacing","分组间距",4,0,4096) \
    F("metrics.contentPadding","内容边距",8,0,4096)

#define UID_TABS_COLORS(F) \
    F("appearance.backgroundColor","背景",0xFFFFFFFFu) \
    F("appearance.tabColor","页签背景",0xEAF1F8FFu) \
    F("appearance.hoverColor","悬停背景",0xF4F9FFFFu) \
    F("appearance.activeColor","活动页背景",0xFFFFFFFFu) \
    F("appearance.focusColor","焦点",0x5B9BE8FFu) \
    F("appearance.disabledColor","禁用背景",0xEEF2F7FFu) \
    F("appearance.textColor","页签文字",0x233246FFu) \
    F("appearance.activeTextColor","活动页文字",0x1F5FA8FFu)
#define UID_TABS_FRAME_COLORS(F) \
    F("appearance.borderColor","边框",0x9EB6D1FFu) \
    F("appearance.clientColor","内容背景",0xFFFFFFFFu)
#define UID_ACCORDION_COLORS(F) \
    F("appearance.backgroundColor","背景",0xFFFFFFFFu) \
    F("appearance.headerColor","标题背景",0xEAF1F8FFu) \
    F("appearance.hoverColor","悬停背景",0xF4F9FFFFu) \
    F("appearance.expandedColor","展开标题背景",0xD9EAFEFFu) \
    F("appearance.contentColor","内容背景",0xFFFFFFFFu) \
    F("appearance.borderColor","边框",0x9EB6D1FFu) \
    F("appearance.textColor","标题文字",0x233246FFu) \
    F("appearance.activeTextColor","展开标题文字",0x1F5FA8FFu) \
    F("appearance.disabledTextColor","禁用文字",0x8C9AAFFFu)

#endif
