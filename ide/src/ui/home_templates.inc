/* Fixed categories; external manifests add definitions, never replace the UI. */
xui_widget xideHomeNewWindow(xide_app* a) {return a && a->homeView ? a->homeView->newWindow:NULL;}
static float templateLineHeight(xide_app* a) {xui_font_metrics_t m={0};a->proxy.fontGetMetrics(&a->proxy,a->uiFont,&m);return fmaxf(20*xideUiFontScale(a),ceilf(m.fLineHeight));}
static int templateDrawText(xide_app* a,xui_draw_context draw,const char* text,xui_rect_t r,uint32_t color,int flags) {
    if(r.fW<=0 || r.fH<=0)return XUI_OK;
    xui_text_item_t item={0};item.iSize=sizeof(item);item.pFont=a->uiFont;item.sText=text;item.iTextSize=-1;item.iFlags=XUI_TEXT_SHAPE_DEFAULT;
    return a->proxy.drawText(&a->proxy,draw,&item,r,color,flags|XUI_TEXT_CLIP);
}
static float templateMeasure(xide_app* a,const char* text,size_t size) {
    xui_text_item_t item={0};item.iSize=sizeof(item);item.pFont=a->uiFont;item.sText=text;item.iTextSize=(int)size;item.iFlags=XUI_TEXT_SHAPE_DEFAULT;xui_vec2_t measured={0};
    return a->proxy.textMeasure(&a->proxy,&item,&measured)==XUI_OK ? measured.fX:0;
}
static size_t templatePrefix(xide_app* a,const char* text,float width) {
    size_t n=strlen(text),at=0,last=0;
    while(at<n){size_t next=at+1;while(next<n&&((unsigned char)text[next]&0xc0)==0x80)++next;if(templateMeasure(a,text,next)>width)break;last=next;at=next;}
    return last;
}
static void templateWrap(xide_app* a,const char* source,float width,char out[2][1024]) {
    out[0][0]=out[1][0]=0;
    for(int line=0;line<2&&*source;++line){size_t n=templatePrefix(a,source,width);if(!n)return;if(n>1000){n=1000;while(n&&((unsigned char)source[n]&0xc0)==0x80)--n;}
        const char* newline=memchr(source,'\n',n);if(newline)n=(size_t)(newline-source);
        if(line==1&&source[n]){float ellipsis=templateMeasure(a,"…",strlen("…"));n=templatePrefix(a,source,fmaxf(0,width-ellipsis));if(n>1000){n=1000;while(n&&((unsigned char)source[n]&0xc0)==0x80)--n;}memcpy(out[line],source,n);strcpy(out[line]+n,"…");return;}
        memcpy(out[line],source,n);out[line][n]=0;source+=n;while(*source==' '||*source=='\n'||*source=='\r')++source;
    }
}
static const xide_template_definition* homeTemplate(xide_app* a,int index) {
    struct xide_home_view* v=a->homeView;return index>=0&&index<v->visibleCount ? &v->templates.items[v->visible[index]]:NULL;
}
static const char* homeTemplateText(xui_widget w,int index,void* user) {(void)w;const xide_template_definition* d=homeTemplate(user,index);return d ? d->title:"";}
static void homeTemplateHeader(xide_app* a,int index,xui_rect_t row,xui_rect_t* title,xui_rect_t* metadata,xui_rect_t* link) {
    struct xide_home_view* v=a->homeView;int id=v->visible[index];float s=xideUiFontScale(a),line=templateLineHeight(a),gap=10*s;
    float x=row.fX+124*s,width=fmaxf(0,row.fW-136*s),top=row.fY+(row.fH-(3*line+6*s))/2;
    float linkWidth=fminf(width,v->headers[id].link),available=fmaxf(0,width-(linkWidth ? linkWidth+gap:0));
    float metaWidth=fminf(v->headers[id].metadata,available*0.45f),titleWidth=fminf(v->headers[id].title,fmaxf(0,available-(metaWidth ? metaWidth+gap:0)));
    *title=(xui_rect_t){x,top,titleWidth,line};*metadata=(xui_rect_t){x+titleWidth+(metaWidth ? gap:0),top,metaWidth,line};*link=(xui_rect_t){x+width-linkWidth,top,linkWidth,line};
}
static char* homeTemplatesPath(xide_app* a) {
    char* dir=a->preferences.path ? xidePathDirectory(a->preferences.path):NULL;
    char* root=dir ? xidePathResolve(dir,"templates"):NULL;
    free(dir);return root;
}
static void homeTemplatesFolder(xui_widget w,void* user) {
    (void)w;xide_app* a=user;
    char* path=homeTemplatesPath(a);
    wchar_t* wide=path && xideIoCreateDirectories(path) ? xidePathNativeWide(path):NULL;
    if(!wide || (INT_PTR)ShellExecuteW(NULL,L"open",wide,NULL,NULL,SW_SHOWNORMAL)<=32)
        xideMessageShow(a,"模板目录","无法打开设置旁的 templates 目录。",XUI_MSGBOX_ICON_ERROR);
    free(wide);free(path);
}
static void homeTemplatesRefresh(xui_widget w,void* user) {
    (void)w;xide_app* a=user;
    if(!xideTemplateViewBusy(a)){a->homeView->rescan=1;xgeRenderRequest();}
}
static int homeTemplateContains(const char* text,const char* query) {
    if(!query || !*query)return 1;
    if(!text)return 0;
    size_t length=strlen(query);
    for(;*text;++text)if(!_strnicmp(text,query,length))return 1;
    return 0;
}
static int homeTemplateMatches(const xide_template_definition* d,const char* q) {
    return homeTemplateContains(d->title,q)||homeTemplateContains(d->description,q)||
        homeTemplateContains(d->category,q)||homeTemplateContains(d->author,q)||homeTemplateContains(d->id,q);
}
static void homeTemplateIcon(xide_app* a,int i) {
    struct xide_home_view* v=a->homeView;
    if(v->iconTried[i])return;
    v->iconTried[i]=1;
    const xide_template_definition* d=&v->templates.items[i];
    char name[256];
    snprintf(name,sizeof(name),"data/template-icons/%s.png",d->builtin ? d->icon:d->kind==XIDE_TEMPLATE_PROJECT ? "blank":"script");
    char* path=d->builtin||!*d->icon ? (v->iconRoot ? xidePathResolve(v->iconRoot,name):NULL):xidePathResolve(d->root,d->icon);
    if(!path)return;
    xui_surface icon=NULL;xui_surface_desc_t desc={0};
    int result=xidePathHasExtension(path,".svg") ? a->proxy.surfaceLoadSvgFile(&a->proxy,&icon,path,384,288,0):a->proxy.surfaceLoadFile(&a->proxy,&icon,path,0);
    free(path);
    if(result==XUI_OK && icon && a->proxy.surfaceGetDesc(&a->proxy,icon,&desc)==XUI_OK && desc.iWidth>0 && desc.iHeight>0){
        v->icons[i]=icon;v->iconSources[i]=(xui_rect_t){0,0,(float)desc.iWidth,(float)desc.iHeight};
    }else if(icon)a->proxy.surfaceDestroy(&a->proxy,icon);
}
static int homeTemplateRow(xui_widget w,int index,xui_draw_context draw,xui_rect_t r,int state,void* user) {
    (void)w;xide_app* a=user;struct xide_home_view* v=a->homeView;const xide_template_definition* d=homeTemplate(a,index);if(!d)return XUI_OK;
    float s=xideUiFontScale(a),pad=12*s,iconW=96*s,iconH=72*s,gap=16*s,line=templateLineHeight(a);uint32_t text=ideThemeColor(a->theme,IDE_TEXT);
    if(state&(XUI_LIST_ITEM_SELECTED|XUI_LIST_ITEM_HOVER)){uint32_t color=ideThemeColor(a->theme,(state&XUI_LIST_ITEM_SELECTED) ? IDE_SELECTION:IDE_HOVER);TRY(a->proxy.drawRectFill(&a->proxy,draw,r,color));}
    int id=v->visible[index];homeTemplateIcon(a,id);xui_surface image=v->icons[id];
    if(image){xui_rect_t src=v->iconSources[id];float factor=fminf(iconW/src.fW,iconH/src.fH),width=src.fW*factor,height=src.fH*factor;TRY(a->proxy.drawSurface(&a->proxy,draw,image,src,(xui_rect_t){r.fX+pad+(iconW-width)/2,r.fY+(r.fH-height)/2,width,height},XUI_COLOR_WHITE,0));}
    float x=r.fX+pad+iconW+gap,width=fmaxf(0,r.fW-2*pad-iconW-gap);xui_rect_t title,meta,link;homeTemplateHeader(a,index,r,&title,&meta,&link);
    char metadata[256];snprintf(metadata,sizeof(metadata),"%s%s%s",d->author,*d->author&&*d->version ? " · ":"",d->version);
    TRY(templateDrawText(a,draw,d->title,title,text,XUI_TEXT_ALIGN_LEFT));
    TRY(templateDrawText(a,draw,metadata,meta,ideThemeColor(a->theme,IDE_MUTED),XUI_TEXT_ALIGN_LEFT));
    if(link.fW>0){uint32_t color=ideThemeColor(a->theme,IDE_ACCENT);TRY(templateDrawText(a,draw,"点击查看说明",link,color,XUI_TEXT_ALIGN_RIGHT));TRY(a->proxy.drawRectFill(&a->proxy,draw,(xui_rect_t){link.fX,link.fY+link.fH-2,link.fW,1},color));}
    for(int i=0;i<2;++i)TRY(templateDrawText(a,draw,v->descriptions[id][i],(xui_rect_t){x,title.fY+line+6*s+i*line,width,line},text,XUI_TEXT_ALIGN_LEFT));
    if(state&XUI_LIST_ITEM_FOCUS)TRY(a->proxy.drawRectStroke(&a->proxy,draw,(xui_rect_t){r.fX+1,r.fY+1,r.fW-2,r.fH-2},1,ideThemeColor(a->theme,IDE_BORDER)));
    return 1;
}
static int homeTemplateCategory(enum xide_template_kind kind){return kind==XIDE_TEMPLATE_WORKSPACE ? 4:kind==XIDE_TEMPLATE_PROJECT ? 2:3;}
static int homeCategoryIcon(xui_widget w,int id,xui_draw_context draw,xui_rect_t r,int state,void* user) {
    (void)w;(void)state;xide_app* a=user;struct xide_home_view* v=a->homeView;
    if(id>=100&&id-100<v->categoryCount)id=homeTemplateCategory(v->templates.items[v->categoryDefinition[id-100]].kind);
    int kind=id==1 ? 0:id==4 ? 3:id==3 ? 2:1;xui_surface icon=v->categoryIcons[kind];if(!icon)return 0;
    xui_surface_desc_t desc={0};TRY(a->proxy.surfaceGetDesc(&a->proxy,icon,&desc));
    TRY(a->proxy.drawSurface(&a->proxy,draw,icon,(xui_rect_t){0,0,desc.iWidth,desc.iHeight},(xui_rect_t){r.fX,r.fY+(r.fH-16)/2,16,16},XUI_COLOR_WHITE,0));return 1;
}
static int homeTemplateLinkAt(xide_app* a,int x,int y) {
    xui_widget list=xideHomeControl(a,XIDE_HOME_TEMPLATES);xui_rect_t world=xuiWidgetGetWorldRect(list);x-=world.fX;y-=world.fY;
    int index=xuiListViewGetItemAt(list,x,y);if(index<0)return -1;
    xui_rect_t title,metadata,link;homeTemplateHeader(a,index,xuiListViewGetItemRect(list,index),&title,&metadata,&link);
    return link.fW>0&&x>=link.fX&&x<link.fX+link.fW&&y>=link.fY&&y<link.fY+link.fH ? index:-1;
}
static int homeTemplateCursor(xui_widget w,int x,int y,void* user) {(void)w;return homeTemplateLinkAt(user,x,y)>=0 ? XUI_CURSOR_HAND:XUI_CURSOR_INHERIT;}
static void homeTemplateCancelLink(xide_app* a) {
    struct xide_home_view* v=a->homeView;if(!v->linkPressed)return;v->linkPressed=0;
    if(xuiGetPointerCaptureEx(a->context,v->linkPointer,v->linkPointerType)==v->picker)xuiReleasePointerCaptureEx(a->context,v->linkPointer,v->linkPointerType,v->picker);
}
static int homeTemplatePointer(xui_widget w,const xui_event_t* e,void* user) {
    xide_app* a=user;struct xide_home_view* v=a->homeView;if(e->iPhase==XUI_EVENT_PHASE_BUBBLE)return XUI_OK;
    if(e->iType==XUI_EVENT_POINTER_CAPTURE_LOST){v->linkPressed=0;return XUI_OK;}
    if(e->iButton!=XUI_POINTER_BUTTON_LEFT)return XUI_OK;
    int hit=homeTemplateLinkAt(a,e->fX,e->fY);
    if(e->iType==XUI_EVENT_POINTER_DOWN&&hit>=0){v->linkPressed=hit+1;v->linkPointer=e->iPointerId;v->linkPointerType=e->iPointerType;TRY(xuiSetPointerCaptureEx(a->context,e->iPointerId,e->iPointerType,w));return XUI_EVENT_DISPATCH_STOP;}
    if(e->iType==XUI_EVENT_POINTER_UP&&v->linkPressed&&v->linkPointer==e->iPointerId&&v->linkPointerType==e->iPointerType){int pressed=v->linkPressed-1;v->linkPressed=0;TRY(xuiReleasePointerCaptureEx(a->context,e->iPointerId,e->iPointerType,w));if(hit==pressed){const xide_template_definition* d=homeTemplate(a,hit);wchar_t url[2049];if(d&&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,d->website,-1,url,2049)){if((INT_PTR)ShellExecuteW(NULL,L"open",url,NULL,NULL,SW_SHOWNORMAL)<=32)xideMessageShow(a,"模板说明","无法打开浏览器，请检查默认浏览器设置。",XUI_MSGBOX_ICON_ERROR);}}return XUI_EVENT_DISPATCH_STOP;}
    return hit>=0&&(e->iType==XUI_EVENT_POINTER_DOUBLE_CLICK||e->iType==XUI_EVENT_POINTER_CLICK) ? XUI_EVENT_DISPATCH_STOP:XUI_OK;
}
static char* templateHistoryFile(xide_app* a)
{
    char* settings=a->preferences.path ? xidePathDirectory(a->preferences.path):NULL;
    char* path=settings ? xidePathResolveLexical(settings,"recent-templates.json"):NULL;
    free(settings);return path;
}
static void loadTemplateHistory(xide_app* a)
{
    struct xide_home_view* v=a->homeView;
    if(v->historyLoaded)return;
    v->historyLoaded=1;
    /* History is optional. File and JSON failures must not escape the XUI callback. */
    xerror* prior=xrtTakeError();
    char* path=templateHistoryFile(a);
    size_t length=0;
    unsigned char* raw=path && xideIoExists(path) ? xideIoReadAllLimit(path,4096,&length):NULL;
    xvalue* recent=raw ? xrtJsonParse((xstrview){(const char*)raw,length}):NULL;
    for(size_t i=0;recent && i<8 && i<xrtValueCount(recent);++i){
        xstrview id={0};
        if(xrtValueGetString(xrtValueArrayGet(recent,i),&id) && id.Size && id.Size<=128 && id.Size==strlen(id.Data)){
            int duplicate=0;
            for(int j=0;j<v->recentCount;++j)if(!strcmp(v->recentIds[j],id.Data))duplicate=1;
            if(!duplicate)memcpy(v->recentIds[v->recentCount++],id.Data,id.Size+1);
        }
    }
    xrtValueRelease(recent);xrtFree(raw);free(path);
    xrtErrorFree(xrtTakeError());xrtSetErrorTake(prior);
}
void xideHomeRememberTemplate(xide_app* a,const char* id)
{
    struct xide_home_view* v=a->homeView;
    if(!v || !id || !*id || strlen(id)>128)return;
    loadTemplateHistory(a);
    int at=0;
    while(at<v->recentCount && strcmp(v->recentIds[at],id))++at;
    if(at==v->recentCount && at<8)++v->recentCount;
    if(at==8)--at;
    memmove(v->recentIds[1],v->recentIds[0],(size_t)at*sizeof(v->recentIds[0]));
    strcpy(v->recentIds[0],id);
    xerror* prior=xrtTakeError();
    char* path=templateHistoryFile(a);
    xvalue* recent=xrtValueArray();
    int ok=path && recent;
    for(int i=0;ok && i<v->recentCount;++i)
        ok=xrtValueArrayAppendNew(recent,xrtValueString(xrtStrView(v->recentIds[i])));
    size_t len=0;char* bytes=ok ? xrtJsonStringify(recent,false,&len):NULL;
    if(bytes)xideIoWriteAtomic(path,(xbytesview){(unsigned char*)bytes,len});
    xrtFree(bytes);xrtValueRelease(recent);free(path);
    xrtErrorFree(xrtTakeError());xrtSetErrorTake(prior);
}
static void homeNewSelected(xui_widget w,int index,void* user) {
    (void)w;xide_app* a=user;struct xide_home_view* v=a->homeView;
    const xide_template_definition* d=homeTemplate(a,index);
    if(xideTemplateViewBusy(a))return;
    int embed=v->widePicker && d && (!d->builtin || d->kind!=XIDE_TEMPLATE_FILE);
    if(embed)embed=xideTemplateViewMount(a,d,v->newWindow,v->picker);
    if(!embed && v->embedded)xideTemplateViewUnmount(a);
    v->embedded=embed;
    xuiWidgetSetVisible(v->controls[XIDE_HOME_CREATE],!embed);
    xuiWidgetSetVisible(v->controls[XIDE_HOME_CANCEL],!embed);
    xuiLabelSetText(xideHomeControl(a,XIDE_HOME_TEMPLATE_DESCRIPTION),d ? d->description:"没有匹配的模板，请更换关键词或分类。");
    xuiButtonSetText(xideHomeControl(a,XIDE_HOME_CREATE),d&&d->kind==XIDE_TEMPLATE_WORKSPACE ? "创建工作空间…":d&&d->kind==XIDE_TEMPLATE_PROJECT ? "创建工程…":"创建文件");xuiWidgetSetEnabled(xideHomeControl(a,XIDE_HOME_CREATE),d!=NULL);
}
static void homeCategorySelected(xui_widget w,int category,void* user) {
    (void)w;xide_app* a=user;struct xide_home_view* v=a->homeView;homeTemplateCancelLink(a);v->category=category;v->visibleCount=0;const xide_template_definition* sub=category>=100&&category-100<v->categoryCount ? &v->templates.items[v->categoryDefinition[category-100]]:NULL;
    const char* q=xuiEditGetText(v->controls[XIDE_HOME_SEARCH]);
    if(category==6){
        for(int r=0;r<v->recentCount;++r)for(size_t i=0;i<v->templates.count;++i){
            const xide_template_definition* d=&v->templates.items[i];
            if(!strcmp(d->id,v->recentIds[r]) && homeTemplateMatches(d,q))v->visible[v->visibleCount++]=(int)i;
        }
    }else for(int pass=0;pass<2;++pass)for(size_t i=0;i<v->templates.count;++i){
        const xide_template_definition* d=&v->templates.items[i];
        int priority=d->builtin&&d->kind==XIDE_TEMPLATE_PROJECT&&!strcmp(d->id,"console");
        if(priority!=!pass || !homeTemplateMatches(d,q))continue;
        if(category==1 || (category==5&&!d->builtin) || category==homeTemplateCategory(d->kind) ||
           (sub&&d->kind==sub->kind&&!strcmp(d->category,sub->category)))
            v->visible[v->visibleCount++]=(int)i;
    }
    xui_widget list=v->controls[XIDE_HOME_TEMPLATES];
    xuiListViewSetVirtualItems(list,v->visibleCount,homeTemplateText,a);
    xuiListViewSetSelected(list,v->visibleCount ? 0:-1);
    xuiListViewSetScroll(list,0);homeNewSelected(NULL,v->visibleCount ? 0:-1,a);xgeRenderRequest();
}
static int homeSearchChanged(xui_widget w,const xui_edit_event_t* event,void* user){
    xide_app* a=user;
    if(event->iType==XUI_EDIT_EVENT_TEXT_CHANGED && !xideTemplateViewBusy(a))
        homeCategorySelected(w,a->homeView->category,a);
    return XUI_OK;
}
static void homeNewClose(xui_widget w,void* user) {(void)w;xide_app* a=user;if(xideTemplateViewBusy(a)){xideTemplateViewCancel(a);return;}homeTemplateCancelLink(a);xideDialogSetOpen(xideHomeNewWindow(a),0);xideActionsRefresh(a);xgeRenderRequest();}
static void homeNewCreate(xui_widget w,void* user) {
    (void)w;xide_app* a=user;if(!xideDialogIsOpen(xideHomeNewWindow(a)))return;
    const xide_template_definition* d=homeTemplate(a,xuiListViewGetSelected(xideHomeControl(a,XIDE_HOME_TEMPLATES)));if(!d)return;
    if(a->homeView->embedded){
        xui_widget first=xideTemplateViewControl(a,XIDE_TEMPLATE_NAME);
        if(first)xuiSetFocusWidget(a->context,first);
        return;
    }
    if(d->kind!=XIDE_TEMPLATE_FILE||!d->builtin){if(xideTemplateViewOpenDefinition(a,d))xideDialogSetOpen(xideHomeNewWindow(a),0);else xuiLabelSetText(xideHomeControl(a,XIDE_HOME_TEMPLATE_DESCRIPTION),"无法打开创建表单；请先应用／取消工程属性草稿，或重新打开新建窗口。");return;}
    xide_model_error error={0};xide_document* doc=xideDocumentNew(&a->documents,d->language,&error);
    if(!doc){xideMessageShow(a,"新建文件",error.message,XUI_MSGBOX_ICON_ERROR);return;}
    xideDialogSetOpen(xideHomeNewWindow(a),0);if(xideEditorShow(a,doc)!=XUI_OK){xideDocumentClose(doc,1,NULL);xideDialogSetOpen(xideHomeNewWindow(a),1);}else xideHomeRememberTemplate(a,d->id);
    xideActionsRefresh(a);xgeRenderRequest();
}
static void homeNewActivate(xui_widget w,int index,int button,void* user) {(void)index;(void)button;homeNewCreate(w,user);}
static int homeNewPickerLayout(xui_widget picker,xui_rect_t area,void* user) {
    xide_app* a=user;struct xide_home_view* v=a->homeView;float s=xideUiFontScale(a),gap=12*s;
    if(picker!=v->picker || !v->controls[XIDE_HOME_CATEGORY] ||
       xuiWidgetGetParent(v->controls[XIDE_HOME_CATEGORY])!=picker)return XUI_OK;
    if(v->embedded){
        float form=fminf(590*s,area.fW*0.46f);
        TRY(xideDialogArrangeEmbedded(xideTemplateViewWindow(a),(xui_rect_t){area.fX+area.fW-form,area.fY,form,area.fH}));
        area.fW=fmaxf(0,area.fW-form-gap);
    }
    float left=fminf(172*s,area.fW*0.26f),right=fmaxf(0,area.fW-left-gap),text=fmaxf(0,right-24*s-96*s-16*s-16*s);
    if(v->templateScale!=s||v->templateFont!=a->uiFont||fabsf(v->descriptionWidth-text)>0.5f){for(size_t i=0;i<v->templates.count;++i){const xide_template_definition* d=&v->templates.items[i];char metadata[256];snprintf(metadata,sizeof(metadata),"%s%s%s",d->author,*d->author&&*d->version ? " · ":"",d->version);v->headers[i].title=ceilf(templateMeasure(a,d->title,strlen(d->title)));v->headers[i].metadata=ceilf(templateMeasure(a,metadata,strlen(metadata)));v->headers[i].link=*d->website ? ceilf(templateMeasure(a,"点击查看说明",strlen("点击查看说明"))):0;templateWrap(a,d->description,text,v->descriptions[i]);}v->descriptionWidth=text;v->templateScale=s;v->templateFont=a->uiFont;xuiListViewSetItemHeight(v->controls[XIDE_HOME_TEMPLATES],24*s+fmaxf(72*s,3*templateLineHeight(a)+6*s));xuiTreeViewSetMetrics(v->controls[XIDE_HOME_CATEGORY],28*s,18*s,4*s,1);}
    TRY(xuiLayoutArrangeChild(picker,v->controls[XIDE_HOME_CATEGORY],(xui_rect_t){area.fX,area.fY,left,area.fH}));
    return xuiLayoutArrangeChild(picker,v->controls[XIDE_HOME_TEMPLATES],(xui_rect_t){area.fX+left+gap,area.fY,right,area.fH});
}
static int homeTemplatesLoad(xide_app* a) {
    struct xide_home_view* v=a->homeView;if(v->templatesLoaded)return XUI_OK;
    char* root=homeTemplatesPath(a);xide_model_error error={0};
    int okay=v->templates.count || xideTemplateRegistryLoad(&v->templates,root,&error);
    free(root);if(!okay)return XUI_ERROR;
    v->descriptions=calloc(v->templates.count,sizeof(*v->descriptions));if(!v->descriptions)return XUI_ERROR_OUT_OF_MEMORY;
    wchar_t binary[32768];char utf8[32768*3];DWORD got=GetModuleFileNameW(NULL,binary,32768);char* exe=NULL;if(got&&WideCharToMultiByte(CP_UTF8,0,binary,-1,utf8,sizeof(utf8),NULL,NULL))exe=xidePathDirectory(utf8);
    v->iconRoot=exe;
    const char* categoryNames[]={"tree-local","tree-project","tree-file","tree-workspace"};for(int i=0;i<4;++i){char name[128];snprintf(name,sizeof(name),"data/template-icons/%s%s.png",categoryNames[i],a->dpiScale>1 ? "@2x":"");char* path=exe ? xidePathResolve(exe,name):NULL;if(path){int result=a->proxy.surfaceLoadFile(&a->proxy,&v->categoryIcons[i],path,0);if(result!=XUI_OK)v->categoryIcons[i]=NULL;free(path);}}
    v->templatesLoaded=1;return XUI_OK;
}
static int homeNewBuild(xide_app* a) {
    struct xide_home_view* v=a->homeView;TRY(homeTemplatesLoad(a));
    TRY(xideDialogCreate(a,&v->newWindow,"新建",v->widePicker?1340:930,v->widePicker?700:620,14));TRY(xuiWidgetAddChild(a->root,v->newWindow));TRY(xideDialogSetCancel(v->newWindow,homeNewClose,a));TRY(xideDialogFormBegin(v->newWindow,760,480));
    TRY(xuiWidgetCreate(a->context,&v->picker));TRY(xuiWidgetSetLayoutType(v->picker,XUI_LAYOUT_MANUAL));
    TRY(xuiWidgetSetEventCallback(v->picker,homeTemplatePointer,a));TRY(xuiWidgetSetCursorQueryCallback(v->picker,homeTemplateCursor,a));
    v->categoryCount=0;xui_tree_view_node_t nodes[261]={0};nodes[0]=(xui_tree_view_node_t){.iId=1,.iParent=-1,.sText="本地模板",.bExpanded=1,.bEnabled=1,.bHasChildren=1,.bIconReserved=1};nodes[1]=(xui_tree_view_node_t){.iId=2,.iParent=1,.sText="工程",.bExpanded=1,.bEnabled=1,.bIconReserved=1};nodes[2]=(xui_tree_view_node_t){.iId=3,.iParent=1,.sText="独立文件",.bExpanded=1,.bEnabled=1,.bIconReserved=1};
    nodes[3]=(xui_tree_view_node_t){.iId=4,.iParent=1,.sText="工作空间",.bExpanded=1,.bEnabled=1,.bIconReserved=1};
    nodes[4]=(xui_tree_view_node_t){.iId=5,.iParent=1,.sText="自定义模板",.bEnabled=1,.bIconReserved=1};
    loadTemplateHistory(a);
    nodes[5]=(xui_tree_view_node_t){.iId=6,.iParent=1,.sText="最近使用",.bEnabled=1,.bIconReserved=1};
    for(size_t i=XIDE_TEMPLATE_BUILTIN_COUNT;i<v->templates.count;++i){const xide_template_definition* d=&v->templates.items[i];if(!*d->category)continue;int duplicate=0;for(int j=0;j<v->categoryCount;++j){const xide_template_definition* old=&v->templates.items[v->categoryDefinition[j]];if(old->kind==d->kind&&!strcmp(old->category,d->category))duplicate=1;}if(duplicate)continue;int n=v->categoryCount++;v->categoryDefinition[n]=(int)i;nodes[n+6]=(xui_tree_view_node_t){.iId=100+n,.iParent=homeTemplateCategory(d->kind),.sText=d->category,.bEnabled=1,.bIconReserved=1};nodes[homeTemplateCategory(d->kind)-1].bHasChildren=1;}
    xui_tree_view_desc_t tree={0};tree.iSize=sizeof(tree);tree.pFont=a->uiFont;tree.arrNodes=nodes;tree.iNodeCount=6+v->categoryCount;tree.iSelectedId=2;tree.fItemHeight=28*xideUiFontScale(a);
    TRY(xuiTreeViewCreate(a->context,&v->controls[XIDE_HOME_CATEGORY],&tree));TRY(xuiWidgetAddChild(v->picker,v->controls[XIDE_HOME_CATEGORY]));TRY(xuiTreeViewSetSelect(v->controls[XIDE_HOME_CATEGORY],homeCategorySelected,a));TRY(xuiTreeViewSetIconRenderer(v->controls[XIDE_HOME_CATEGORY],homeCategoryIcon,a));
    xui_list_view_desc_t list={0};list.iSize=sizeof(list);list.pFont=a->uiFont;list.fItemHeight=96*xideUiFontScale(a);
    TRY(xuiListViewCreate(a->context,&v->controls[XIDE_HOME_TEMPLATES],&list));TRY(xuiWidgetAddChild(v->picker,v->controls[XIDE_HOME_TEMPLATES]));TRY(xuiListViewSetSelect(v->controls[XIDE_HOME_TEMPLATES],homeNewSelected,a));TRY(xuiListViewSetActivate(v->controls[XIDE_HOME_TEMPLATES],homeNewActivate,a));TRY(xuiListViewSetItemRenderer(v->controls[XIDE_HOME_TEMPLATES],homeTemplateRow,a));TRY(xuiWidgetSetLayoutChildrenCallback(v->picker,homeNewPickerLayout,a));TRY(xuiWidgetSetCursorQueryCallback(xuiListViewGetViewportWidget(v->controls[XIDE_HOME_TEMPLATES]),homeTemplateCursor,a));
    xui_label_desc_t label={0};label.iSize=sizeof(label);label.pFont=a->uiFont;label.iWrapMode=XUI_TEXT_WRAP_WORD;TRY(xuiLabelCreate(a->context,&v->controls[XIDE_HOME_TEMPLATE_DESCRIPTION],&label));
    const char* titles[]={"关闭","创建工程…"};int ids[]={XIDE_HOME_CANCEL,XIDE_HOME_CREATE};for(int i=0;i<2;++i){xui_button_desc_t d={0};d.iSize=sizeof(d);d.pFont=a->uiFont;d.sText=titles[i];TRY(xuiButtonCreate(a->context,&v->controls[ids[i]],&d));TRY(xuiButtonSetClick(v->controls[ids[i]],i==0 ? homeNewClose:homeNewCreate,a));}
    xui_input_desc_t query={.iSize=sizeof(query),.pFont=a->uiFont,.sPlaceholder="搜索模板名称、说明、分类或作者"};
    TRY(xuiInputCreate(a->context,&v->controls[XIDE_HOME_SEARCH],&query));
    TRY(xuiEditSetEvent(v->controls[XIDE_HOME_SEARCH],homeSearchChanged,a));
    xui_button_desc_t b={.iSize=sizeof(b),.pFont=a->uiFont,.sText="模板目录"};
    TRY(xuiButtonCreate(a->context,&v->controls[XIDE_HOME_TEMPLATE_FOLDER],&b));
    TRY(xuiButtonSetClick(v->controls[XIDE_HOME_TEMPLATE_FOLDER],homeTemplatesFolder,a));
    b.sText="重新扫描";
    TRY(xuiButtonCreate(a->context,&v->controls[XIDE_HOME_RESCAN],&b));
    TRY(xuiButtonSetClick(v->controls[XIDE_HOME_RESCAN],homeTemplatesRefresh,a));
    TRY(xideDialogFormField(v->newWindow,"搜索",v->controls[XIDE_HOME_SEARCH],v->controls[XIDE_HOME_TEMPLATE_FOLDER],v->controls[XIDE_HOME_RESCAN]));
    TRY(xideDialogFormBlock(v->newWindow,v->picker,300,1));TRY(xideDialogFormBlock(v->newWindow,v->controls[XIDE_HOME_TEMPLATE_DESCRIPTION],0,0));
    if(*v->templates.issues)TRY(xideDialogFormText(v->newWindow,v->templates.issues));
    xui_widget buttons[]={v->controls[XIDE_HOME_CANCEL],v->controls[XIDE_HOME_CREATE]};TRY(xideDialogFormActions(v->newWindow,buttons,2));TRY(xideDialogFormEnd(v->newWindow));TRY(xuiWidgetSetDefaultAction(v->newWindow,homeNewCreate,a));return XUI_OK;
}
static void homeNewReset(xide_app* a) {
    struct xide_home_view* v=a->homeView;
    if(v->picker)xuiWidgetSetLayoutChildrenCallback(v->picker,NULL,NULL);
    if(v->embedded || !xideTemplateViewIsOpen(a))xideTemplateViewUnmount(a);
    if(v->newWindow){xideDialogSetOpen(v->newWindow,0);xideDialogDestroy(v->newWindow);}
    v->newWindow=NULL;v->picker=NULL;v->embedded=0;
    for(int i=XIDE_HOME_CATEGORY;i<XIDE_HOME_CONTROL_COUNT;++i)v->controls[i]=NULL;
}
static void homeNewLayout(xide_app* a) {
    struct xide_home_view* v=a->homeView;
    if(!v || !v->newWindow)return;
    xideDialogSetMaxSize(v->newWindow,a->viewportWidth-32,a->viewportHeight-32);
    if(!xideDialogIsOpen(v->newWindow))return;
    int busy=xideTemplateViewBusy(a);
    int controls[]={XIDE_HOME_SEARCH,XIDE_HOME_TEMPLATE_FOLDER,XIDE_HOME_RESCAN,XIDE_HOME_CATEGORY,XIDE_HOME_TEMPLATES};
    for(size_t i=0;i<sizeof(controls)/sizeof(controls[0]);++i)xuiWidgetSetEnabled(v->controls[controls[i]],!busy);
    if(!v->rescan || busy)return;
    v->rescan=0;
    xide_template_registry next={0};xide_model_error error={0};
    char* root=homeTemplatesPath(a);
    int ok=xideTemplateRegistryLoad(&next,root,&error);
    free(root);
    if(!ok){
        xideTemplateRegistryClear(&next);
        xuiLabelSetText(v->controls[XIDE_HOME_TEMPLATE_DESCRIPTION],"扫描失败，已保留上一次可用的模板。");
        return;
    }
    homeNewReset(a);
    for(size_t i=0;i<v->templates.count;++i)if(v->icons[i])a->proxy.surfaceDestroy(&a->proxy,v->icons[i]);
    for(int i=0;i<4;++i)if(v->categoryIcons[i])a->proxy.surfaceDestroy(&a->proxy,v->categoryIcons[i]);
    memset(v->icons,0,sizeof(v->icons));memset(v->iconTried,0,sizeof(v->iconTried));
    memset(v->categoryIcons,0,sizeof(v->categoryIcons));
    free(v->iconRoot);free(v->descriptions);xideTemplateRegistryClear(&v->templates);
    v->templates=next;v->templatesLoaded=0;v->descriptionWidth=0;
    xideHomeNewTemplate(a,XIDE_TEMPLATE_PROJECT);
}
int xideHomeNewTemplate(xide_app* a,enum xide_template_kind kind) {
    if(!xideActionQuery(a,XIDE_ACTION_NEW).enabled)return 0;
    struct xide_home_view* v=a->homeView;if(!v)return 0;
    int wide=a->viewportWidth>=1320*xideUiFontScale(a) && a->viewportHeight>=650*xideUiFontScale(a);
    if(v->newWindow && wide!=v->widePicker)homeNewReset(a);
    v->widePicker=wide;
    if(!v->newWindow&&homeNewBuild(a)!=XUI_OK){xideDialogDestroy(v->newWindow);v->newWindow=NULL;v->picker=NULL;for(int i=XIDE_HOME_CATEGORY;i<XIDE_HOME_CONTROL_COUNT;++i)v->controls[i]=NULL;xideMessageShow(a,"新建","无法加载模板选择窗口，请重试。",XUI_MSGBOX_ICON_ERROR);return 0;}
    xuiEditSetText(v->controls[XIDE_HOME_SEARCH],"");
    int category=homeTemplateCategory(kind);
    xuiTreeViewSetSelected(v->controls[XIDE_HOME_CATEGORY],category);homeCategorySelected(NULL,category,a);homeNewLayout(a);xideDialogSetScroll(v->newWindow,0,0);xideDialogSetOpen(v->newWindow,1);xuiSetFocusWidget(a->context,v->controls[XIDE_HOME_TEMPLATES]);xideActionsRefresh(a);xgeRenderRequest();return 1;
}
