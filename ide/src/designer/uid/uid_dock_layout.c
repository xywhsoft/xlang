#include "uid_dock_layout.h"
#include "uid_internal.h"
#include <math.h>

#define KEY(S) (xstrview){S,sizeof(S)-1}
#define GET(V,K) xrtValueObjectGet(V,KEY(K))
#define EDIT(V,K) xrtValueObjectEdit(V,KEY(K))
#define SET(V,K,ITEM) xrtValueObjectSetNew(V,KEY(K),ITEM)
#define EDIT_AS(V,K,TYPE) (xrtValueType(GET(V,K))==TYPE ? EDIT(V,K) : NULL)

typedef struct dock_ids {
    const uid_dock_windows *windows;
    int toNative;
} dock_ids;

static int mapId(int64 id, dock_ids map)
{
    if (!map.toNative)
        return id>=0 && id<map.windows->count ? map.windows->items[id].id : -1;
    for (int i=0;i<map.windows->count;++i)
        if (map.windows->items[i].id==id) return i;
    return -1;
}

static int remapTree(xvalue *node,dock_ids map,int depth)
{
    if (!node || xrtValueType(node)==XVALUE_NULL) return UID_OK;
    if (depth>UID_MAX_DOCK_WINDOWS || xrtValueType(node)!=XVALUE_OBJECT) return UID_INVALID;
    xvalue *tabs=EDIT_AS(node,"tabs",XVALUE_ARRAY);
    if (!tabs) {
        xvalue *first=EDIT_AS(node,"first",XVALUE_OBJECT),*second=EDIT_AS(node,"second",XVALUE_OBJECT);
        if (!first || !second) return UID_INVALID;
        int status=remapTree(first,map,depth+1);
        return status ? status : remapTree(second,map,depth+1);
    }
    for (size_t i=0;i<xrtValueCount(tabs);++i) {
        int64 id;
        if (!xrtValueGetInt(xrtValueArrayAt(tabs,i),&id)) return UID_INVALID;
        int mapped=mapId(id,map);
        if (mapped<0) return UID_INVALID;
        if (!xrtValueArraySetNew(tabs,i,xrtValueInt(mapped))) return UID_ERROR;
    }
    return UID_OK;
}

static int remapRows(xvalue *rows,dock_ids map,int allowRemoved)
{
    if (xrtValueType(rows)!=XVALUE_ARRAY) return UID_INVALID;
    for (size_t i=xrtValueCount(rows);i>0;--i) {
        xvalue *row=xrtValueArrayEdit(rows,i-1);
        int64 id;
        if (!row || !xrtValueGetInt(GET(row,"id"),&id)) return UID_INVALID;
        int mapped=mapId(id,map);
        if (mapped<0) {
            if (!allowRemoved) return UID_INVALID;
            if (!xrtValueArrayRemove(rows,i-1,1)) return UID_ERROR;
        } else if (!SET(row,"id",xrtValueInt(mapped))) return UID_ERROR;
    }
    return UID_OK;
}

static int remapState(xvalue *state,dock_ids map,int allowRemoved)
{
    if (xrtValueType(state)!=XVALUE_OBJECT) return UID_INVALID;
    xvalue *regions=EDIT_AS(state,"regions",XVALUE_ARRAY);
    if (xrtValueType(regions)!=XVALUE_ARRAY || xrtValueCount(regions)!=UID_DOCK_REGIONS) return UID_INVALID;
    for (size_t i=0;i<UID_DOCK_REGIONS;++i) {
        xvalue *region=xrtValueArrayEdit(regions,i);
        if (!region) return UID_ERROR;
        const xvalue *root=GET(region,"root");
        if (xrtValueType(root)==XVALUE_NULL) continue;
        xvalue *edit=EDIT_AS(region,"root",XVALUE_OBJECT);
        if (!edit) return UID_INVALID;
        int status=remapTree(edit,map,0);
        if (status) return status;
    }
    int status=remapRows(EDIT_AS(state,"windows",XVALUE_ARRAY),map,allowRemoved);
    return status ? status : remapRows(EDIT_AS(state,"floating",XVALUE_ARRAY),map,allowRemoved);
}

