#include "ui/form_file_dialog_view.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "ui/form_file_formats.h"
#include "designer/uid/uid_file_dialog.h"
#include "platform/path.h"
#include <stdlib.h>
#include <string.h>

enum { ADD, REMOVE, UP, DOWN, MARK, CLEAR_MARK, BROWSE, FORMAT_ADD, FORMAT_REMOVE, CANCEL, APPLY, ACTIONS };
enum { PREVIEW, LIST, TEXT, DETAIL, SIZE, MODIFIED, SELECTED, ENABLED, FORMATS, PATTERN, PRESET, STATUS, FIELDS };

struct xide_form_file_dialog_view {
    xide_app *app;
    uid_document *model;
    uid_id node;
    uint64_t modelId, revision;
    uid_file_data data;
    char *directory,*initialRows;
    int initialMarked;
    xui_file_dialog picker;
    xui_widget window, fields[FIELDS], actions[ACTIONS];
    int part, index, marked, syncing, reveal, format, revealFormat;
};

static const char *const captionLabels[]={"确认按钮","取消按钮","上一级按钮","刷新按钮","路径标签","文件名标签","文件夹标签","文件类型标签"};

static uid_file_rows *editedRows(xide_form_file_dialog_view *view)
{
    return &view->data.parts[view->part];
}

static void status(xide_form_file_dialog_view *view,const char *message)
{
    (void)xuiLabelSetText(view->fields[STATUS],message);
    xgeRenderRequest();
}

static void showRows(xide_form_file_dialog_view *view)
{
    const uid_file_rows *rows=editedRows(view);
    const char *names[UID_FILE_DIALOG_LIMIT];
    for (int i=0;i<rows->count;++i)
        names[i]=view->part==UID_FILE_CAPTIONS ? captionLabels[i] : rows->items[i].text;
    int syncing=view->syncing;
    view->syncing=1;
    (void)xuiListViewSetItems(view->fields[LIST],names,rows->count);
    (void)xuiListViewSetSelected(view->fields[LIST],view->index);
    view->syncing=syncing;
    view->reveal=view->index+1;
}

typedef struct file_dialog_formats {
    char text[UID_MAX_TEXT+1];
    const char *items[(UID_MAX_TEXT+1)/2];
    int count;
} file_dialog_formats;

static int filterSeparator(unsigned char c)
{
    return c=='|' || xideFileFormatSeparator(c);
}

static void splitFormats(file_dialog_formats *formats,const char *spec)
{
    formats->count=0;
    size_t length=spec ? strlen(spec) : 0;
    if (!length || length>UID_MAX_TEXT) return;
    memcpy(formats->text,spec,length+1);
    char *next=formats->text,*end=next+length;
    while (next<end) {
        while (next<end && filterSeparator((unsigned char)*next)) ++next;
        if (next==end) break;
        formats->items[formats->count++]=next;
        while (next<end && !filterSeparator((unsigned char)*next)) ++next;
        if (next<end) *next++=0;
    }
}

static void showFormats(xide_form_file_dialog_view *view,int selected)
{
    file_dialog_formats formats;
    uid_file_row *row=view->index>=0 ? &editedRows(view)->items[view->index] : NULL;
    splitFormats(&formats,row ? row->detail : NULL);
    int syncing=view->syncing;
    view->syncing=1;
    int ready=xuiListViewSetItems(view->fields[FORMATS],formats.items,formats.count)==XUI_OK;
    int count=ready ? formats.count : 0;
    view->format=count ? (selected<count ? selected : count-1) : -1;
    view->revealFormat=view->format+1;
    (void)xuiListViewSetSelected(view->fields[FORMATS],view->format);
    (void)xuiInputSetText(view->fields[PATTERN],view->format>=0 ? formats.items[view->format] : "");
    (void)xuiWidgetSetEnabled(view->fields[FORMATS],count>0);
    (void)xuiWidgetSetEnabled(view->fields[PATTERN],count>0);
    (void)xuiWidgetSetEnabled(view->fields[PRESET],ready && row);
    (void)xuiWidgetSetEnabled(view->actions[FORMAT_ADD],ready && row);
    (void)xuiWidgetSetEnabled(view->actions[FORMAT_REMOVE],count>1);
    view->syncing=syncing;
}

