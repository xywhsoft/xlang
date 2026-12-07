#include "ui/form_sections_view.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "ui/form_layout_view.h"
#include "designer/uid/uid_section_fields.h"
#include "platform/path.h"
#include "services/ui_font.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ADD, DELETE, UP, DOWN, CANCEL, APPLY, ACTIONS };

typedef struct {
    char* source;
    xui_surface surface;
} tab_icon;

struct xide_form_sections_view {
    xide_app* app;
    uid_document* model;
    uid_id node;
    uint64_t modelId, revision;
    uid_sections sections;
    xide_form_child_destination destination;
    char* initialSections;
    int initialPage;
    int kind, selected, initial, syncing, single;
    char* directory;
    xui_widget window, list, details, status, title, enabled, state, value, source, image;
    xui_widget crop[4], buttons[ACTIONS], pick, clear, startup, autoStartup;
    tab_icon icons[UID_MAX_TABS_PAGES];
    xui_widget nativePreview, previewScroll, carousel, sampleTitle;
    xui_file_dialog picker;
};

static void status(xide_form_sections_view* view, const char* text)
{
    (void)xuiLabelSetText(view->status,text);
    xgeRenderRequest();
}

static int readNumber(xui_widget input, int minimum, int* out)
{
    const char* text=xuiInputGetText(input);
    if (!text || !*text) { *out=0; return 1; }
    char* end;
    long long value=strtoll(text,&end,10);
    if (end==text || *end || value<minimum || value>INT_MAX) return 0;
    *out=(int)value;
    return 1;
}

static int readCrop(xide_form_sections_view* view, uid_section* crop)
{
    double* values[]={&crop->icon_x,&crop->icon_y,&crop->icon_width,&crop->icon_height};
    for (int i=0; i<4; ++i) {
        const char* text=xuiInputGetText(view->crop[i]);
        char* end;
        double value=text && *text ? strtod(text,&end) : 0;
        if ((text && *text && (end==text || *end)) || !isfinite(value) ||
            value<(i<2 ? INT32_MIN : 0) || value>INT32_MAX) return 0;
        *values[i]=value;
    }
    return 1;
}

static void clearTabIcon(xide_form_sections_view* view, int index)
{
    xui_proxy_t* proxy=&view->app->proxy;
    tab_icon* icon=&view->icons[index];
    if (icon->surface) proxy->surfaceDestroy(proxy,icon->surface);
    free(icon->source);
    *icon=(tab_icon){0};
}

static xui_surface tabIcon(xide_form_sections_view* view, int index, const char* source)
{
    xui_proxy_t* proxy=&view->app->proxy;
    tab_icon* icon=&view->icons[index];
    if (source && icon->source && !strcmp(source,icon->source)) return icon->surface;
    clearTabIcon(view,index);
    if (!source || !*source || !proxy->surfaceLoadFile || !proxy->surfaceDestroy) return NULL;
    icon->source=_strdup(source);
    if (!icon->source) return NULL;
    char* path=xidePathResolve(view->directory,source);
    xerror* previous=xrtTakeError();
    if (path) (void)proxy->surfaceLoadFile(proxy,&icon->surface,path,XUI_SURFACE_ALPHA_PREMULTIPLIED);
    xrtErrorFree(xrtTakeError());
    xrtSetErrorTake(previous);
    free(path);
    return icon->surface;
}

static void updateIcons(xide_form_sections_view* view)
{
    xui_surface icons[UID_MAX_TABS_PAGES];
    xui_rect_t sources[UID_MAX_TABS_PAGES];
    for (int i=0; i<view->sections.count; ++i) {
        const uid_section* item=&view->sections.items[i];
        const char* path=i==view->selected ? xuiInputGetText(view->source) : item->icon;
        uid_section crop=*item;
        if (i==view->selected && !readCrop(view,&crop)) crop=*item;
        icons[i]=tabIcon(view,i,path);
        sources[i]=uidTabIconSource(&crop);
    }
    for (int i=view->sections.count; i<UID_MAX_TABS_PAGES; ++i) clearTabIcon(view,i);
    (void)xuiTabsSetIcons(view->nativePreview,icons,sources,view->sections.count);
    int index=view->selected;
    (void)xuiImageSetSurface(view->image,index>=0 ? icons[index] : NULL);
    if (index<0 || !icons[index] || xuiImageSetSource(view->image,sources[index])!=XUI_OK)
        (void)xuiImageClearSource(view->image);
    xgeRenderRequest();
}

static void updateCrop(xui_widget widget, const char* text, void* user)
{
    (void)widget;
    (void)text;
    xide_form_sections_view* view=user;
    uid_section crop={0};
    if (!view->syncing && readCrop(view,&crop)) updateIcons(view);
}