static double number(const xvalue *value)
{
    double real;
    int64 integer;
    if (xrtValueType(value)==XVALUE_FLOAT && xrtValueGetFloat(value,&real)) return real;
    return xrtValueType(value)==XVALUE_INT && xrtValueGetInt(value,&integer) ? (double)integer : 0;
}

typedef struct dock_split_ref {
    xvalue *node;
    int second;
} dock_split_ref;

/* A window's authored side can belong to an ancestor of its current pane.
   For example, the two children of a new vertical stack both remain on the
   right side of the earlier left/right split. */
static int findWindowSplit(xvalue *node,int window,int side,int edit,dock_split_ref *out)
{
    if (xrtValueType(node)!=XVALUE_OBJECT) return 0;
    const xvalue *tabs=GET(node,"tabs");
    if (xrtValueType(tabs)==XVALUE_ARRAY) {
        for (size_t i=0;i<xrtValueCount(tabs);++i) {
            int64 id;
            if (xrtValueGetInt(xrtValueArrayAt(tabs,i),&id) && id==window) return 1;
        }
        return 0;
    }
    xvalue *first=edit ? EDIT_AS(node,"first",XVALUE_OBJECT) : GET(node,"first");
    int second=!findWindowSplit(first,window,side,edit,out);
    if (second && !findWindowSplit(edit ? EDIT_AS(node,"second",XVALUE_OBJECT) : GET(node,"second"),
                                  window,side,edit,out)) return 0;
    if (!out->node) {
        xstrview axis;
        const xvalue *value=GET(node,"axis");
        int horizontal=xrtValueType(value)==XVALUE_STRING && xrtValueGetString(value,&axis) &&
            axis.Size==10 && !memcmp(axis.Data,"horizontal",10);
        int branchSide=horizontal ? (second ? UID_DOCK_BOTTOM : UID_DOCK_TOP) :
            (second ? UID_DOCK_RIGHT : UID_DOCK_LEFT);
        if (branchSide==side) *out=(dock_split_ref){node,second};
    }
    return 1;
}

static dock_split_ref windowSplit(xvalue *state,int index,const uid_dock_window *item,int edit)
{
    dock_split_ref split={0};
    if (item->state!=UID_DOCK_DOCKED || !item->side) return split;
    xvalue *regions=edit ? EDIT_AS(state,"regions",XVALUE_ARRAY) : GET(state,"regions");
    xvalue *region=edit ? xrtValueArrayEdit(regions,(size_t)item->region) : xrtValueArrayAt(regions,item->region);
    if (region) (void)findWindowSplit(edit ? EDIT_AS(region,"root",XVALUE_OBJECT) : GET(region,"root"),
                                     index,item->side,edit,&split);
    return split;
}

static void projectRatios(xvalue *state,uid_dock_windows *windows)
{
    for (int i=0;i<windows->count;++i) {
        dock_split_ref split=windowSplit(state,i,&windows->items[i],0);
        if (!split.node) continue;
        double share=number(GET(split.node,"ratio"));
        windows->items[i].ratio=split.second ? 1-share : share;
    }
}

static int scaleRect(xvalue *rect,double scale)
{
    if (!rect) return UID_OK;
    for (size_t i=0;i<xrtValueCount(rect);++i)
        if (!xrtValueArraySetNew(rect,i,xrtValueFloat(round(number(xrtValueArrayAt(rect,i))*scale)))) return UID_ERROR;
    return UID_OK;
}

static int scaleState(xvalue *state,double scale)
{
    if (scale==1) return UID_OK;
    xvalue *windows=EDIT(state,"windows"),*floating=EDIT(state,"floating");
    for (size_t i=0;i<xrtValueCount(windows);++i) {
        xvalue *row=xrtValueArrayEdit(windows,i);
        if (!row || scaleRect(EDIT_AS(row,"floatRect",XVALUE_ARRAY),scale) ||
            scaleRect(EDIT_AS(row,"lastDockRect",XVALUE_ARRAY),scale) ||
            !SET(row,"minWidth",xrtValueFloat(number(GET(row,"minWidth"))*scale)) ||
            !SET(row,"minHeight",xrtValueFloat(number(GET(row,"minHeight"))*scale))) return UID_ERROR;
    }
    for (size_t i=0;i<xrtValueCount(floating);++i) {
        xvalue *row=xrtValueArrayEdit(floating,i);
        if (!row || scaleRect(EDIT_AS(row,"rect",XVALUE_ARRAY),scale)) return UID_ERROR;
    }
    return UID_OK;
}