static int writeFormat(xide_form_file_dialog_view *view,int index,const char *pattern)
{
    uid_file_row *row=&editedRows(view)->items[view->index];
    file_dialog_formats formats;
    splitFormats(&formats,row->detail);
    if (index<0 || index>formats.count || (!pattern && (formats.count<2 || index==formats.count))) return 0;
    if (pattern && index<formats.count && !strcmp(pattern,formats.items[index])) return 1;
    if (pattern) {
        const unsigned char *end=(const unsigned char*)pattern;
        while (*end && !filterSeparator(*end)) ++end;
        if (!*pattern || *end) {
            status(view,"每个条目填写一种匹配格式。");
            return 0;
        }
    }
    char spec[UID_MAX_TEXT+1];
    size_t used=0;
    int count=formats.count+(index==formats.count);
    for (int i=0;i<count;++i) {
        const char *item=i==index ? pattern : formats.items[i];
        if (!item) continue;
        size_t length=strlen(item);
        if (used+length+(used!=0)>UID_MAX_TEXT) {
            status(view,"匹配格式过长，请缩短或删除部分条目。");
            return 0;
        }
        if (used) spec[used++]=';';
        memcpy(spec+used,item,length);
        used+=length;
    }
    spec[used]=0;
    char *next=_strdup(spec);
    if (!next) {
        status(view,"无法暂存匹配格式。");
        return 0;
    }
    free(row->detail);
    row->detail=next;
    showFormats(view,index);
    status(view,"");
    return 1;
}

static void selectFormat(xui_widget widget,int index,void *user)
{
    xide_form_file_dialog_view *view=user;
    if (view->syncing || index<0 || index==view->format) return;
    if (writeFormat(view,view->format,xuiInputGetText(view->fields[PATTERN]))) {
        showFormats(view,index);
        status(view,"");
    } else {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->format);
        view->syncing=0;
    }
}

static int collect(xide_form_file_dialog_view *view)
{
    if (view->index<0) return 1;
    const char *name=xuiInputGetText(view->fields[TEXT]);
    if (view->part!=UID_FILE_CAPTIONS && !*name) {
        status(view,"请填写名称。");
        return 0;
    }
    uid_file_row *current=&editedRows(view)->items[view->index];
    if (view->part==UID_FILE_FILTERS) {
        int renamed=strcmp(current->text,name)!=0;
        char *next=renamed && strlen(name)<=UID_MAX_TEXT ? _strdup(name) : NULL;
        if (renamed && !next) {
            status(view,"无法暂存该条目。");
            return 0;
        }
        if (view->format>=0 && !writeFormat(view,view->format,xuiInputGetText(view->fields[PATTERN]))) {
            free(next);
            return 0;
        }
        if (next) {
            free(current->text);
            current->text=next;
            showRows(view);
        }
        return 1;
    }
    const char *detail=NULL;
    if (view->fields[DETAIL])
        detail=view->part==UID_FILE_ENTRIES ? xuiComboBoxGetText(view->fields[DETAIL]) : xuiInputGetText(view->fields[DETAIL]);
    const char *size=view->fields[SIZE] ? xuiInputGetText(view->fields[SIZE]) : NULL;
    const char *modified=view->fields[MODIFIED] ? xuiInputGetText(view->fields[MODIFIED]) : NULL;
    uid_file_row row={.enabled=1};
    char **fields[]={&row.text,&row.detail,&row.size,&row.modified};
    const char *values[]={name,detail,size,modified};
    for (int i=0;i<4;++i) {
        if (!values[i] || !*values[i]) continue;
        if (strlen(values[i])<=UID_MAX_TEXT && (*fields[i]=_strdup(values[i]))) continue;
        uidFileRowClear(&row);
        status(view,"无法暂存该条目。");
        return 0;
    }
    if (view->fields[SELECTED]) row.selected=xuiCheckBoxGetChecked(view->fields[SELECTED]);
    if (view->fields[ENABLED]) row.enabled=xuiCheckBoxGetChecked(view->fields[ENABLED]);
    uidFileRowClear(current);
    *current=row;
    return 1;
}