static const char* draftTitle(xide_form_sections_view* view, int index)
{
    if (index==view->selected) {
        const char* title=xuiInputGetText(view->title);
        if (title && *title && strlen(title)<=UID_MAX_TEXT) return title;
    }
    return view->sections.items[index].title;
}

static void syncNativePreview(xide_form_sections_view* view)
{
    xui_widget preview=view->nativePreview;
    int count=view->sections.count;
    if (view->kind==UID_SECTION_TABS) {
        const char* titles[UID_MAX_TABS_PAGES];
        int enabled[UID_MAX_TABS_PAGES], dirty[UID_MAX_TABS_PAGES];
        for (int i=0; i<count; ++i) {
            const uid_section* item=&view->sections.items[i];
            titles[i]=draftTitle(view,i);
            enabled[i]=i==view->selected ? xuiCheckBoxGetChecked(view->enabled) : item->enabled;
            dirty[i]=i==view->selected ? xuiCheckBoxGetChecked(view->state) : item->dirty;
        }
        if (xuiTabsGetItemCount(preview)!=count) (void)xuiTabsSetItems(preview,titles,count);
        else for (int i=0; i<count; ++i) {
            const char* current=xuiTabsGetItemText(preview,i);
            if (!current || strcmp(current,titles[i])) (void)xuiTabsSetItemText(preview,i,titles[i]);
        }
        (void)xuiTabsSetEnabledItems(preview,enabled,count);
        (void)xuiTabsSetDirtyItems(preview,dirty,count);
        int selected=view->selected;
        if (selected>=0) (void)xuiTabsSetSelected(preview,selected);
        (void)xuiWidgetSetEnabled(view->startup,selected>=0 && enabled[selected] && view->sections.items[selected].id!=view->initial);
        (void)xuiWidgetSetEnabled(view->autoStartup,view->initial!=0);
    } else if (view->kind==UID_SECTION_ACCORDION) {
        int existing=xuiAccordionGetSectionCount(preview);
        while (existing>count && xuiAccordionRemoveSection(preview,existing-1)==XUI_OK) --existing;
        while (existing<count && xuiAccordionAddSection(preview,draftTitle(view,existing),
                                         view->sections.items[existing].value,0,NULL)==XUI_OK) ++existing;
        if (count>existing) count=existing;
        int singleExpanded=-1;
        if (view->single) {
            if (view->selected>=0 && xuiCheckBoxGetChecked(view->state)) singleExpanded=view->selected;
            else for (int i=0; i<count; ++i)
                if (i!=view->selected && view->sections.items[i].expanded) { singleExpanded=i; break; }
        }
        for (int i=0; i<count; ++i) {
            const uid_section* item=&view->sections.items[i];
            int selected=i==view->selected;
            int id=item->value;
            if (selected && !readNumber(view->value,INT_MIN,&id)) id=item->value;
            int enabled=selected ? xuiCheckBoxGetChecked(view->enabled) : item->enabled;
            int expanded=view->single ? i==singleExpanded :
                (selected ? xuiCheckBoxGetChecked(view->state) : item->expanded);
            const char* current=xuiAccordionGetSectionTitle(preview,i);
            const char* title=draftTitle(view,i);
            if (!current || strcmp(current,title)) (void)xuiAccordionSetSectionTitle(preview,i,title);
            if (xuiAccordionGetSectionId(preview,i)!=id) (void)xuiAccordionSetSectionId(preview,i,id);
            if (xuiAccordionIsSectionEnabled(preview,i)!=enabled) (void)xuiAccordionSetSectionEnabled(preview,i,enabled);
            if (xuiAccordionIsExpanded(preview,i)!=expanded) (void)xuiAccordionSetExpanded(preview,i,expanded);
        }
        xui_vec2_t measured={0};
        if (xuiWidgetMeasure(preview,(xui_vec2_t){XUI_LAYOUT_UNBOUNDED,XUI_LAYOUT_UNBOUNDED},&measured)==XUI_OK)
            (void)xuiScrollViewSetContentSize(view->previewScroll,0,measured.fY);
    } else if (view->selected>=0) {
        (void)xuiLabelSetText(view->sampleTitle,draftTitle(view,view->selected));
    }
    xgeRenderRequest();
}

static void titleChanged(xui_widget widget, const char* text, void* user)
{
    (void)widget;
    (void)text;
    xide_form_sections_view* view=user;
    if (view->syncing) return;
    view->syncing=1;
    syncNativePreview(view);
    view->syncing=0;
}

static void flagChanged(xui_widget widget, int checked, void* user)
{
    (void)checked;
    titleChanged(widget,NULL,user);
}

