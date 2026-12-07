#include "uid_message.h"
#include "uid_internal.h"
#include "app_xrt.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

const char *const uidMessageKeys[3]={"data.messages","data.importText","data.sourcePath"};

void uidMessageRowClear(xui_message_node_t *row)
{
    free((char*)row->sId);
    free((char*)row->sSender);
    free((char*)row->sTime);
    free((char*)row->sText);
    *row=(xui_message_node_t){0};
}

void uidMessagesClear(uid_messages *messages)
{
    for (int i=0;i<messages->count;++i) uidMessageRowClear(&messages->rows[i]);
    messages->count=0;
}

int uidMessageRowSet(xui_message_node_t *row,const char *id,const char *sender,const char *time,const char *text)
{
    if (!id || !sender || !time || !text) return UID_INVALID;
    if (strlen(id)>UID_MAX_TEXT || strlen(sender)>UID_MAX_TEXT || strlen(time)>UID_MAX_TEXT || strlen(text)>UID_MAX_TEXT)
        return UID_LIMIT;
    xui_message_node_t copy={.iSize=sizeof(copy),.iType=row->iType,.iFlags=row->iFlags,
        .sId=uid_dup(id),.sSender=uid_dup(sender),.sTime=uid_dup(time),.sText=uid_dup(text)};
    if (!copy.sId || !copy.sSender || !copy.sTime || !copy.sText) {
        uidMessageRowClear(&copy);
        return UID_ERROR;
    }
    uidMessageRowClear(row);
    *row=copy;
    return UID_OK;
}

int uidMessagesGet(const uid_document *document,uid_id id,uid_messages *rows)
{
    *rows=(uid_messages){0};
    uid_value value;
    int result=uidGetProperty(document,id,"data.messages",&value);
    return result ? result : uidMessagesRead(value.text,rows);
}

int uidMessageImportFile(xui_widget widget,const char *path)
{
    if (!xrtFileExists(path)) return XUI_ERROR_FILE_NOT_FOUND;
    size_t size=0;
    unsigned char *bytes=xrtFileReadAllLimit(path,INT_MAX-1u,&size);
    if (!bytes) return XUI_ERROR;
    const unsigned char *text=bytes;
    if (size>=3 && !memcmp(text,"\xef\xbb\xbf",3)) text+=3;
    int result=memchr(bytes,0,size) ? XUI_ERROR_INVALID_ARGUMENT : xuiMessageListImportText(widget,(const char*)text);
    xrtFree(bytes);
    return result;
}

int uidMessageCreate(xui_context context,xui_font font,xui_widget *out)
{
    const xui_message_list_desc_t desc={.iSize=sizeof(desc),.pFont=font,.bAutoScroll=0};
    return xuiMessageListCreate(context,out,&desc);
}

int uidMessageStyle(xui_widget widget,const uid_document *document,uid_id id,float zoom)
{
#define METRIC(FIELD,KEY,LABEL,DEFAULT) .FIELD=(float)fmin(uid_num(document,id,KEY,DEFAULT)*zoom,XUI_LAYOUT_UNBOUNDED),
    const xui_message_list_metrics_t metrics={.iSize=sizeof(metrics),UID_MESSAGE_METRICS(METRIC)};
#undef METRIC
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) .FIELD=(uint32_t)uid_num(document,id,KEY,DEFAULT),
    const xui_message_list_colors_t colors={UID_MESSAGE_COLORS(COLOR)};
#undef COLOR
    int result=xuiMessageListSetMetrics(widget,&metrics);
    if (!result) result=xuiMessageListSetColors(widget,&colors);
    if (result) return result;
#define COLOR(FIELD,KEY,LABEL,STYLE,DEFAULT) {.iSize=sizeof(xui_style_property_t),.sName=STYLE, \
        .tValue={.iSize=sizeof(xui_style_value_t),.iType=XUI_STYLE_VALUE_COLOR,.iColor=colors.FIELD}},
    const xui_style_property_t properties[]={UID_MESSAGE_COLORS(COLOR)};
#undef COLOR
    return xuiWidgetSetInlineStyle(widget,properties,sizeof(properties)/sizeof(*properties));
}