static void invalidatePreview(xide_form_file_dialog_view *view)
{
    (void)xuiWidgetInvalidate(view->fields[PREVIEW],XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER);
    status(view,view->part==UID_FILE_ROOTS || view->part==UID_FILE_ENTRIES ? "这些示例条目用于设计预览。" : "");
}

static uid_file_dialog_style previewStyle(const xide_form_file_dialog_view *view)
{
    uid_file_dialog_style style=uidFileDialogStyle(view->model,view->node);
    if (view->part==UID_FILE_FILTERS) style.selectedFilter=view->marked;
    if (view->part==UID_FILE_ENTRIES) style.hoverEntry=view->marked;
    if (view->part==UID_FILE_ROOTS) style.showRoots=1;
    return style;
}

static int paint(xui_widget widget,xui_draw_context draw,uint32_t state,void *user)
{
    (void)state;
    xide_form_file_dialog_view *view=user;
    if (!view->model) return XUI_OK;
    uid_file_dialog_style style=previewStyle(view);
    return uidFileDialogPaint(widget,draw,view->app->uiFont,&style,&view->data);
}

static void showSelection(xide_form_file_dialog_view *view)
{
    uid_file_rows *rows=editedRows(view);
    view->syncing=1;
    showRows(view);
    uid_file_row *row=view->index>=0 ? &rows->items[view->index] : NULL;
    for (int i=TEXT;i<=ENABLED;++i)
        if (view->fields[i]) (void)xuiWidgetSetEnabled(view->fields[i],row!=NULL);
    for (int i=ADD;i<=BROWSE;++i) {
        if (!view->actions[i]) continue;
        int enabled=row!=NULL;
        if (i==ADD) enabled=rows->count<UID_FILE_DIALOG_LIMIT;
        else if (i==UP) enabled=view->index>0;
        else if (i==DOWN) enabled=row && view->index+1<rows->count;
        else if (i==CLEAR_MARK) enabled=view->marked>=0;
        (void)xuiWidgetSetEnabled(view->actions[i],enabled);
    }
    const char *text=row && row->text ? row->text : "";
    (void)xuiInputSetText(view->fields[TEXT],text);
    if (view->part==UID_FILE_CAPTIONS && row) {
        uid_file_data defaults={0};
        int mode=uidFileDialogStyle(view->model,view->node).mode;
        (void)xuiInputSetPlaceholder(view->fields[TEXT],uidFileDialogCaption(&defaults,view->index,mode));
    }
    const char *detail=row && row->detail ? row->detail : "";
    if (view->part==UID_FILE_ENTRIES) (void)xuiComboBoxSetText(view->fields[DETAIL],*detail ? detail : "file");
    else if (view->fields[DETAIL]) (void)xuiInputSetText(view->fields[DETAIL],detail);
    if (view->fields[SIZE]) (void)xuiInputSetText(view->fields[SIZE],row && row->size ? row->size : "");
    if (view->fields[MODIFIED]) (void)xuiInputSetText(view->fields[MODIFIED],row && row->modified ? row->modified : "");
    if (view->fields[SELECTED]) (void)xuiCheckBoxSetChecked(view->fields[SELECTED],row && row->selected);
    if (view->fields[ENABLED]) (void)xuiCheckBoxSetChecked(view->fields[ENABLED],row && row->enabled);
    if (view->part==UID_FILE_FILTERS) showFormats(view,0);
    view->syncing=0;
    invalidatePreview(view);
}