static int collect(xide_form_sections_view* view)
{
    if (view->selected<0) return 1;
    uid_section* item=&view->sections.items[view->selected];
    const char* title=xuiInputGetText(view->title);
    const char* path=view->source ? xuiInputGetText(view->source) : NULL;
    uid_section crop={0};
    int id=0;
    if (!title || !*title || strlen(title)>UID_MAX_TEXT || (path && strlen(path)>UID_MAX_TEXT)) {
        status(view,"请输入标题，并检查文字长度。");
        return 0;
    }
    if (view->kind==UID_SECTION_TABS && !readCrop(view,&crop)) {
        status(view,"请输入有效的裁剪坐标，宽度和高度须为非负数。");
        return 0;
    }
    if (view->kind==UID_SECTION_ACCORDION && !readNumber(view->value,INT_MIN,&id)) {
        status(view,"请输入有效的整数。");
        return 0;
    }
    char* label=_strdup(title);
    char* icon=path && *path ? _strdup(path) : NULL;
    if (!label || (path && *path && !icon)) {
        free(icon);
        free(label);
        status(view,"无法保存当前设置。");
        return 0;
    }
    free(item->title);
    free(item->icon);
    item->title=label;
    item->icon=icon;
    item->enabled=view->kind==UID_SECTION_CAROUSEL || xuiCheckBoxGetChecked(view->enabled);
    if (view->kind==UID_SECTION_TABS) {
        item->dirty=xuiCheckBoxGetChecked(view->state);
        item->icon_x=crop.icon_x; item->icon_y=crop.icon_y;
        item->icon_width=crop.icon_width; item->icon_height=crop.icon_height;
    } else if (view->kind==UID_SECTION_ACCORDION) {
        int expanded=xuiCheckBoxGetChecked(view->state);
        if (view->single && expanded && !item->expanded)
            for (int i=0; i<view->sections.count; ++i) view->sections.items[i].expanded=0;
        item->expanded=expanded;
        item->value=id;
    }
    return 1;
}

static void setNumber(xui_widget widget, double value)
{
    char text[32];
    snprintf(text,sizeof(text),"%.17g",value);
    (void)xuiInputSetText(widget,text);
}

static void render(xide_form_sections_view* view, int index)
{
    view->syncing=1;
    int tabs=view->kind==UID_SECTION_TABS;
    int carousel=view->kind==UID_SECTION_CAROUSEL;
    const char* titles[UID_MAX_TABS_PAGES];
    char current[UID_MAX_TEXT+24];
    int ids[UID_MAX_TABS_PAGES];
    for (int i=0; i<view->sections.count; ++i) {
        const uid_section* item=&view->sections.items[i];
        titles[i]=item->title;
        ids[i]=item->id;
        if ((tabs || carousel) && item->enabled && item->id==view->initial) {
            snprintf(current,sizeof(current),"初始 · %s",item->title);
            titles[i]=current;
        }
    }
    (void)xuiListViewSetItems(view->list,titles,view->sections.count);
    (void)xuiListViewSetSelected(view->list,index);
    view->selected=index;
    const uid_section empty={.title=""};
    const uid_section* item=index<0 ? &empty : &view->sections.items[index];
    (void)xuiInputSetText(view->title,item->title);
    if (!carousel) {
        (void)xuiCheckBoxSetChecked(view->enabled,item->enabled);
        (void)xuiCheckBoxSetChecked(view->state,tabs ? item->dirty : item->expanded);
    }
    (void)xuiWidgetSetEnabled(view->details,index>=0);
    if (tabs) {
        (void)xuiInputSetText(view->source,item->icon ? item->icon : "");
        const double values[]={item->icon_x,item->icon_y,item->icon_width,item->icon_height};
        for (int i=0; i<4; ++i) setNumber(view->crop[i],values[i]);
    } else if (carousel) {
        (void)xuiWidgetSetEnabled(view->startup,index>=0 && item->id!=view->initial);
        if (xuiWidgetGetParent(view->sampleTitle)) (void)xuiWidgetRemoveFromParent(view->sampleTitle);
        (void)xuiCarouselSetPageCount(view->carousel,view->sections.count);
        if (index>=0) {
            (void)xuiCarouselSetCurrent(view->carousel,index,0);
            (void)xuiCarouselAddPageChild(view->carousel,index,view->sampleTitle);
        }
    } else setNumber(view->value,item->value);
    (void)xuiWidgetSetEnabled(view->buttons[ADD],view->sections.count<uidSectionLimit(view->kind));
    (void)xuiWidgetSetEnabled(view->buttons[DELETE],index>=0 && (!carousel || view->sections.count>1));
    (void)xuiWidgetSetEnabled(view->buttons[UP],index>0);
    (void)xuiWidgetSetEnabled(view->buttons[DOWN],index>=0 && index+1<view->sections.count);
    xideFormChildDestinationUpdate(&view->destination,item->id,ids,titles,view->sections.count);
    syncNativePreview(view);
    view->syncing=0;
    if (tabs) updateIcons(view);
    xgeRenderRequest();
}