int uidDockHasLayout(const uid_document *doc,uid_id id)
{
    uid_value value;
    return doc && uidGetProperty(doc,id,UID_DOCK_LAYOUT_KEY,&value)==UID_OK &&
        value.kind==UID_ARRAY && strcmp(value.text,"[]")!=0;
}

static xvalue *decodeState(const char *layout)
{
    xvalue *array=xrtJsonParse((xstrview){layout,strlen(layout)});
    xstrview text;
    xvalue *state=xrtValueType(array)==XVALUE_ARRAY && xrtValueCount(array)==1 &&
        xrtValueType(xrtValueArrayAt(array,0))==XVALUE_STRING && xrtValueGetString(xrtValueArrayAt(array,0),&text) ?
        xrtJsonParse(text) : NULL;
    xrtValueRelease(array);
    return state;
}

static int prepareState(const char *layout,const uid_dock_windows *windows,float zoom,xvalue **out)
{
    *out=NULL;
    xvalue *state=decodeState(layout);
    if (!state) return UID_INVALID;
    int status=remapState(state,(dock_ids){windows,1},0);
    if (!status) status=scaleState(state,zoom);
    if (!status) *out=state;
    else xrtValueRelease(state);
    return status;
}

int uidDockStateForWindows(const uid_document *doc,uid_id id,const uid_dock_windows *windows,float zoom,xvalue **out)
{
    *out=NULL;
    uid_value value;
    int status=uidGetProperty(doc,id,UID_DOCK_LAYOUT_KEY,&value);
    return status ? status : prepareState(value.text,windows,zoom,out);
}

int uidDockStateForDraft(const uid_document *doc,uid_id id,const uid_dock_windows *windows,float zoom,xvalue **out)
{
    *out=NULL;
    char *edited=NULL,*layout=NULL;
    int status=uidDockWindowsWrite(windows,&edited);
    if (!status) status=uidDockReconcileWindows(doc,id,edited,&layout,NULL);
    if (!status) status=prepareState(layout,windows,zoom,out);
    uidFree(edited);
    uidFree(layout);
    return status;
}

static void projectActiveTree(const xvalue *node,uid_dock_windows *windows,int index)
{
    if (xrtValueType(node)!=XVALUE_OBJECT) return;
    const xvalue *tabs=GET(node,"tabs");
    if (xrtValueType(tabs)!=XVALUE_ARRAY) {
        projectActiveTree(GET(node,"first"),windows,index);
        projectActiveTree(GET(node,"second"),windows,index);
        return;
    }
    int active=(int)number(GET(node,"active"));
    if (index>=0) {
        int found=-1;
        for (size_t i=0;i<xrtValueCount(tabs);++i) {
            int64 window;
            if (xrtValueGetInt(xrtValueArrayAt(tabs,i),&window) && window==index) {
                found=(int)i;
                break;
            }
        }
        if (found<0) return;
        active=found;
    }
    for (size_t i=0;i<xrtValueCount(tabs);++i) {
        int64 window;
        if (xrtValueGetInt(xrtValueArrayAt(tabs,i),&window) && window>=0 && window<windows->count)
            windows->items[window].active=(int)i==active;
    }
}

static void projectActiveFlags(const xvalue *state,uid_dock_windows *windows,int index)
{
    const xvalue *regions=GET(state,"regions");
    for (size_t i=0;i<xrtValueCount(regions);++i)
        projectActiveTree(GET(xrtValueArrayAt(regions,i),"root"),windows,index);
}

int uidDockReadActiveFlags(const uid_document *doc,uid_id id,uid_dock_windows *windows)
{
    if (!uidDockHasLayout(doc,id)) return UID_OK;
    xvalue *state=NULL;
    int status=uidDockStateForWindows(doc,id,windows,1,&state);
    if (!status) projectActiveFlags(state,windows,-1);
    xrtValueRelease(state);
    return status;
}