static void selectItem(xui_widget widget,int index,void *user)
{
    xide_form_file_dialog_view *view=user;
    if (view->syncing || index==view->index || index<0 || index>=editedRows(view)->count) return;
    if (collect(view)) {
        view->index=index;
        showSelection(view);
    } else {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->index);
        view->syncing=0;
    }
}

static int previewEvent(xui_widget widget,const xui_event_t *event,void *user)
{
    xide_form_file_dialog_view *view=user;
    if (event->iButton!=XUI_POINTER_BUTTON_LEFT || !view->model) return XUI_OK;
    uid_file_dialog_style style=previewStyle(view);
    xui_rect_t world=xuiWidgetGetWorldRect(widget);
    int part,index;
    if (uidFileDialogHit(xuiWidgetGetContentRect(widget),&style,&view->data,event->fX-world.fX,event->fY-world.fY,
                        &part,&index) && part==view->part) {
        selectItem(view->fields[LIST],index,view);
        return XUI_EVENT_DISPATCH_STOP;
    }
    return XUI_OK;
}

static void edited(xui_widget widget,const char *text,void *user)
{
    (void)widget;
    (void)text;
    xide_form_file_dialog_view *view=user;
    if (!view->syncing && collect(view)) invalidatePreview(view);
}

static void changedKind(xui_widget widget,int index,int value,void *user)
{
    (void)index;
    (void)value;
    edited(widget,NULL,user);
}

static void toggled(xui_widget widget,int state,void *user)
{
    (void)state;
    edited(widget,NULL,user);
}

static void picked(xide_app *app,const char *path,void *user)
{
    (void)app;
    xide_form_file_dialog_view *view=user;
    view->picker=NULL;
    if (!path) return;
    (void)xuiInputSetText(view->fields[DETAIL],path);
    edited(view->fields[DETAIL],path,view);
}

static void apply(xide_form_file_dialog_view *view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开文件对话框属性。");
        return;
    }
    char *json=NULL;
    int result=uidFileRowsWrite(editedRows(view),view->part,&json);
    uid_change changes[]={
        {view->node,uidFileDialogKeys[view->part],uidArray(json)},
        {view->node,view->part==UID_FILE_FILTERS ? "data.selectedFilter" : "data.hoverEntry",uidNumber(view->marked)}};
    int count=view->part==UID_FILE_FILTERS || view->part==UID_FILE_ENTRIES ? 2 : 1;
    if (!result && (strcmp(json,view->initialRows) || (count==2 && view->marked!=view->initialMarked)))
        result=uidSetProperties(view->model,changes,count);
    uidFree(json);
    if (!result) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用文件对话框属性。");
}