static void selectItem(xui_widget widget, int index, void* user)
{
    xide_form_sections_view* view=user;
    if (view->syncing || index<0 || index>=view->sections.count || index==view->selected) return;
    if (collect(view)) { render(view,index); status(view,""); }
    else {
        view->syncing=1;
        (void)xuiListViewSetSelected(widget,view->selected);
        view->syncing=0;
    }
}

static void selectTab(xui_widget widget, int index, void* user)
{
    xide_form_sections_view* view=user;
    if (view->syncing) return;
    selectItem(view->list,index,view);
    if (view->selected!=index && view->selected>=0) (void)xuiTabsSetSelected(widget,view->selected);
}

static void selectAccordion(xui_widget widget, int index, int id, void* user)
{
    (void)id;
    xide_form_sections_view* view=user;
    if (view->syncing || index<0 || index>=view->sections.count) return;
    int expanded=xuiAccordionIsExpanded(widget,index);
    if (!collect(view)) {
        titleChanged(NULL,NULL,view);
        return;
    }
    if (view->single && expanded)
        for (int i=0; i<view->sections.count; ++i) view->sections.items[i].expanded=0;
    view->sections.items[index].expanded=expanded;
    render(view,index);
    status(view,"");
}

static void picked(xide_app* app, const char* path, void* user)
{
    (void)app;
    xide_form_sections_view* view=user;
    view->picker=NULL;
    if (!path || !xideFormSectionsViewIsOpen(view)) return;
    char* relative=xidePathRelative(view->directory,path);
    (void)xuiInputSetText(view->source,relative ? relative : path);
    free(relative);
    updateIcons(view);
}

static void beginPick(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_sections_view* view=user;
    const char* source=xuiInputGetText(view->source);
    char* initial=source && *source ? xidePathResolve(view->directory,source) : NULL;
    if (xideFileDialogChoose(view->app,view->window,XUI_FILE_DIALOG_MODE_OPEN_FILE,"选择页签图标",
                           "图片|*.png;*.jpg;*.jpeg;*.bmp;*.webp;*.ico|所有文件|*.*",
                           initial ? initial : view->directory,NULL,picked,view))
        view->picker=xideFileDialogCurrent(view->app);
    free(initial);
}

static void clearIcon(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_sections_view* view=user;
    (void)xuiInputSetText(view->source,"");
    for (int i=0; i<4; ++i) setNumber(view->crop[i],0);
    updateIcons(view);
}

static void previewEnteredIcon(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_sections_view* view=user;
    if (view->selected>=0) clearTabIcon(view,view->selected);
    updateIcons(view);
}

static void setStartup(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_sections_view* view=user;
    if (!collect(view) || view->selected<0) return;
    uid_section* item=&view->sections.items[view->selected];
    if (!item->enabled) { status(view,"请先启用该页面。"); return; }
    view->initial=item->id;
    render(view,view->selected);
    status(view,"");
}

static void setAutoStartup(xui_widget widget, void* user)
{
    (void)widget;
    xide_form_sections_view* view=user;
    if (!collect(view)) return;
    view->initial=0;
    render(view,view->selected);
    status(view,"");
}

static void apply(xide_form_sections_view* view)
{
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开编辑器。");
        return;
    }
    char* json=NULL;
    int result=uidSectionsWrite(&view->sections,view->kind,&json);
    if (result==UID_OK && (view->initial!=view->initialPage || strcmp(json,view->initialSections))) {
        int index=uidSectionIndex(&view->sections,view->initial);
        if (view->kind==UID_SECTION_TABS && index>=0 && !view->sections.items[index].enabled) index=-1;
        if (view->kind==UID_SECTION_CAROUSEL && index<0 && view->sections.count) index=0;
        uid_change changes[]={{view->node,uidSectionProperty(view->kind),uidArray(json)},
                              {view->node,view->kind==UID_SECTION_CAROUSEL ? "data.current" : "data.selected",uidNumber(index)}};
        result=uidApplyContainerSlots(view->model,view->node,changes,view->kind==UID_SECTION_ACCORDION ? 1 : 2,
            view->destination.moves,view->destination.count);
    }
    uidFree(json);
    if (result==UID_OK) (void)xideDialogSetOpen(view->window,0);
    else status(view,"无法应用修改，请检查标题、分组或子控件。");
}

static void deleteSection(xide_form_sections_view* view, int index)
{
    uid_sections* sections=&view->sections;
    if (index<0 || index>=sections->count || (view->kind==UID_SECTION_CAROUSEL && sections->count<=1)) return;
    uid_section* item=&sections->items[index];
    if (!uidAcceptResult(view->model,view->modelId,view->revision)) {
        status(view,"窗体已更新，请重新打开编辑器。");
        return;
    }
    if (!xideFormChildDestinationStage(&view->destination,item->id)) {
        if (view->selected!=index) render(view,index);
        if (xuiWidgetGetVisible(view->destination.choice)) {
            status(view,"请先选择子控件的目标位置，再点击删除。");
            (void)xuiSetFocusWidget(view->app->context,view->destination.choice);
        } else status(view,"请先添加一个可接收子控件的位置。");
        return;
    }
    if (view->initial==item->id) view->initial=0;
    free(item->title);
    free(item->icon);
    --sections->count;
    memmove(item,item+1,(size_t)(sections->count-index)*sizeof(*item));
    int selected=view->selected;
    if (selected>index || selected==sections->count) --selected;
    render(view,selected);
    status(view,"");
}

