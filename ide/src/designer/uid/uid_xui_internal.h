#ifndef UID_XUI_INTERNAL_H
#define UID_XUI_INTERNAL_H
#include "uid_internal.h"
#include "uidesign_xui.h"
#include "uid_menu.h"
#include "uid_toast.h"
#include "uid_file_dialog.h"
typedef struct uid_instance {
    struct uid_preview *scene;
    uid_id id;
    xui_widget widget;
    xui_font designed_font, owned_font;
    struct uid_table_preview *table;
    xui_surface *tab_icons;
    xui_surface *toolbar_icons;
    uid_menu_popups *menu_popups;
    xui_widget menu;
    xui_widget popup_anchor;
    xui_msgtip msgtip;
    xui_msgbox msgbox;
    xui_file_dialog file_dialog;
    uid_file_data *file_data;
    xui_toast toast;
    uid_toast_queue *toast_queue;
    xui_surface artwork[2];
    xui_surface *extra_artwork;
    int extra_artwork_count;
    int floating_window;
} uid_instance;
struct uid_preview {
    uid_context *context;
    const uid_document *document;
    uid_snapshot *snapshot;
    xui_context xui;
    xui_widget root;
    xui_font font;
    uid_runtime_host host;
    uid_instance items[UID_MAX_NODES];
    int count, design;
    float zoom;
};
const uid_xui_adapter *uid_adapter(const uid_context *, const char *);
xui_widget uid_scroll_frame(xui_widget widget);
typedef struct uid_layout_hosts {
    xui_widget owner, content;
    xui_widget (*child_at)(xui_widget, int);
    int count;
} uid_layout_hosts;
uid_layout_hosts uidXuiLayoutHosts(xui_widget, const char *type);
xui_widget uidXuiLayoutHostAt(const uid_layout_hosts *, int);
enum { UID_SCENE_DESIGN=1, UID_SCENE_SHOW_HIDDEN=2, UID_SCENE_ENABLE_DISABLED=4 };
int uid_scene_create(uid_context *, const uid_document *, xui_context, xui_widget, xui_font,
                     const uid_runtime_host *, int, float, uid_preview **);
int uid_scene_open_pickers(uid_preview *);
void uid_scene_destroy(uid_preview *);
xui_widget uid_scene_common_widget(const uid_preview *,uid_id);
xui_msgbox uid_scene_msgbox(const uid_preview *,uid_id);
#endif