static void action(xui_widget widget,void *user)
{
    xide_form_file_dialog_view *view=user;
    if (widget==view->actions[CANCEL]) { (void)xideDialogSetOpen(view->window,0); return; }
    uid_file_rows *rows=editedRows(view);
    int index=view->index;
    if (widget==view->actions[FORMAT_ADD] && index>=0) {
        if (!collect(view)) return;
        int preset=xuiComboBoxGetSelected(view->fields[PRESET]);
        if (preset<0 || preset>=XIDE_FILE_FORMAT_COUNT) preset=0;
        int count=xuiListViewGetItemCount(view->fields[FORMATS]);
        if (writeFormat(view,count,xideFileFormatPatterns[preset]) && preset==0) {
            (void)xuiSetFocusWidget(view->app->context,view->fields[PATTERN]);
            (void)xuiInputSelectAll(view->fields[PATTERN]);
        }
        return;
    }
    if (widget==view->actions[FORMAT_REMOVE] && index>=0) {
        (void)writeFormat(view,view->format,NULL);
        return;
    }
    if (widget==view->actions[REMOVE] && index>=0) {
        uidFileRowClear(&rows->items[index]);
        memmove(rows->items+index,rows->items+index+1,(size_t)(--rows->count-index)*sizeof(rows->items[0]));
        if (view->marked==index) view->marked=view->part==UID_FILE_FILTERS ? 0 : -1;
        else if (view->marked>index) --view->marked;
        if (index>=rows->count) view->index=rows->count-1;
    } else {
        if (!collect(view)) return;
        if (widget==view->actions[APPLY]) { apply(view); return; }
        if (widget==view->actions[BROWSE]) {
            if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_SELECT_FOLDER,"选择示例目录",
                NULL,view->directory,NULL,picked,view)) view->picker=xideFileDialogCurrent(view->app);
            return;
        }
        if (widget==view->actions[MARK]) view->marked=index;
        else if (widget==view->actions[CLEAR_MARK]) view->marked=-1;
        else if (widget==view->actions[ADD] && rows->count<UID_FILE_DIALOG_LIMIT) {
            const char *names[]={"新文件类型","新目录","新文件"};
            const char *details[]={"*.*",".","file"};
            uid_file_row row={.text=_strdup(names[view->part]),.detail=_strdup(details[view->part]),.enabled=1};
            if (!row.text || !row.detail) {
                uidFileRowClear(&row);
                status(view,"无法添加条目。");
                return;
            }
            view->index=rows->count;
            rows->items[rows->count++]=row;
        } else if (index>=0) {
            int next=index+(widget==view->actions[UP] ? -1 : 1);
            if (next<0 || next>=rows->count) return;
            uid_file_row row=rows->items[index];
            rows->items[index]=rows->items[next];
            rows->items[next]=row;
            if (view->marked==index) view->marked=next;
            else if (view->marked==next) view->marked=index;
            view->index=next;
        }
    }
    showSelection(view);
}

#define TRY(call) do { int status_=(call); if (status_!=XUI_OK) return status_; } while (0)
static int createAction(xide_form_file_dialog_view *view,int index,const char *caption)
{
    const xui_button_desc_t button={.iSize=sizeof(button),.pFont=view->app->uiFont,.sText=caption};
    TRY(xuiButtonCreate(view->app->context,&view->actions[index],&button));
    return xuiButtonSetClick(view->actions[index],action,view);
}

static int createInput(xide_form_file_dialog_view *view,int index,const char *caption,const char *placeholder,xui_widget end)
{
    xui_widget *widget=&view->fields[index];
    const xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.iMaxLength=UID_MAX_TEXT,.sPlaceholder=placeholder};
    TRY(xuiInputCreate(view->app->context,widget,&desc));
    TRY(xuiWidgetSetAccessibleName(*widget,caption));
    if (index!=PATTERN) TRY(xuiInputSetChange(*widget,edited,view));
    return xideDialogFormField(view->window,caption,*widget,end,NULL);
}

static int buildFormats(xide_form_file_dialog_view *view,const xui_list_view_desc_t *list)
{
    xui_widget *w=view->fields;
    xui_context context=view->app->context;
    TRY(xuiListViewCreate(context,&w[FORMATS],list));
    TRY(xuiWidgetSetAccessibleName(w[FORMATS],"格式列表"));
    TRY(xuiListViewSetSelect(w[FORMATS],selectFormat,view));
    TRY(xideDialogFormBlock(view->window,w[FORMATS],80,1));
    TRY(createInput(view,PATTERN,"匹配格式","例如 *.txt",NULL));
    const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=view->app->uiFont};
    TRY(xuiComboBoxCreate(context,&w[PRESET],&combo));
    TRY(xuiWidgetSetAccessibleName(w[PRESET],"常用格式"));
    TRY(xuiComboBoxSetItems(w[PRESET],(const char**)xideFileFormatLabels,XIDE_FILE_FORMAT_COUNT));
    TRY(xuiComboBoxSetSelected(w[PRESET],0));
    TRY(createAction(view,FORMAT_ADD,"添加格式"));
    TRY(createAction(view,FORMAT_REMOVE,"删除格式"));
    xui_widget commands[]={w[PRESET],view->actions[FORMAT_ADD],view->actions[FORMAT_REMOVE]};
    return xideDialogFormRow(view->window,commands,3,30,1);
}

