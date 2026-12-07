#ifndef UID_MARKDOWN_H
#define UID_MARKDOWN_H

#include "uidesign.h"
#include "xui_document_ui.h"

#define UID_MARKDOWN_INITIAL "# Document\n\nEdit the **Markdown** property to set the initial content.\n\n- First item\n- Second item\n"
#define UID_MARKDOWN_ZOOM_MIN 0.1
#define UID_MARKDOWN_ZOOM_MAX 10.0

enum { UID_MARKDOWN_VIEW=1, UID_MARKDOWN_EDITOR };

typedef struct uid_markdown {
    const char *text;
    uint32_t mode;
    double zoom;
    int read_only;
} uid_markdown;

int uidMarkdownKind(const char *type);
uid_markdown uidMarkdownGet(const uid_document *doc,uid_id id,int kind);
int uidMarkdownCreate(xui_context context,xui_font font,int kind,const uid_markdown *settings,double canvas_zoom,xui_widget *out);

#endif