int uidDockSetDraftActive(const uid_document *doc,uid_id id,uid_dock_windows *windows,int index,int active)
{
    if (index<0 || index>=windows->count) return UID_INVALID;
    if (!uidDockHasLayout(doc,id)) {
        if (active) uidDockActivate(windows,index);
        else windows->items[index].active=0;
        return UID_OK;
    }
    uid_dock_windows draft=*windows;
    /* Resolve any staged moves and removals before finding this tab's peers. */
    if (!active) draft.items[index].active=0;
    xvalue *state=NULL;
    int status=uidDockStateForDraft(doc,id,&draft,1,&state);
    if (!status) {
        windows->items[index].active=active;
        projectActiveFlags(state,windows,-1);
        if (active) projectActiveFlags(state,windows,index);
    }
    xrtValueRelease(state);
    return status;
}

static int encodeState(xvalue *state,char **out)
{
    *out=NULL;
    size_t length;
    char *json=xrtJsonStringify(state,false,&length);
    xvalue *array=xrtValueArray();
    if (array && json && xrtValueArrayAppendNew(array,xrtValueString((xstrview){json,length}))) {
        char *text=xrtJsonStringify(array,false,&length);
        if (text && length<=UID_MAX_ARRAY_BYTES) *out=uid_dup(text);
        xrtFree(text);
    }
    xrtValueRelease(array);
    xrtFree(json);
    return *out ? UID_OK : UID_ERROR;
}

static int readWindows(const uid_document *doc,uid_id id,uid_dock_windows *out)
{
    uid_value value;
    int status=uidGetProperty(doc,id,"windows",&value);
    return status ? status : uidDockWindowsRead(value.text,out);
}

static int sameGroup(const char *a,const char *b)
{
    return a && b ? !_stricmp(a,b) : !a && !b;
}

static int groupNameInUse(const uid_dock_windows *windows,const char *name)
{
    for (int i=0;i<windows->count;++i)
        if (sameGroup(windows->items[i].pane,name)) return 1;
    return 0;
}

/* Keep labels attached to their native pane. After a split, a shared label
   belongs to the pane with the most surviving members using it. */
static int projectGroupNames(uid_dock_windows *windows,const int *anchors)
{
    int counts[UID_MAX_DOCK_WINDOWS]={0},owners[UID_MAX_DOCK_WINDOWS]={0};
    const char *names[UID_MAX_DOCK_WINDOWS]={0};
    for (int i=0;i<windows->count;++i) {
        int anchor=anchors[i];
        if (anchor<0) continue;
        ++counts[anchor];
        const char *name=windows->items[i].pane;
        if (!name || owners[i]) continue;
        int votes[UID_MAX_DOCK_WINDOWS]={0},winner=anchor;
        for (int j=i;j<windows->count;++j)
            if (anchors[j]>=0 && sameGroup(name,windows->items[j].pane)) ++votes[anchors[j]];
        for (int j=0;j<windows->count;++j)
            if (votes[j]>votes[winner] ||
                (votes[j]==votes[winner] && windows->items[j].id<windows->items[winner].id)) winner=j;
        for (int j=i;j<windows->count;++j) {
            if (anchors[j]<0 || !sameGroup(name,windows->items[j].pane)) continue;
            owners[j]=winner+1;
            if (anchors[j]==winner && !names[winner]) names[winner]=windows->items[j].pane;
        }
    }
    char generated[UID_MAX_DOCK_WINDOWS][40];
    for (int i=0;i<windows->count;++i) {
        if (names[i] || counts[i]<2) continue;
        int id=windows->items[i].id;
        snprintf(generated[i],sizeof(generated[i]),"Pane %d",id);
        for (int suffix=2;groupNameInUse(windows,generated[i]);++suffix)
            snprintf(generated[i],sizeof(generated[i]),"Pane %d (%d)",id,suffix);
        names[i]=generated[i];
    }
    for (int i=0;i<windows->count;++i) {
        int anchor=anchors[i];
        if (anchor<0 || owners[i]==anchor+1) continue;
        const char *name=names[anchor];
        uid_dock_window *item=&windows->items[i];
        if (sameGroup(item->pane,name)) continue;
        char *copy=name ? uid_dup(name) : NULL;
        if (name && !copy) return UID_ERROR;
        free(item->pane);
        item->pane=copy;
    }
    return UID_OK;
}