static int build(xide_form_file_dialog_view *view)
{
    const char *titles[]={"文件类型","示例常用位置","示例文件列表","按钮与标签文字"};
    xui_context context=view->app->context;
    xui_font font=view->app->uiFont;
    xui_widget *w=view->fields;
    TRY(xideDialogCreate(view->app,&view->window,titles[view->part],760,760,14));
    TRY(xideDialogFormBegin(view->window,690,680));
    TRY(xuiWidgetCreate(context,&w[PREVIEW]));
    TRY(xuiWidgetSetAccessibleName(w[PREVIEW],"文件对话框预览"));
    const xui_cache_policy_t cache={.iSize=sizeof(cache),.iPolicy=XUI_CACHE_POLICY_SELF,.iFlags=XUI_CACHE_CLEAR_ON_UPDATE};
    TRY(xuiWidgetSetCachePolicy(w[PREVIEW],&cache));
    TRY(xuiWidgetSetCacheRenderCallback(w[PREVIEW],paint,view));
    TRY(xuiWidgetSetEventHandler(w[PREVIEW],XUI_EVENT_POINTER_DOWN,previewEvent,view));
    int filters=view->part==UID_FILE_FILTERS;
    TRY(xideDialogFormBlock(view->window,w[PREVIEW],filters ? 210 : 242,1));
    const xui_list_view_desc_t list={.iSize=sizeof(list),.pFont=font,.fItemHeight=24};
    TRY(xuiListViewCreate(context,&w[LIST],&list));
    TRY(xuiWidgetSetAccessibleName(w[LIST],titles[view->part]));
    TRY(xuiListViewSetSelect(w[LIST],selectItem,view));
    TRY(xideDialogFormBlock(view->window,w[LIST],filters ? 84 : 96,1));
    if (view->part!=UID_FILE_CAPTIONS) {
        const char *labels[]={"添加","删除","上移","下移"};
        for (int i=0;i<4;++i) TRY(createAction(view,i,labels[i]));
        if (filters) TRY(createAction(view,MARK,"设为初始类型"));
        TRY(xideDialogFormRow(view->window,view->actions,filters ? 5 : 4,28,filters));
    }
    TRY(createInput(view,TEXT,view->part==UID_FILE_CAPTIONS ? "显示文字" : "名称",
        view->part==UID_FILE_CAPTIONS ? "留空恢复默认文字" : "",NULL));
    if (filters) {
        TRY(buildFormats(view,&list));
    } else if (view->part==UID_FILE_ROOTS) {
        TRY(createAction(view,BROWSE,"选择目录…"));
        TRY(createInput(view,DETAIL,"目录路径","例如 .",view->actions[BROWSE]));
    } else if (view->part==UID_FILE_ENTRIES) {
        static const char *kinds[]={"file","folder","image","script","document"};
        const xui_combobox_desc_t combo={.iSize=sizeof(combo),.pFont=font,.iMode=XUI_COMBOBOX_MODE_EDIT};
        TRY(xuiComboBoxCreate(context,&w[DETAIL],&combo));
        TRY(xuiComboBoxSetItems(w[DETAIL],kinds,5));
        TRY(xuiWidgetSetAccessibleName(w[DETAIL],"条目类型"));
        TRY(xuiComboBoxSetSelect(w[DETAIL],changedKind,view));
        TRY(xuiComboBoxSetTextChange(w[DETAIL],edited,view));
        TRY(xideDialogFormField(view->window,"条目类型",w[DETAIL],NULL,NULL));
        TRY(createInput(view,SIZE,"显示大小","例如 14 KB",NULL));
        TRY(createInput(view,MODIFIED,"修改时间","例如 今天",NULL));
        TRY(createAction(view,MARK,"设为悬停示例"));
        TRY(createAction(view,CLEAR_MARK,"清除悬停"));
        TRY(xideDialogFormRow(view->window,view->actions+MARK,2,28,0));
    }
    if (view->part==UID_FILE_ROOTS || view->part==UID_FILE_ENTRIES) {
        const char *names[]={"预览中选中","启用条目"};
        for (int i=0;i<2;++i) {
            xui_checkbox_desc_t check={.iSize=sizeof(check),.pFont=font,.sText=names[i],.bUseBuiltinAtlas=1};
            TRY(xuiCheckBoxCreate(context,&w[SELECTED+i],&check));
            TRY(xuiCheckBoxSetChange(w[SELECTED+i],toggled,view));
        }
        TRY(xideDialogFormRow(view->window,w+SELECTED,2,26,0));
    }
    const xui_label_desc_t label={.iSize=sizeof(label),.pFont=font,.sText=""};
    TRY(xuiLabelCreate(context,&w[STATUS],&label));
    TRY(xideDialogFormBlock(view->window,w[STATUS],24,0));
    TRY(createAction(view,CANCEL,"取消"));
    TRY(createAction(view,APPLY,"应用"));
    TRY(xideDialogFormActions(view->window,view->actions+CANCEL,2));
    return xideDialogFormEnd(view->window);
}
#undef TRY