static void closeTab(xui_widget widget, int index, void* user)
{
    (void)widget;
    xide_form_sections_view* view=user;
    if (!view->syncing && collect(view)) deleteSection(view,index);
}

static void handleAction(xui_widget widget, void* user)
{
    xide_form_sections_view* view=user;
    int action=0;
    while (action<ACTIONS && widget!=view->buttons[action]) ++action;
    if (action==ACTIONS) return;
    if (action==CANCEL) { (void)xideDialogSetOpen(view->window,0); return; }
    if (!collect(view)) return;
    if (action==APPLY) { apply(view); return; }
    int index=view->selected;
    uid_sections* sections=&view->sections;
    if (action==ADD) {
        if (sections->count>=uidSectionLimit(view->kind)) return;
        int id=1;
        while (uidSectionIndex(sections,id)>=0 || xideFormChildDestinationReserved(&view->destination,id)) ++id;
        char* name=_strdup(view->kind!=UID_SECTION_ACCORDION ? "新页面" : "新分组");
        if (!name) { status(view,"无法创建项目。"); return; }
        index=sections->count++;
        sections->items[index]=(uid_section){.id=id,.enabled=1,.value=id,.title=name};
    } else if (index<0) return;
    else if (action==DELETE) { deleteSection(view,index); return; }
    else {
        int destination=index+(action==UP ? -1 : 1);
        if (destination<0 || destination>=sections->count) return;
        uid_section temp=sections->items[index];
        sections->items[index]=sections->items[destination];
        sections->items[destination]=temp;
        index=destination;
    }
    render(view,index);
    status(view,"");
    if (action==ADD) (void)xuiSetFocusWidget(view->app->context,view->title);
}

static int addControl(xide_form_sections_view* view, xui_widget parent, xui_widget child, int height)
{
    int result=xuiWidgetSetSizeMode(child,XUI_SIZE_FILL,XUI_SIZE_FIXED);
    if (!result) result=xuiWidgetSetPreferredSize(child,(xui_vec2_t){0,xideUiHeight(view->app,height)});
    if (!result) result=xuiWidgetAddChild(parent,child);
    if (result && !xuiWidgetGetParent(child)) (void)xuiWidgetDestroy(child);
    return result;
}

static int addLabel(xide_form_sections_view* view, xui_widget parent, const char* text)
{
    xui_widget widget;
    xui_label_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=text};
    int result=xuiLabelCreate(view->app->context,&widget,&desc);
    return result ? result : addControl(view,parent,widget,22);
}

static int addInput(xide_form_sections_view* view, xui_widget parent, const char* label, xui_widget* out)
{
    int result=addLabel(view,parent,label);
    if (result) return result;
    xui_widget widget;
    xui_input_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
    result=xuiInputCreate(view->app->context,&widget,&desc);
    if (!result) result=addControl(view,parent,widget,30);
    if (!result) { *out=widget; result=xuiWidgetSetAccessibleName(widget,label); }
    return result;
}

static int addCheck(xide_form_sections_view* view, const char* label, xui_widget* out)
{
    xui_widget widget;
    xui_checkbox_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont,.sText=label,
                              .fIndicatorSize=16,.fGap=7,.bUseBuiltinAtlas=1};
    int result=xuiCheckBoxCreate(view->app->context,&widget,&desc);
    if (!result) result=addControl(view,view->details,widget,29);
    if (!result) *out=widget;
    return result;
}

static int addButton(xide_form_sections_view* view, xui_widget* widget, const char* title, xui_widget_action_proc action)
{
    xui_button_desc_t button={.iSize=sizeof(button),.pFont=view->app->uiFont,.sText=title};
    int result=xuiButtonCreate(view->app->context,widget,&button);
    return result ? result : xuiButtonSetClick(*widget,action,view);
}