static int projection(xui_widget dock,const xvalue *state,uid_dock_windows *windows)
{
    const xvalue *rows=GET(state,"windows");
    int anchors[UID_MAX_DOCK_WINDOWS];
    for (int i=0;i<windows->count;++i) {
        xui_dock_window_info_t info={.iSize=sizeof(info)};
        int status=xuiDockPanelGetWindowInfo(dock,i,&info);
        if (status) return status;
        uid_dock_window *item=&windows->items[i];
        item->state=info.iState==XUI_DOCK_PANEL_WINDOW_FLOATING ? UID_DOCK_FLOATING :
            info.iState==XUI_DOCK_PANEL_WINDOW_AUTO_HIDE ? UID_DOCK_AUTO_HIDE :
            info.iState==XUI_DOCK_PANEL_WINDOW_DOCKED ? UID_DOCK_DOCKED : UID_DOCK_HIDDEN;
        item->region=item->state==UID_DOCK_DOCKED ? info.iRegion : info.iLastRegion;
        item->side=info.iLastSide>=UID_DOCK_LEFT && info.iLastSide<=UID_DOCK_BOTTOM ? info.iLastSide : 0;
        item->closable=info.bClosable;
        item->locked=!info.bDockable;
        item->active=info.iPane>=0 && xuiDockPanelGetPaneActiveWindow(dock,info.iPane)==i;
        anchors[i]=-1;
        if (item->state==UID_DOCK_DOCKED) {
            anchors[i]=xuiDockPanelGetPaneWindow(dock,info.iPane,0);
            if (anchors[i]<0 || anchors[i]>=windows->count) return UID_INVALID;
        }
        if (item->state==UID_DOCK_FLOATING) {
            const xvalue *rect=GET(xrtValueArrayAt(rows,(size_t)i),"floatRect");
            item->has_bounds=1;
            item->float_x=fmin(8192,fmax(-8192,number(xrtValueArrayAt(rect,0))));
            item->float_y=fmin(8192,fmax(-8192,number(xrtValueArrayAt(rect,1))));
            item->float_width=fmin(8192,fmax(80,number(xrtValueArrayAt(rect,2))));
            item->float_height=fmin(8192,fmax(60,number(xrtValueArrayAt(rect,3))));
        }
    }
    return projectGroupNames(windows,anchors);
}

static int capture(uid_document *doc,uid_id id,xui_widget dock,uid_dock_windows *windows,float zoom,int preserveRules)
{
    xvalue *state=NULL;
    char *layout=NULL,*windowJson=NULL,*regionJson=NULL;
    uid_dock_region rules[UID_DOCK_REGIONS];
    int status=xuiDockPanelSaveState(dock,&state);
    if (!status) status=scaleState(state,1.0/zoom);
    if (!status) status=projection(dock,state,windows);
    if (!status) projectRatios(state,windows);
    if (!status) status=remapState(state,(dock_ids){windows,0},0);
    if (!status) status=encodeState(state,&layout);
    if (!status) status=uidDockWindowsWrite(windows,&windowJson);
    if (!status && preserveRules) status=uidDockRegionsGet(doc,id,rules);
    for (int i=0;!status && i<UID_DOCK_REGIONS;++i) {
        int mode;
        float value;
        status=xuiDockPanelGetRegionSize(dock,i,&mode,&value);
        if (!status && preserveRules) {
            uid_dock_region current=uidDockEffectiveRegion(doc,id,i,rules[i]);
            if (current.mode==UID_DOCK_REGION_DEFAULT ||
                (current.mode==mode && (float)current.size*(mode==UID_DOCK_REGION_PIXEL ? zoom : 1)==value)) continue;
        }
        if (!status) rules[i]=(uid_dock_region){mode,mode==UID_DOCK_REGION_PIXEL ?
            fmin(8192,value/zoom) : fmin(1,value)};
    }
    if (!status) status=uidDockRegionsWrite(rules,&regionJson);
    if (!status) {
        const uid_change changes[]={
            {id,UID_DOCK_LAYOUT_KEY,uidArray("[]")},
            {id,"windows",uidArray(windowJson)},
            {id,"data.regions",uidArray(regionJson)},
            {id,UID_DOCK_LAYOUT_KEY,uidArray(layout)},
        };
        status=uidSetProperties(doc,changes,(int)(sizeof(changes)/sizeof(*changes)));
    }
    uidFree(regionJson);
    uidFree(windowJson);
    uidFree(layout);
    xuiDockPanelStateFree(state);
    return status;
}

