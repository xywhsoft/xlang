#include "uid_markdown.h"
#include "uid_internal.h"
#include <math.h>
#include <string.h>

int uidMarkdownKind(const char *type)
{
    if (!strcmp(type,"xui.documentView")) return UID_MARKDOWN_VIEW;
    if (!strcmp(type,"xui.documentEditor")) return UID_MARKDOWN_EDITOR;
    return 0;
}

uid_markdown uidMarkdownGet(const uid_document *doc,uid_id id,int kind)
{
    return (uid_markdown){.text=uid_text(doc,id,"data.markdown",UID_MARKDOWN_INITIAL),
        .mode=(uint32_t)uid_num(doc,id,"behavior.displayMode",kind==UID_MARKDOWN_EDITOR ? XUI_DOC_LIVE_MARKDOWN : XUI_DOC_VISUAL),
        .zoom=uid_num(doc,id,"value.documentZoom",1),
        .read_only=kind==UID_MARKDOWN_EDITOR && uid_num(doc,id,"behavior.readonly",0)!=0};
}

int uidMarkdownCreate(xui_context context,xui_font font,int kind,const uid_markdown *settings,double canvas_zoom,xui_widget *out)
{
    *out=NULL;
    const xui_doc_desc_t document_desc={.iSize=sizeof(document_desc),.iProfile=XUI_DOCUMENT_MARKDOWN};
    xui_document document=NULL;
    int result=xuiDocumentCreate(&document_desc,&document);
    if (result) return result;
    result=xuiDocumentLoadMarkdown(document,settings->text,strlen(settings->text));
    if (!result) {
        float zoom=(float)fmin(UID_MARKDOWN_ZOOM_MAX,fmax(UID_MARKDOWN_ZOOM_MIN,settings->zoom*canvas_zoom));
        const xui_doc_editor_desc_t desc={.iSize=sizeof(desc),.tView={
            .iSize=sizeof(xui_doc_view_desc_t),.pDocument=document,
            .tRenderer={.iSize=sizeof(xui_doc_renderer_desc_t),.fZoom=zoom,.tFonts={.normal=font}}},
            .iMode=settings->mode,.bReadOnly=settings->read_only};
        result=kind==UID_MARKDOWN_EDITOR ? xuiDocumentEditorCreate(context,&desc,out)
                                         : xuiDocumentViewCreate(context,&desc.tView,out);
        if (!result && kind==UID_MARKDOWN_VIEW) result=xuiDocumentViewSetMode(*out,settings->mode);
    }
    xuiDocumentRelease(document);
    if (result && *out) {
        (void)xuiWidgetDestroy(*out);
        *out=NULL;
    }
    return result;
}