static int tabDetails(xide_form_sections_view* view)
{
    xui_context context=view->app->context;
    xui_widget startupActions=NULL;
    int result=xuiWidgetCreate(context,&startupActions);
    if (!result) result=addControl(view,view->details,startupActions,29);
    if (!result) result=xuiWidgetSetLayoutType(startupActions,XUI_LAYOUT_ROW);
    if (!result) result=xuiWidgetSetGap(startupActions,6);
    if (!result) result=addButton(view,&view->startup,"设为初始页",setStartup);
    if (!result) result=xuiWidgetAddChild(startupActions,view->startup);
    if (!result) result=addButton(view,&view->autoStartup,"自动选择初始页",setAutoStartup);
    if (!result) result=xuiWidgetAddChild(startupActions,view->autoStartup);
    if (!result) result=addInput(view,view->details,"图标文件",&view->source);
    if (!result) result=xuiWidgetSetDefaultAction(view->source,previewEnteredIcon,view);
    xui_widget actions=NULL;
    if (!result) result=xuiWidgetCreate(context,&actions);
    if (!result) result=addControl(view,view->details,actions,28);
    if (!result) result=xuiWidgetSetLayoutType(actions,XUI_LAYOUT_ROW);
    if (!result) result=xuiWidgetSetGap(actions,6);
    if (!result) result=addButton(view,&view->pick,"选择图片…",beginPick);
    if (!result) result=xuiWidgetAddChild(actions,view->pick);
    if (!result) result=addButton(view,&view->clear,"清除图片",clearIcon);
    if (!result) result=xuiWidgetAddChild(actions,view->clear);
    if (!result) result=addLabel(view,view->details,"裁剪按整像素显示，宽或高不足 1 像素时使用整图");
    xui_widget crop=NULL;
    if (!result) result=xuiWidgetCreate(context,&crop);
    if (!result) result=addControl(view,view->details,crop,53);
    if (!result) result=xuiWidgetSetLayoutType(crop,XUI_LAYOUT_ROW);
    if (!result) result=xuiWidgetSetGap(crop,5);
    const char* const labels[]={"X","Y","宽度","高度"};
    for (int i=0; !result && i<4; ++i) {
        xui_widget field;
        result=xuiWidgetCreate(context,&field);
        if (!result) result=addControl(view,crop,field,52);
        if (!result) result=xuiWidgetSetLayoutType(field,XUI_LAYOUT_COLUMN);
        if (!result) result=xuiWidgetSetFlex(field,1,1);
        if (!result) result=addInput(view,field,labels[i],&view->crop[i]);
        if (!result) result=xuiInputSetChange(view->crop[i],updateCrop,view);
    }
    xui_image_desc_t image={.iSize=sizeof(image),.iMode=XUI_IMAGE_CONTAIN,.iColor=0xFFFFFFFFu};
    if (!result) result=xuiImageCreate(context,&view->image,&image);
    if (!result) result=addControl(view,view->details,view->image,62);
    return result;
}

static void selectCarousel(xui_widget widget,int oldPage,int newPage,void *user)
{
    (void)widget;
    (void)oldPage;
    xide_form_sections_view *view=user;
    selectItem(view->list,newPage,view);
    if (view->selected!=newPage) (void)xuiCarouselSetCurrent(view->carousel,view->selected,0);
}

static int carouselDetails(xide_form_sections_view *view)
{
    xui_context context=view->app->context;
    int result=addButton(view,&view->startup,"设为初始页",setStartup);
    if (!result) result=addControl(view,view->details,view->startup,29);
    if (!result) result=xuiCarouselCreate(context,&view->carousel,NULL);
    if (!result) result=addControl(view,view->details,view->carousel,125);
    if (!result) result=xuiWidgetSetAccessibleName(view->carousel,"Carousel 页面预览");
    if (!result) result=xuiCarouselSetArrowsOnHover(view->carousel,0);
    if (!result) result=xuiCarouselSetChange(view->carousel,selectCarousel,view);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=view->app->uiFont};
    if (!result) result=xuiLabelCreate(context,&view->sampleTitle,&label);
    if (!result) result=xuiWidgetSetRect(view->sampleTitle,(xui_rect_t){50,12,200,28});
    return result;
}

static double previewProperty(xide_form_sections_view* view, const char* key, double fallback)
{
    uid_value value;
    return uidGetProperty(view->model,view->node,key,&value)==UID_OK ? value.number : fallback;
}