static int scratchDock(xui_context ui,const uid_dock_windows *windows,xui_widget *out)
{
    int status=xuiDockPanelCreate(ui,out,NULL);
    for (int i=0;!status && i<windows->count;++i)
        status=xuiDockPanelAddWindow(*out,windows->items[i].title,NULL,NULL);
    return status;
}

int uidDockImportLayout(uid_document *doc,uid_id id,const char *json)
{
    xerror *prior=xrtTakeError();
    xvalue *state=xrtJsonParse((xstrview){json,strlen(json)});
    if (!state) {
        /* XGE ignores an invalid snapshot and uses the window definitions. */
        xrtErrorFree(xrtTakeError());
        xrtSetErrorTake(prior);
        return UID_OK;
    }
    uid_dock_windows windows={0};
    xui_context ui=NULL;
    xui_widget dock=NULL;
    int status=readWindows(doc,id,&windows);
    if (!status) status=xuiCreate(&ui);
    if (!status) status=scratchDock(ui,&windows,&dock);
    if (!status) {
        status=xuiDockPanelLoadState(dock,state);
        if (!status) status=capture(doc,id,dock,&windows,1,0);
        else if (status!=XUI_ERROR_OUT_OF_MEMORY) {
            xrtErrorFree(xrtTakeError());
            status=UID_OK;
        }
    }
    if (ui) xuiDestroy(ui);
    uidDockWindowsClear(&windows);
    xrtValueRelease(state);
    if (prior) xrtSetErrorTake(prior);
    return status;
}

int uidDockCaptureLayout(uid_document *doc,uid_id id,xui_widget dock,float zoom)
{
    uid_dock_windows windows={0};
    int status=readWindows(doc,id,&windows);
    if (!status) status=capture(doc,id,dock,&windows,zoom,1);
    uidDockWindowsClear(&windows);
    return status;
}

static int groupPane(xui_widget dock,const uid_dock_windows *windows,int index)
{
    const uid_dock_window *item=&windows->items[index];
    if (!item->pane) return -1;
    for (int i=0;i<windows->count;++i) {
        if (i==index || windows->items[i].state!=UID_DOCK_DOCKED ||
            windows->items[i].region!=item->region || !sameGroup(windows->items[i].pane,item->pane)) continue;
        xui_dock_window_info_t info={.iSize=sizeof(info)};
        if (xuiDockPanelGetWindowInfo(dock,i,&info)==XUI_OK && info.iPane>=0) return info.iPane;
    }
    return -1;
}

static int samePlacement(const uid_dock_window *a,const uid_dock_window *b)
{
    return a && a->region==b->region && a->side==b->side && sameGroup(a->pane,b->pane) && a->state==b->state;
}