int xideFormFileDialogViewOpen(xide_form_file_dialog_view **owner,xide_app *app,uid_document *model,
    uid_id node,int part,int index,const char *formPath,xui_widget focus)
{
    if (part<0 || part>=UID_FILE_PARTS) return UID_INVALID;
    xide_form_file_dialog_view *view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->part=part;
        if (build(view)!=XUI_OK) { xideFormFileDialogViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormFileDialogViewIsOpen(view)) return UID_BUSY;
    free(view->directory);
    view->directory=xidePathDirectory(formPath);
    uidFileDataClear(&view->data);
    int result=uidFileDataGet(model,node,&view->data);
    if (result) return result;
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    uid_file_dialog_style style=uidFileDialogStyle(model,node);
    view->marked=part==UID_FILE_FILTERS ? style.selectedFilter : style.hoverEntry;
    int count=editedRows(view)->count;
    if (view->marked>=count) view->marked=part==UID_FILE_FILTERS ? 0 : -1;
    view->index=index>=0 && index<count ? index : count ? (view->marked>=0 && part==UID_FILE_FILTERS ? view->marked : 0) : -1;
    if (part==UID_FILE_FILTERS) (void)xuiComboBoxSetSelected(view->fields[PRESET],0);
    uidFree(view->initialRows);
    view->initialRows=NULL;
    result=uidFileRowsWrite(editedRows(view),part,&view->initialRows);
    if (result) return result;
    view->initialMarked=view->marked;
    showSelection(view);
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormFileDialogViewIsOpen(const xide_form_file_dialog_view *view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormFileDialogViewAfterLayout(xide_form_file_dialog_view *view)
{
    if (!xideFormFileDialogViewIsOpen(view)) return;
    if (view->reveal) {
        (void)xuiListViewEnsureVisible(view->fields[LIST],view->reveal-1);
        view->reveal=0;
    }
    if (view->revealFormat) {
        (void)xuiListViewEnsureVisible(view->fields[FORMATS],view->revealFormat-1);
        view->revealFormat=0;
    }
}

void xideFormFileDialogViewDestroy(xide_form_file_dialog_view *view)
{
    if (!view) return;
    if (view->picker && xideFileDialogCurrent(view->app)==view->picker) xideFileDialogDestroy(view->app);
    for (int i=0;i<FIELDS;++i)
        if (view->fields[i] && !xuiWidgetGetParent(view->fields[i])) (void)xuiWidgetDestroy(view->fields[i]);
    for (int i=0;i<ACTIONS;++i)
        if (view->actions[i] && !xuiWidgetGetParent(view->actions[i])) (void)xuiWidgetDestroy(view->actions[i]);
    if (view->window) xideDialogDestroy(view->window);
    uidFileDataClear(&view->data);
    uidFree(view->initialRows);
    free(view->directory);
    free(view);
}