static void styleNativePreview(xide_form_sections_view* view)
{
    xui_widget preview=view->nativePreview;
#define COLOR(KEY,LABEL,DEFAULT) (uint32_t)previewProperty(view,KEY,DEFAULT),
#define METRIC(KEY,LABEL,DEFAULT,MIN,MAX) (float)previewProperty(view,KEY,DEFAULT),
    if (view->kind==UID_SECTION_TABS) {
        const float sizes[]={UID_TABS_METRICS(METRIC)};
        const uint32_t colors[]={UID_TABS_COLORS(COLOR)};
        const uint32_t frame[]={UID_TABS_FRAME_COLORS(COLOR)};
        (void)xuiTabsSetTabSize(preview,sizes[0],sizes[1]);
        (void)xuiTabsSetPlacement(preview,(int)previewProperty(view,"behavior.placement",0));
        (void)xuiTabsSetScrollable(preview,previewProperty(view,"behavior.scrollable",1)!=0);
        (void)xuiTabsSetClose(preview,closeTab,previewProperty(view,"behavior.closeButtons",1)!=0,view);
        (void)xuiTabsSetColors(preview,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5],colors[6],colors[7]);
        (void)xuiTabsSetFrameColors(preview,frame[0],frame[1]);
    } else if (view->kind==UID_SECTION_ACCORDION) {
        const float sizes[]={UID_ACCORDION_METRICS(METRIC)};
        const uint32_t colors[]={UID_ACCORDION_COLORS(COLOR)};
        (void)xuiAccordionSetMode(preview,view->single ? XUI_ACCORDION_MODE_SINGLE : XUI_ACCORDION_MODE_MULTIPLE);
        (void)xuiAccordionSetMetrics(preview,sizes[0],sizes[1],sizes[2]);
        (void)xuiAccordionSetColors(preview,colors[0],colors[1],colors[2],colors[3],colors[4],colors[5],colors[6],colors[7],colors[8]);
    }
#undef METRIC
#undef COLOR
}

static int createNativePreview(xide_form_sections_view* view)
{
    xui_context context=view->app->context;
    int result;
    if (view->kind==UID_SECTION_TABS) {
        xui_tabs_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
        result=xuiTabsCreate(context,&view->nativePreview,&desc);
        if (!result) result=xuiTabsSetSelect(view->nativePreview,selectTab,view);
        if (!result) result=xuiWidgetSetAccessibleName(view->nativePreview,"Tabs 页面预览");
        if (!result) result=xideDialogFormBlock(view->window,view->nativePreview,125,0);
    } else {
        xui_accordion_desc_t desc={.iSize=sizeof(desc),.pFont=view->app->uiFont};
        result=xuiAccordionCreate(context,&view->nativePreview,&desc);
        if (!result) result=xuiAccordionSetSelect(view->nativePreview,selectAccordion,view);
        if (!result) result=xuiWidgetSetAccessibleName(view->nativePreview,"Accordion 分组预览");
        if (!result) result=xuiScrollViewCreate(context,&view->previewScroll,NULL);
        if (!result) result=xuiScrollViewSetScrollbarPolicy(view->previewScroll,XUI_SCROLLBAR_POLICY_HIDDEN,XUI_SCROLLBAR_POLICY_AUTO);
        if (!result) result=xideDialogFormBlock(view->window,view->previewScroll,125,0);
        if (!result) {
            xui_widget content=xuiScrollViewGetContentWidget(view->previewScroll);
            result=xuiWidgetSetLayoutType(content,XUI_LAYOUT_COLUMN);
            if (!result) result=xuiWidgetSetSizeMode(view->nativePreview,XUI_SIZE_FILL,XUI_SIZE_CONTENT);
            if (!result) result=xuiWidgetAddChild(content,view->nativePreview);
        }
    }
    return result;
}

static int createView(xide_form_sections_view* view)
{
    xide_app* app=view->app;
    int tabs=view->kind==UID_SECTION_TABS;
    int carousel=view->kind==UID_SECTION_CAROUSEL;
    const char *title=carousel ? "编辑 Carousel 页面" : tabs ? "编辑 Tabs 页面" : "编辑 Accordion 分组";
    int result=xideDialogCreate(app,&view->window,title,780,carousel ? 420 : tabs ? 670 : 555,16);
    if (!result) result=xideDialogFormBegin(view->window,680,carousel ? 360 : tabs ? 605 : 495);
    xui_label_desc_t label={.iSize=sizeof(label),.pFont=app->uiFont,.sText=""};
    if (!result) result=xuiLabelCreate(app->context,&view->status,&label);
    if (!result) result=xideDialogFormBlock(view->window,view->status,23,0);
    if (!result && !carousel) result=createNativePreview(view);
    if (!result) result=xuiListViewCreate(app->context,&view->list,NULL);
    if (!result && app->uiFont) result=xuiListViewSetFont(view->list,app->uiFont);
    if (!result) result=xuiListViewSetSelect(view->list,selectItem,view);
    if (!result) result=xuiWidgetCreate(app->context,&view->details);
    if (!result) result=xuiWidgetSetLayoutType(view->details,XUI_LAYOUT_COLUMN);
    if (!result) result=addInput(view,view->details,"标题",&view->title);
    if (!result) result=xuiInputSetChange(view->title,titleChanged,view);
    if (!result && !carousel) result=addCheck(view,tabs ? "启用页面" : "启用分组",&view->enabled);
    if (!result && !carousel) result=addCheck(view,tabs ? "显示修改标记" : "初始展开",&view->state);
    if (!result && !carousel) result=xuiCheckBoxSetChange(view->enabled,flagChanged,view);
    if (!result && !carousel) result=xuiCheckBoxSetChange(view->state,flagChanged,view);
    if (!result) result=carousel ? carouselDetails(view) : tabs ? tabDetails(view) :
        addInput(view,view->details,"分组 ID",&view->value);
    if (!result && view->value) result=xuiInputSetChange(view->value,titleChanged,view);
    xui_widget content[]={view->list,view->details};
    if (!result) result=xideDialogFormRow(view->window,content,2,tabs ? 370 : 245,1);
    if (!result) result=xideFormChildDestinationCreate(&view->destination,app,view->window);
    const char* const titles[]={tabs || carousel ? "添加页面" : "添加分组","删除","上移","下移","取消","应用"};
    for (int i=0; !result && i<ACTIONS; ++i) result=addButton(view,&view->buttons[i],titles[i],handleAction);
    if (!result) result=xideDialogFormActions(view->window,view->buttons,ACTIONS);
    if (!result) result=xideDialogFormEnd(view->window);
    return result;
}