static int updateWindow(xui_widget dock,const uid_dock_windows *windows,int i,const uid_dock_window *old,int splitEdited)
{
    const uid_dock_window *item=&windows->items[i];
    int status=UID_OK;
    int moved=!samePlacement(old,item) || (!splitEdited && old->ratio!=item->ratio);
    if (moved) {
        status=xuiDockPanelSetWindowFlags(dock,i,1,1);
        if (!status && (item->state==UID_DOCK_DOCKED || item->state==UID_DOCK_AUTO_HIDE)) {
            int pane=groupPane(dock,windows,i);
            if (pane>=0) status=xuiDockPanelDockWindowToPane(dock,i,pane);
            else status=xuiDockPanelDockWindow(dock,i,item->region,item->side ? item->side : XUI_DOCK_PANEL_SIDE_FILL,
                (float)item->ratio,NULL);
        }
        if (!status && item->state==UID_DOCK_AUTO_HIDE) status=xuiDockPanelAutoHideWindow(dock,i);
        if (!status && item->state==UID_DOCK_HIDDEN) status=xuiDockPanelHideWindow(dock,i);
    }
    if (!status && item->state==UID_DOCK_FLOATING) {
        uid_dock_bounds rect=uidDockFloatBounds(item),prior=old ? uidDockFloatBounds(old) : rect;
        if (moved || rect.x!=prior.x || rect.y!=prior.y || rect.width!=prior.width || rect.height!=prior.height)
            status=xuiDockPanelFloatWindow(dock,i,(xui_rect_t){rect.x,rect.y,rect.width,rect.height});
    }
    if (!status) status=xuiDockPanelSetWindowFlags(dock,i,item->closable,!item->locked);
    return status;
}

static int applyActiveWindows(xui_widget dock,const uid_dock_windows *old,const uid_dock_windows *windows)
{
    struct pane_selection { int pane, count, requested, changed; };
    struct pane_selection selections[UID_MAX_DOCK_WINDOWS]={0};
    for (int i=0;i<windows->count;++i) {
        if (!windows->items[i].active) continue;
        xui_dock_window_info_t info={.iSize=sizeof(info)};
        int status=xuiDockPanelGetWindowInfo(dock,i,&info);
        if (status) return status;
        if (info.iPane<0) continue;
        int anchor=xuiDockPanelGetPaneWindow(dock,info.iPane,0);
        if (anchor<0 || anchor>=windows->count) return UID_INVALID;
        struct pane_selection *selection=&selections[anchor];
        selection->pane=info.iPane;
        ++selection->count;
        selection->requested=i;
        int prior=uidDockWindowIndex(old,windows->items[i].id);
        if (prior<0 || !old->items[prior].active) selection->changed=i+1;
    }
    /* Older documents can mark several tabs in one pane as active. Honor a new
       request, or a sole selection, and otherwise keep the native active tab. */
    for (int i=0;i<windows->count;++i) {
        const struct pane_selection *selection=&selections[i];
        int active=selection->changed-1;
        if (active<0 && selection->count==1) active=selection->requested;
        if (active<0) continue;
        int status=xuiDockPanelSetPaneActiveWindow(dock,selection->pane,active);
        if (status) return status;
    }
    return UID_OK;
}

/* The window form orders rows globally. Reorder only panes affected by a row move. */
static int reorderTabs(xvalue *node,const uid_dock_windows *old,const uid_dock_windows *windows)
{
    if (!node || xrtValueType(node)==XVALUE_NULL) return UID_OK;
    xvalue *tabs=EDIT_AS(node,"tabs",XVALUE_ARRAY);
    if (!tabs) {
        int status=reorderTabs(EDIT_AS(node,"first",XVALUE_OBJECT),old,windows);
        return status ? status : reorderTabs(EDIT_AS(node,"second",XVALUE_OBJECT),old,windows);
    }
    int order[UID_MAX_DOCK_WINDOWS],before[UID_MAX_DOCK_WINDOWS],count=(int)xrtValueCount(tabs);
    if (count<1 || count>UID_MAX_DOCK_WINDOWS) return UID_INVALID;
    int moved=0;
    for (int i=0;i<count;++i) {
        int64 ordinal;
        if (!xrtValueGetInt(xrtValueArrayAt(tabs,(size_t)i),&ordinal) || ordinal<0 || ordinal>=windows->count) return UID_INVALID;
        order[i]=(int)ordinal;
        before[i]=uidDockWindowIndex(old,windows->items[ordinal].id);
        for (int j=0;j<i;++j)
            if (before[j]>=0 && before[i]>=0 && ((before[j]<before[i])!=(order[j]<order[i]))) moved=1;
    }
    if (!moved) return UID_OK;
    int active=(int)number(GET(node,"active"));
    if (active<0 || active>=count) return UID_INVALID;
    int activeWindow=order[active];
    for (int i=1;i<count;++i) {
        int window=order[i],j=i;
        while (j>0 && order[j-1]>window) { order[j]=order[j-1]; --j; }
        order[j]=window;
    }
    for (int i=0;i<count;++i) {
        if (!xrtValueArraySetNew(tabs,(size_t)i,xrtValueInt(order[i]))) return UID_ERROR;
        if (order[i]==activeWindow && !SET(node,"active",xrtValueInt(i))) return UID_ERROR;
    }
    return UID_OK;
}