int xideFormSectionsViewOpen(xide_form_sections_view** owner, xide_app* app, uid_document* model, uid_id node, int kind,
                             const char* formPath, xui_widget focus, int sectionId)
{
    xide_form_sections_view* view=*owner;
    if (!view) {
        view=calloc(1,sizeof(*view));
        if (!view) return UID_ERROR;
        view->app=app;
        view->kind=kind;
        if (createView(view)!=XUI_OK) { xideFormSectionsViewDestroy(view); return UID_ERROR; }
        *owner=view;
    }
    if (xideFormSectionsViewIsOpen(view)) return UID_BUSY;
    uidSectionsClear(&view->sections);
    int result=uidSectionsGet(model,node,kind,&view->sections);
    if (result!=UID_OK) return result;
    for (int i=0; i<UID_MAX_TABS_PAGES; ++i) clearTabIcon(view,i);
    free(view->directory);
    view->directory=xidePathDirectory(formPath);
    view->model=model;
    view->node=node;
    view->modelId=uidDocumentId(model);
    view->revision=uidDocumentRevision(model);
    xideFormChildDestinationLoad(&view->destination,model,node,uidSectionSlotId);
    uid_value state;
    int index=0;
    view->initial=0;
    view->single=0;
    if (kind!=UID_SECTION_ACCORDION &&
        uidGetProperty(model,node,kind==UID_SECTION_CAROUSEL ? "data.current" : "data.selected",&state)==UID_OK) {
        index=(int)state.number;
        if (index>=0 && index<view->sections.count)
            view->initial=view->sections.items[index].id;
        else index=0;
    } else if (kind==UID_SECTION_ACCORDION && uidGetProperty(model,node,"behavior.mode",&state)==UID_OK)
        view->single=state.number==XUI_ACCORDION_MODE_SINGLE;
    uidFree(view->initialSections);
    view->initialSections=NULL;
    result=uidSectionsWrite(&view->sections,kind,&view->initialSections);
    if (result!=UID_OK) return result;
    view->initialPage=view->initial;
    int selected=uidSectionIndex(&view->sections,sectionId);
    if (selected>=0) index=selected;
    styleNativePreview(view);
    render(view,view->sections.count ? index : -1);
    if (view->previewScroll) (void)xuiScrollViewSetOffset(view->previewScroll,0,0);
    status(view,view->sections.count ? "" : "添加一项后即可编辑其属性。");
    (void)xideDialogSetFocusRestore(view->window,focus);
    return xideDialogSetOpen(view->window,1)==XUI_OK ? UID_OK : UID_ERROR;
}

int xideFormSectionsViewIsOpen(const xide_form_sections_view* view)
{
    return view && xideDialogIsOpen(view->window);
}

void xideFormSectionsViewDestroy(xide_form_sections_view* view)
{
    if (!view) return;
    if (view->sampleTitle && !xuiWidgetGetParent(view->sampleTitle)) (void)xuiWidgetDestroy(view->sampleTitle);
    if (view->picker && view->picker==xideFileDialogCurrent(view->app)) xideFileDialogDestroy(view->app);
    xui_widget controls[]={view->list,view->status,view->pick,view->clear,view->startup,view->autoStartup,
                           view->details,view->nativePreview,view->previewScroll,view->destination.choice};
    for (int i=0; i<ACTIONS; ++i)
        if (view->buttons[i] && !xuiWidgetGetParent(view->buttons[i])) (void)xuiWidgetDestroy(view->buttons[i]);
    for (size_t i=0; i<sizeof(controls)/sizeof(*controls); ++i)
        if (controls[i] && !xuiWidgetGetParent(controls[i])) (void)xuiWidgetDestroy(controls[i]);
    if (view->window) xideDialogDestroy(view->window);
    for (int i=0; i<UID_MAX_TABS_PAGES; ++i) clearTabIcon(view,i);
    uidSectionsClear(&view->sections);
    uidFree(view->initialSections);
    free(view->directory);
    free(view);
}