int uidDockReconcileWindows(const uid_document *doc,uid_id id,const char *newWindows,char **layout,char **normalizedWindows)
{
    *layout=NULL;
    if (normalizedWindows) *normalizedWindows=NULL;
    uid_dock_windows old={0},windows={0};
    xvalue *state=NULL,*pruned=NULL,*updated=NULL;
    xui_context ui=NULL;
    xui_widget before=NULL,after=NULL;
    int status=readWindows(doc,id,&old);
    if (!status) status=uidDockWindowsRead(newWindows,&windows);
    if (!status) status=uidDockStateForWindows(doc,id,&old,1,&state);
    if (!status && !state) status=UID_INVALID;
    if (!status) status=xuiCreate(&ui);
    if (!status) status=scratchDock(ui,&old,&before);
    if (!status) status=xuiDockPanelLoadState(before,state);
    for (int i=0;!status && i<old.count;++i)
        if (uidDockWindowIndex(&windows,old.items[i].id)<0) status=xuiDockPanelHideWindow(before,i);
    if (!status) status=xuiDockPanelSaveState(before,&pruned);
    if (!status) status=remapState(pruned,(dock_ids){&old,0},0);
    if (!status) status=remapState(pruned,(dock_ids){&windows,1},1);
    int splitEdited[UID_MAX_DOCK_WINDOWS]={0};
    for (int i=0;!status && i<windows.count;++i) {
        const uid_dock_window *item=&windows.items[i];
        int prior=uidDockWindowIndex(&old,item->id);
        if (prior<0 || !samePlacement(&old.items[prior],item) || old.items[prior].ratio==item->ratio) continue;
        dock_split_ref split=windowSplit(pruned,i,item,1);
        if (!split.node) continue;
        double size=item->ratio>0 ? item->ratio : .25;
        double share=split.second ? 1-size : size;
        if (!SET(split.node,"ratio",xrtValueFloat(fmin(.9,fmax(.1,share))))) status=UID_ERROR;
        else splitEdited[i]=1;
    }
    if (!status) status=scratchDock(ui,&windows,&after);
    if (!status) status=xuiDockPanelLoadState(after,pruned);
    for (int i=0;!status && i<windows.count;++i) {
        int prior=uidDockWindowIndex(&old,windows.items[i].id);
        status=updateWindow(after,&windows,i,prior>=0 ? &old.items[prior] : NULL,splitEdited[i]);
    }
    if (!status) status=applyActiveWindows(after,&old,&windows);
    if (!status) status=xuiDockPanelSaveState(after,&updated);
    xvalue *regions=updated ? EDIT(updated,"regions") : NULL;
    for (size_t i=0;!status && i<xrtValueCount(regions);++i) {
        xvalue *region=xrtValueArrayEdit(regions,i);
        if (!region) { status=UID_ERROR; break; }
        status=reorderTabs(EDIT_AS(region,"root",XVALUE_OBJECT),&old,&windows);
    }
    if (!status && normalizedWindows) {
        projectActiveFlags(updated,&windows,-1);
        projectRatios(updated,&windows);
        status=uidDockWindowsWrite(&windows,normalizedWindows);
    }
    if (!status) status=remapState(updated,(dock_ids){&windows,0},0);
    if (!status) status=encodeState(updated,layout);
    if (ui) xuiDestroy(ui);
    xuiDockPanelStateFree(updated);
    xuiDockPanelStateFree(pruned);
    xrtValueRelease(state);
    uidDockWindowsClear(&windows);
    uidDockWindowsClear(&old);
    return status;
}
