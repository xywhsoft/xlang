#include "ui/home_view.h"
#include "ui/symbol_rename_view.h"
#include "ui/main_toolbar.h"
#include "services/execution_target.h"
#include "services/ui_font.h"
#include "ui/configuration_view.h"
#include "ui/workspace_view.h"
#include "ui/task_view.h"
#include "ui/editor_view.h"
#include "ui/form_view.h"
#include "platform/path.h"
#include "theme/theme.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define TRY(call) do { int r_=(call);if(r_!=XUI_OK)return r_; } while(0)
enum menu_kind {
    MENU_NONE,MENU_NEW,MENU_OPEN,MENU_SAVE,MENU_FIND,MENU_WORKSPACE,MENU_TARGET,MENU_CONFIG,
    MENU_CONTEXT,MENU_RUN,MENU_STOP,MENU_TASKS,MENU_MORE,MENU_LANGUAGE,MENU_CONTEXT_OVERFLOW,MENU_ARRANGE,MENU_EDIT,MENU_COUNT
};
enum glyph {
    NEW,OPEN,SAVE,SAVE_ALL,UNDO,REDO,CUT,COPY,PASTE,FIND,REPLACE,COMMENT,FORMAT,
    WORKSPACE,STARTUP,PIN,FILE_ICON,BUILD,RUN,STOP,TEST,TASKS,DOWN,MORE,ICON_COUNT
};
/* The order in main_toolbar.h is also tab order. Narrow layouts move commands
   to the overflow menu without changing their action or shortcut. */
typedef struct tool { const char* name; int action,menu,icon; } tool;
#define COMMAND(id,name,action,icon) [XIDE_TB_##id]={name,XIDE_ACTION_##action,MENU_NONE,icon}
#define DROPDOWN(id,name,menu,icon) [XIDE_TB_##id]={name,0,MENU_##menu,icon}
static const tool tools[XIDE_TB_COUNT]={
    COMMAND(NEW,"新建",NEW,NEW), DROPDOWN(NEW_MENU,"新建文件、项目或工作空间",NEW,DOWN),
    COMMAND(OPEN,"打开",OPEN,OPEN), DROPDOWN(OPEN_MENU,"最近打开",OPEN,DOWN),
    COMMAND(SAVE,"保存文件",SAVE_FILE,SAVE), DROPDOWN(SAVE_MENU,"保存选项",SAVE,DOWN),
    COMMAND(SAVE_ALL,"保存所有文件",SAVE_ALL_FILES,SAVE_ALL),
    COMMAND(UNDO,"撤销",EDITOR_UNDO,UNDO), COMMAND(REDO,"重做",EDITOR_REDO,REDO),
    COMMAND(CUT,"剪切",EDITOR_CUT,CUT), COMMAND(COPY,"复制",EDITOR_COPY,COPY),
    COMMAND(PASTE,"粘贴",EDITOR_PASTE,PASTE), COMMAND(FIND,"查找",EDITOR_FIND,FIND),
    DROPDOWN(FIND_MENU,"查找、替换与导航",FIND,DOWN),
    COMMAND(REPLACE,"替换",EDITOR_REPLACE,REPLACE), COMMAND(COMMENT,"切换行注释",EDITOR_COMMENT,COMMENT),
    COMMAND(FORMAT,"格式化文档",FORMAT_DOCUMENT,FORMAT),
    DROPDOWN(WORKSPACE,"工作空间",WORKSPACE,WORKSPACE), DROPDOWN(TARGET,"执行目标",TARGET,STARTUP),
    DROPDOWN(CONFIGURATION,"执行配置",CONFIG,-1), DROPDOWN(CONTEXT,"工作空间、目标与配置",CONTEXT,STARTUP),
    COMMAND(BUILD,"构建",BUILD,BUILD), COMMAND(RUN,"构建并运行",RUN,RUN),
    DROPDOWN(RUN_MENU,"更多运行方式",RUN,DOWN), COMMAND(STOP,"停止所选任务",STOP,STOP),
    DROPDOWN(STOP_MENU,"选择活动任务或全部停止",STOP,DOWN), COMMAND(TEST,"测试",TEST,TEST),
    DROPDOWN(TASKS,"任务与输出",TASKS,TASKS), DROPDOWN(MORE,"更多操作",MORE,MORE)
};
#undef COMMAND
#undef DROPDOWN
static const int contextualActions[]={
    XIDE_ACTION_FORM_DESIGN,XIDE_ACTION_FORM_PREVIEW,XIDE_ACTION_FORM_PREVIEW_SIZE,
    XIDE_ACTION_FORM_LAYOUT,XIDE_ACTION_FORM_EVENTS,XIDE_ACTION_FORM_BUSINESS,
    XIDE_ACTION_FORM_ARRANGE,XIDE_ACTION_FORM_ZOOM_IN,XIDE_ACTION_FORM_ZOOM_OUT,XIDE_ACTION_FORM_SNAP
};
#define CONTEXT_ACTION_COUNT (sizeof(contextualActions)/sizeof(*contextualActions))
enum choice_kind { NORMAL,NEW_TEMPLATE,RECENT_PATH,OPEN_WORKSPACE,MAKE_STARTUP };
typedef struct choice { int action,mode;char *project,*configuration;uint64_t task;enum choice_kind kind;char* path; } choice;
struct xide_main_toolbar {
    xui_widget controls[XIDE_TB_COUNT],menu,adding,submenus[MENU_COUNT],separators[3];
    xui_widget disabledTips[XIDE_TB_COUNT];
    xui_widget contextual[CONTEXT_ACTION_COUNT],overflow;
    int contextShown[CONTEXT_ACTION_COUNT];
    xui_surface icons[ICON_COUNT];float iconScale;
    choice* choices;size_t count,capacity;
    int iconEnabled[XIDE_TB_COUNT],targetIcon,separatorTheme;
    char tips[XIDE_TB_COUNT][2048];
    char captions[XIDE_TB_COUNT][1600];float captionWidth[XIDE_TB_COUNT];xui_font captionFont[XIDE_TB_COUNT];
};
/* Draw monochrome paths once per DPI, then let XUI tint the cached surfaces. */
static const char* paths[ICON_COUNT]={
    [NEW]="M3 1.5H10L14 5.5V14.5H3Z M10 2V6H14 M8 7V12 M5.5 9.5H10.5",
    [OPEN]="M1.5 13V3H6L8 5H13V7 M1.5 13L4 7H15L13 13Z",
    [SAVE]="M3 2H11L14 5V14H2V2Z M5 2V6H10V2 M5 14V9H11V14",
    [SAVE_ALL]="M4 1H11L14 4V12H4Z M7 1V5H10V1 M7 12V8H11V12 M1 4V15H11",
    [UNDO]="M6 2L2 6L6 10 M2 6H10C15 6 15 13 10 13H7",
    [REDO]="M10 2L14 6L10 10 M14 6H6C1 6 1 13 6 13H9",
    [CUT]="M6 4A2.4 2.4 0 1 1 1.2 4A2.4 2.4 0 1 1 6 4 M6 12A2.4 2.4 0 1 1 1.2 12A2.4 2.4 0 1 1 6 12 M5.5 5.5L14 14 M5.5 10.5L14 2",
    [COPY]="M6 5H14V15H6Z M3 11H2V1H10V2",
    [PASTE]="M5 3H2V14H13V3H10 M5 1H10V5H5Z M5 8H10 M5 11H9",
    [FIND]="M11.5 6.5A5 5 0 1 1 1.5 6.5A5 5 0 1 1 11.5 6.5 M10 10L14.5 14.5",
    [REPLACE]="M8.5 5A3.5 3.5 0 1 1 1.5 5A3.5 3.5 0 1 1 8.5 5 M8 8L10 10 M3 12H14 M11 9L14 12L11 15",
    [COMMENT]="M7 2L2 14 M14 2L9 14",
    [FORMAT]="M2 3H14 M5 6H12 M5 9H14 M2 12H10",
    [WORKSPACE]="M1 2H15V14H1Z M1 6H15 M6 6V14",
    [STARTUP]="M8 1L10 5.5L15 6L11 9.5L12 14.5L8 12L4 14.5L5 9.5L1 6L6 5.5Z",
    [PIN]="M8 1L15 8 M9 2L5 6H2L10 14V11L14 7 M6 10L1 15",
    [FILE_ICON]="M2 6V1H10L14 5V15H2V13 M10 1V5H14 M4 7L1 9.5L4 12 M8 7L11 9.5L8 12",
    [BUILD]="M2 13L9 6 M7 3L9 1L15 7L13 9Z M1 12L4 15",
    [RUN]="M4 2L14 8L4 14Z",[STOP]="M3 3H13V13H3Z",
    [TEST]="M5 1H11 M6 1V6L2 13L3 14H13L14 13L10 6V1 M5 9H11",
    [TASKS]="M1 4L3 6L6 2 M8 4H15 M1 11L3 13L6 9 M8 11H15",
    [DOWN]="M3 6L8 11L13 6",[MORE]="M3 8H3.1 M8 8H8.1 M13 8H13.1"
};
static char* copy(const char* text) { if(!text)text="";size_t n=strlen(text)+1;char* p=malloc(n);if(p)memcpy(p,text,n);return p; }
static void clearChoices(xide_main_toolbar* v)
{
    for(size_t i=0;i<v->count;++i) { free(v->choices[i].project);free(v->choices[i].configuration);free(v->choices[i].path); }
    v->count=0;
}
static void label(xui_widget widget,const char* text) { if(strcmp(xuiButtonGetText(widget),text))xuiButtonSetText(widget,text); }
static void fitted(xide_app* app,int i,const char* text)
{
    xide_main_toolbar* v=app->mainToolbar;xui_widget button=v->controls[i];float width=xuiWidgetGetRect(button).fW;xui_font font=xuiButtonGetFont(button);
    if(!strcmp(v->captions[i],text) && v->captionWidth[i]==width && v->captionFont[i]==font)return;
    if(text!=v->captions[i])snprintf(v->captions[i],sizeof(v->captions[i]),"%s",text);
    v->captionWidth[i]=width;v->captionFont[i]=font;text=v->captions[i];xui_vec2_t size={0};
    /* Reserve the icon and arrow before shortening a UTF-8 caption. */
    float scale=xideUiFontScale(app);
    float available=width-(tools[i].icon>=0 ? 39 : 16)*scale;
    if(width<=0 || !font || !app->proxy.textMeasure) { label(button,text);return; }
    if(i==XIDE_TB_TASKS && width<=36*scale && v->icons[TASKS]) { label(button,"");return; }
    if(xideDpiTextMeasure(&app->proxy,font,text,&size)==XUI_OK && size.fX<=available) { label(button,text);return; }
    char shortened[1604];size_t low=0,high=strlen(text);
    const char* suffix="… ▾";
    while(low<high) {
        size_t middle=(low+high+1)/2,cut=middle;while(cut && ((unsigned char)text[cut]&0xc0)==0x80)--cut;
        memcpy(shortened,text,cut);strcpy(shortened+cut,suffix);
        if(xideDpiTextMeasure(&app->proxy,font,shortened,&size)==XUI_OK && size.fX<=available)low=middle;else high=middle-1;
    }
    while(low && ((unsigned char)text[low]&0xc0)==0x80)--low;
    memcpy(shortened,text,low);strcpy(shortened+low,suffix);label(button,shortened);
}
static void tooltip(xide_main_toolbar* v,int i,const char* text)
{
    if(strcmp(v->tips[i],text)) {
        snprintf(v->tips[i],sizeof(v->tips[i]),"%s",text);
        xui_tooltip_placement_t tip=xuiTooltipPlacementDefault();tip.fDelay=0.4f;
        xuiWidgetSetTextTooltip(v->controls[i],v->tips[i],&tip);
        if(v->disabledTips[i])xuiWidgetSetTextTooltip(v->disabledTips[i],v->tips[i],&tip);
        xuiWidgetSetAccessibleDescription(v->controls[i],v->tips[i]);
    }
}
static int glyph(const xide_main_toolbar* v,int i)
{
    return i==XIDE_TB_TARGET || i==XIDE_TB_CONTEXT ? v->targetIcon : tools[i].icon;
}
static int renderIcons(xide_app* app,int targetIcon)
{
    xide_main_toolbar* v=app->mainToolbar;
    float scale=app->dpiScale>0 ? app->dpiScale : 1;
    if(!app->proxy.surfaceCreate || !app->proxy.surfaceDestroy || !app->proxy.drawSvgPath)return XUI_OK;
    int rebuild=!v->icons[0] || scale!=v->iconScale;
    if(!rebuild && targetIcon==v->targetIcon)return XUI_OK;
    xui_surface fresh[ICON_COUNT]={0};int result=XUI_OK;
    /* The DPI proxy expands logical dimensions and the stroke together. */
    const int pixels=20;
    if(rebuild)for(int i=0;i<ICON_COUNT && result==XUI_OK;++i) {
        xui_surface_desc_t desc={XUI_SURFACE_KIND_TEXTURE,XUI_SURFACE_FORMAT_RGBA8,pixels,pixels,XUI_SURFACE_USAGE_TARGET};
        xui_painter painter=NULL;
        result=app->proxy.surfaceCreate(&app->proxy,&fresh[i],&desc);
        if(result==XUI_OK)result=xuiPainterBegin(app->context,fresh[i],&painter);
        if(result==XUI_OK)result=xuiPainterClearRect(painter,(xui_rect_t){0,0,pixels,pixels},0);
        xui_path_style_t style={0};style.iSize=sizeof(style);style.iStrokeColor=0xffffffffu;style.fStrokeWidth=i==MORE?2.4f:1.4f;
        style.iLineCap=XUI_PATH_CAP_ROUND;style.iLineJoin=XUI_PATH_JOIN_ROUND;
        style.iFillColor=i==RUN || i==STOP || i==STARTUP ? 0xffffffffu : 0;
        if(result==XUI_OK)result=xuiPainterDrawSvgPath(painter,paths[i],(xui_rect_t){0,0,16,16},(xui_rect_t){1,1,18,18},&style,0.15f);
        if(painter) { int end=xuiPainterEnd(painter);if(result==XUI_OK)result=end; }
    }
    int previous=v->targetIcon,bound=0;
    v->targetIcon=targetIcon;
    for(;bound<XIDE_TB_COUNT && result==XUI_OK;++bound) {
        int index=glyph(v,bound);
        if(index<0 || (!rebuild && bound!=XIDE_TB_TARGET && bound!=XIDE_TB_CONTEXT))continue;
        result=xuiButtonSetIcon(v->controls[bound],rebuild ? fresh[index]:v->icons[index],(xui_rect_t){0,0,pixels,pixels});
    }
    if(result!=XUI_OK) {
        v->targetIcon=previous;
        for(int j=0;j<bound;++j) {
            int index=glyph(v,j);
            if(index>=0)(void)xuiButtonSetIcon(v->controls[j],v->icons[index],(xui_rect_t){0,0,pixels,pixels});
        }
    }
    if(rebuild)for(int j=0;j<ICON_COUNT;++j) {
        xui_surface discard=result==XUI_OK ? v->icons[j]:fresh[j];
        if(discard)app->proxy.surfaceDestroy(&app->proxy,discard);
        if(result==XUI_OK)v->icons[j]=fresh[j];
    }
    if(result==XUI_OK)v->iconScale=scale;
    return result;
}
static int addChoice(xide_app* app,const char* title,int type,int enabled,int checked,choice item)
{
    xide_main_toolbar* v=app->mainToolbar;
    if(v->count==v->capacity) {
        size_t capacity=v->capacity ? v->capacity*2 : 32;if(capacity>INT_MAX/sizeof(choice))return XUI_ERROR_OUT_OF_MEMORY;
        choice* values=realloc(v->choices,capacity*sizeof(*values));if(!values)return XUI_ERROR_OUT_OF_MEMORY;v->choices=values;v->capacity=capacity;
    }
    choice owned=item;owned.project=item.project ? copy(item.project) : NULL;owned.configuration=item.configuration ? copy(item.configuration) : NULL;
    owned.path=item.path ? copy(item.path):NULL;
    if((item.project && !owned.project) || (item.configuration && !owned.configuration) || (item.path && !owned.path)) { free(owned.project);free(owned.configuration);free(owned.path);return XUI_ERROR_OUT_OF_MEMORY; }
    xui_menu_item_t row={0};row.sText=title;row.iType=type;row.iValue=(int)v->count+1;row.iState=(enabled?XUI_MENU_ITEM_ENABLED:0)|(checked?XUI_MENU_ITEM_CHECKED:0);
    const xide_action_info* action=xideActionFind(item.action);if(action)row.sShortcut=action->shortcut;
    int result=xuiMenuAddItem(v->adding,&row);
    if(result<0) { free(owned.project);free(owned.configuration);free(owned.path);return result; }
    v->choices[v->count++]=owned;return XUI_OK;
}
static int addAction(xide_app* app,int action)
{
    if(!action)return addChoice(app,"",XUI_MENU_ITEM_SEPARATOR,0,0,(choice){0});
    const xide_action_info* info=xideActionFind(action);xide_action_state state=xideActionQuery(app,action);
    return info ? addChoice(app,info->title,action==XIDE_ACTION_FORM_SNAP ? XUI_MENU_ITEM_CHECK : XUI_MENU_ITEM_NORMAL,
        state.enabled,state.checked,(choice){.action=action}) : XUI_ERROR_INVALID_ARGUMENT;
}
static int targetChoices(xide_app* app)
{
    xide_execution_context c;xideExecutionResolve(app,0,&c);int mode=xideExecutionMode(app);char text[768];
    snprintf(text,sizeof(text),"启动项目：%s",app->workspaceModel.startupProject && *app->workspaceModel.startupProject ? app->workspaceModel.startupProject : "未设置");
    xide_project* startup=xideWorkspaceFindProject(&app->workspaceModel,app->workspaceModel.startupProject);if(startup)snprintf(text,sizeof(text),"启动项目：%s",startup->name);
    TRY(addChoice(app,text,XUI_MENU_ITEM_RADIO,1,mode==XIDE_TARGET_STARTUP || (mode==XIDE_TARGET_AUTO && !c.file),(choice){.mode=XIDE_TARGET_STARTUP,.project=""}));
    TRY(addChoice(app,"当前文件（跟随编辑标签）",XUI_MENU_ITEM_RADIO,1,mode==XIDE_TARGET_FILE || (mode==XIDE_TARGET_AUTO && c.file),(choice){.mode=XIDE_TARGET_FILE,.project=""}));
    if(app->workspaceModel.projectCount)TRY(addAction(app,0));
    for(size_t i=0;i<app->workspaceModel.projectCount;++i) {
        xide_project* p=&app->workspaceModel.projects[i];int duplicate=0;
        for(size_t j=0;j<app->workspaceModel.projectCount;++j)
            if(i!=j && !strcmp(p->name,app->workspaceModel.projects[j].name)) { duplicate=1;break; }
        snprintf(text,sizeof(text),"项目：%s%s%s%s",p->name,p->available ? "" : "（不可用）",duplicate?" · ":"",duplicate?p->id:"");
        TRY(addChoice(app,text,XUI_MENU_ITEM_RADIO,p->available,mode==XIDE_TARGET_PROJECT && !strcmp(p->id,xideExecutionProject(app)),(choice){.mode=XIDE_TARGET_PROJECT,.project=p->id}));
    }
    if(mode==XIDE_TARGET_PROJECT && c.project && c.project->available) {
        int same=startup==c.project;
        snprintf(text,sizeof(text),"将“%s”设为启动项目",c.project->name);
        TRY(addAction(app,0));
        TRY(addChoice(app,text,XUI_MENU_ITEM_NORMAL,!same && xideSymbolRenameAllowsAction(app,XIDE_ACTION_SET_STARTUP),0,
            (choice){.kind=MAKE_STARTUP,.project=c.project->id}));
    }
    return XUI_OK;
}
static int configChoices(xide_app* app)
{
    xide_execution_context c;xideExecutionResolve(app,0,&c);
    if(c.project && c.project->available)for(size_t i=0;i<c.project->configurationCount;++i) {
        xide_configuration* config=&c.project->configurations[i];
        TRY(addChoice(app,config->name,XUI_MENU_ITEM_RADIO,1,c.configuration==config,(choice){.project=c.project->id,.configuration=config->id}));
    }
    else TRY(addChoice(app,c.file ? "单文件默认配置" : "配置不可用",XUI_MENU_ITEM_NORMAL,0,0,(choice){0}));
    TRY(addAction(app,0));return addAction(app,XIDE_ACTION_TARGET_CONFIGURATIONS);
}
static const char* taskState(xide_task_info info)
{
    if(info.state==XIDE_TASK_QUEUED)return "排队中";
    if(info.state==XIDE_TASK_CANCELLING)return "停止中";
    if(info.state==XIDE_TASK_SUCCEEDED)return "已完成";
    if(info.state==XIDE_TASK_FAILED)return "失败";
    if(info.state==XIDE_TASK_CANCELLED)return "已停止";
    return info.phase==XIDE_TASK_RUN ? "运行中" : info.phase==XIDE_TASK_TEST ? "测试中" : "构建中";
}
static int taskChoices(xide_app* app,int activeOnly)
{
    size_t count=xideTasksCount(app->tasks),added=0;
    for(size_t i=count;i>0;--i) {
        xide_task* task=xideTasksAt(app->tasks,i-1);xide_task_info info={0};xideTaskInfo(task,&info);if(activeOnly && info.state>=XIDE_TASK_SUCCEEDED)continue;
        char text[768];snprintf(text,sizeof(text),"%s · %s · #%llu",xideTaskProjectName(task),taskState(info),(unsigned long long)info.id);
        TRY(addChoice(app,text,XUI_MENU_ITEM_RADIO,1,task==xideTaskViewSelected(app),(choice){.task=info.id}));++added;
    }
    if(!added)TRY(addChoice(app,"没有活动任务",XUI_MENU_ITEM_NORMAL,0,0,(choice){0}));
    if(!activeOnly){
        TRY(addAction(app,0));TRY(addAction(app,XIDE_ACTION_OUTPUT_FOLDER));TRY(addAction(app,XIDE_ACTION_OUTPUT_CONTENTS));
    }
    TRY(addAction(app,0));TRY(addAction(app,XIDE_ACTION_STOP));TRY(addAction(app,XIDE_ACTION_STOP_ALL));return addAction(app,XIDE_ACTION_SHOW_TASKS);
}
static int commandFor(xide_app* app,int i)
{
    if(xideFormViewIsDesign(app->activeDocument)) {
        if(i==XIDE_TB_UNDO)return XIDE_ACTION_FORM_UNDO;
        if(i==XIDE_TB_REDO)return XIDE_ACTION_FORM_REDO;
    }
    return tools[i].action;
}
static int recentChoices(xide_app* app,int workspaces)
{
    int enabled=xideActionQuery(app,XIDE_ACTION_OPEN).enabled,shown=0;
    size_t count=xideSettingsRecentCount(&app->preferences);
    for(size_t j=0;j<count && shown<12;++j) {
        const char* path=xideSettingsRecentPath(&app->preferences,j);
        if(!path || (workspaces && !xidePathHasExtension(path,".xlw")))continue;
        if(!shown++)TRY(addAction(app,0));
        TRY(addChoice(app,path,XUI_MENU_ITEM_NORMAL,enabled,0,(choice){.kind=RECENT_PATH,.path=(char*)path}));
    }
    return XUI_OK;
}
static int newTemplate(xide_app* app,const char* title,enum xide_template_kind kind)
{
    return addChoice(app,title,XUI_MENU_ITEM_NORMAL,xideActionQuery(app,XIDE_ACTION_NEW).enabled,0,
                     (choice){.kind=NEW_TEMPLATE,.mode=kind});
}
static int menuItems(xide_app* app,int kind)
{
    if(kind==MENU_NEW) {
        TRY(newTemplate(app,"新建独立文件…",XIDE_TEMPLATE_FILE));
        TRY(newTemplate(app,"新建工程…",XIDE_TEMPLATE_PROJECT));
        TRY(newTemplate(app,"新建工作空间…",XIDE_TEMPLATE_WORKSPACE));
        return addAction(app,XIDE_ACTION_PROJECT_FROM_FILE);
    }
    if(kind==MENU_OPEN) {
        TRY(addAction(app,XIDE_ACTION_OPEN));
        return recentChoices(app,0);
    }
    if(kind==MENU_WORKSPACE) {
        TRY(addChoice(app,"打开工作空间…",XUI_MENU_ITEM_NORMAL,xideActionQuery(app,XIDE_ACTION_OPEN).enabled,0,(choice){.kind=OPEN_WORKSPACE}));
        TRY(newTemplate(app,"新建工作空间…",XIDE_TEMPLATE_WORKSPACE));
        TRY(addAction(app,XIDE_ACTION_ADD_PROJECT));
        TRY(addAction(app,XIDE_ACTION_PROJECT_STANDALONE));
        TRY(addAction(app,XIDE_ACTION_SHOW_GENERATED));
        TRY(addAction(app,XIDE_ACTION_SAVE_WORKSPACE));
        return recentChoices(app,1);
    }
    if(kind==MENU_SAVE) {
        TRY(addAction(app,XIDE_ACTION_SAVE_FILE));
        TRY(addAction(app,XIDE_ACTION_SAVE_ALL_FILES));
        TRY(addAction(app,XIDE_ACTION_SAVE_FILE_AS));
        return addAction(app,XIDE_ACTION_SAVE_WORKSPACE);
    }
    if(kind==MENU_EDIT) {
        for(int j=XIDE_TB_UNDO;j<=XIDE_TB_PASTE;++j) {
            if(j==XIDE_TB_CUT && xideFormViewIsDesign(app->activeDocument))break;
            TRY(addAction(app,commandFor(app,j)));
        }
        return XUI_OK;
    }
    if(kind==MENU_FIND) {
        const int ids[]={XIDE_ACTION_EDITOR_FIND,XIDE_ACTION_EDITOR_REPLACE,XIDE_ACTION_EDITOR_GOTO,
            XIDE_ACTION_DEFINITION,XIDE_ACTION_FIND_REFERENCES,0,XIDE_ACTION_EDITOR_COMMENT,XIDE_ACTION_FORMAT_DOCUMENT};
        for(size_t j=0;j<sizeof(ids)/sizeof(*ids);++j)TRY(addAction(app,ids[j]));
        if(xideFormActionAvailable(app,XIDE_ACTION_FORM_DESIGN)) {
            TRY(addAction(app,0));TRY(addAction(app,XIDE_ACTION_FORM_DESIGN));
        }
        return XUI_OK;
    }
    if(kind==MENU_RUN) {
        TRY(addChoice(app,"仅本次构建并运行当前文件",XUI_MENU_ITEM_NORMAL,xideActionQuery(app,XIDE_ACTION_RUN_FILE).enabled,0,(choice){.action=XIDE_ACTION_RUN_FILE}));
        TRY(addAction(app,XIDE_ACTION_BUILD_FILE));
        xide_project* p=xideWorkspaceFindProject(&app->workspaceModel,app->workspaceModel.startupProject);
        return addChoice(app,"返回启动项目",XUI_MENU_ITEM_NORMAL,p && p->available,0,(choice){.mode=XIDE_TARGET_STARTUP,.project=""});
    }
    if(kind==MENU_CONFIG)return configChoices(app);
    if(kind==MENU_STOP || kind==MENU_TASKS)return taskChoices(app,kind==MENU_STOP);
    return XUI_ERROR_INVALID_ARGUMENT;
}
static void selected(xui_widget,int,int,void*);
static int submenu(xide_app* app,int kind,const char* title)
{
    xide_main_toolbar* v=app->mainToolbar;
    xui_widget* sub=&v->submenus[kind];
    if(!*sub) {
        xui_menu_desc_t d={.iSize=sizeof(d),.pFont=app->uiFont,.pOwner=v->menu};
        TRY(xuiMenuCreate(app->context,sub,&d));
        TRY(xuiMenuSetSelect(*sub,selected,app));
    }
    TRY(xuiMenuClear(*sub));TRY(xideUiFontBindMenu(app,*sub));
    v->adding=*sub;
    int result=menuItems(app,kind);
    v->adding=v->menu;
    if(result!=XUI_OK)return result;
    xui_menu_item_t row={.sText=title,.iType=XUI_MENU_ITEM_SUBMENU,.iState=XUI_MENU_ITEM_ENABLED,.pSubmenu=*sub};
    result=xuiMenuAddItem(v->menu,&row);
    return result<0 ? result:XUI_OK;
}
static int openMenu(xide_app* app,int kind,xui_widget owner)
{
    xide_main_toolbar* v=app->mainToolbar;if(!v)return XUI_ERROR_INVALID_STATE;
    TRY(xuiMenuClose(v->menu));TRY(xuiMenuClear(v->menu));clearChoices(v);TRY(xideUiFontBindMenu(app,v->menu));
    v->adding=v->menu;
    if(kind==MENU_TARGET)TRY(targetChoices(app));
    else if(kind==MENU_CONTEXT) {
        xide_execution_context c;xideExecutionResolve(app,0,&c);
        char title[768];snprintf(title,sizeof(title),"工作空间：%s",app->workspaceModel.name ? app->workspaceModel.name:"未打开");
        TRY(submenu(app,MENU_WORKSPACE,title));TRY(addAction(app,0));TRY(targetChoices(app));TRY(addAction(app,0));
        if(c.file)TRY(addChoice(app,"单文件默认配置",XUI_MENU_ITEM_NORMAL,0,0,(choice){0}));
        else { snprintf(title,sizeof(title),"配置：%s",c.config);TRY(submenu(app,MENU_CONFIG,title)); }
    }
    else if(kind==MENU_LANGUAGE) {
        const int items[]={XIDE_ACTION_LANGUAGE_C,XIDE_ACTION_LANGUAGE_XLANG,XIDE_ACTION_LANGUAGE_JSON,XIDE_ACTION_LANGUAGE_XLON,XIDE_ACTION_LANGUAGE_JSONL,XIDE_ACTION_LANGUAGE_XLONL,XIDE_ACTION_LANGUAGE_TEXT};for(size_t i=0;i<sizeof(items)/sizeof(*items);++i)TRY(addAction(app,items[i]));
    } else if(kind==MENU_ARRANGE) {
        const int items[]={
            XIDE_ACTION_FORM_ALIGN_LEFT,XIDE_ACTION_FORM_ALIGN_CENTER,XIDE_ACTION_FORM_ALIGN_RIGHT,
            XIDE_ACTION_FORM_ALIGN_TOP,XIDE_ACTION_FORM_ALIGN_MIDDLE,XIDE_ACTION_FORM_ALIGN_BOTTOM,0,
            XIDE_ACTION_FORM_DISTRIBUTE_H,XIDE_ACTION_FORM_DISTRIBUTE_V,0,
            XIDE_ACTION_FORM_BRING_FORWARD,XIDE_ACTION_FORM_SEND_BACKWARD
        };
        for(size_t i=0;i<sizeof(items)/sizeof(*items);++i)TRY(addAction(app,items[i]));
    } else if(kind==MENU_CONTEXT_OVERFLOW) {
        for(size_t i=0;i<CONTEXT_ACTION_COUNT;++i) if(v->contextShown[i] && !xuiWidgetGetVisible(v->contextual[i]))
            TRY(addAction(app,contextualActions[i]));
    } else if(kind==MENU_MORE) {
        if(!xuiWidgetGetVisible(v->controls[XIDE_TB_NEW_MENU]))TRY(submenu(app,MENU_NEW,"新建"));
        if(!xuiWidgetGetVisible(v->controls[XIDE_TB_OPEN_MENU]))TRY(submenu(app,MENU_OPEN,"打开与最近文件"));
        if(!xuiWidgetGetVisible(v->controls[XIDE_TB_SAVE_MENU]))TRY(submenu(app,MENU_SAVE,"保存"));
        if(!xuiWidgetGetVisible(v->controls[XIDE_TB_CUT]))TRY(submenu(app,MENU_EDIT,"编辑"));
        if(!xideFormViewIsDesign(app->activeDocument))TRY(submenu(app,MENU_FIND,"查找、导航与代码编辑"));
        if(!xuiWidgetGetVisible(v->controls[XIDE_TB_BUILD]))TRY(addAction(app,XIDE_ACTION_BUILD));
        if(!xuiWidgetGetVisible(v->controls[XIDE_TB_RUN_MENU]))TRY(submenu(app,MENU_RUN,"更多运行方式"));
        if(!xuiWidgetGetVisible(v->controls[XIDE_TB_TEST]))TRY(addAction(app,XIDE_ACTION_TEST));
        TRY(addAction(app,0));
        const int items[]={XIDE_ACTION_TARGET_CONFIGURATIONS,XIDE_ACTION_COMPILER,XIDE_ACTION_TOOLCHAIN_INFO,XIDE_ACTION_SHOW_TASKS};
        for(size_t i=0;i<sizeof(items)/sizeof(*items);++i)TRY(addAction(app,items[i]));
    } else TRY(menuItems(app,kind));
    xui_rect_t rect=xuiWidgetGetWorldRect(owner);return xuiMenuOpenAt(v->menu,owner,rect.fX,rect.fY+rect.fH);
}
static void selected(xui_widget widget,int index,int value,void* user)
{
    (void)widget;(void)index;xide_app* app=user;xide_main_toolbar* v=app->mainToolbar;if(value<1 || (size_t)value>v->count)return;
    choice c=v->choices[value-1];int okay=1;
    if(c.kind==NEW_TEMPLATE)xideHomeNewTemplate(app,c.mode);
    else if(c.kind==RECENT_PATH) {
        if(xideActionQuery(app,XIDE_ACTION_OPEN).enabled)xideHomeOpenPath(app,c.path);
    } else if(c.kind==OPEN_WORKSPACE) {
        if(xideActionQuery(app,XIDE_ACTION_OPEN).enabled) {
            char* path=xideMessageChoosePath(app,XUI_FILE_DIALOG_MODE_OPEN_FILE,"打开工作空间","xlang 工作空间|*.xlw",NULL,NULL,UINT64_C(717),0);
            if(path) { xideHomeOpenPath(app,path);free(path); }
        }
    } else if(c.kind==MAKE_STARTUP) {
        xide_project* p=xideWorkspaceFindProject(&app->workspaceModel,c.project);
        xide_model_error error={0};
        okay=p && p->available && !xideActionsHasModal(app) && xideSymbolRenameAllowsAction(app,XIDE_ACTION_SET_STARTUP)
             && xideWorkspaceSetStartup(&app->workspaceModel,p->id,&error);
        if(okay) { int result=xideWorkspaceViewRefresh(app);if(result!=XUI_OK)app->frameError=result; }
    } else if(c.action)xideActionExecute(app,c.action);
    else if(c.configuration)okay=xideExecutionSelectConfiguration(app,c.project,c.configuration);
    else if(c.project)okay=xideExecutionSelect(app,c.mode,c.project);
    else if(c.task) {
        for(size_t i=0;i<xideTasksCount(app->tasks);++i) { xide_task* t=xideTasksAt(app->tasks,i);xide_task_info info={0};xideTaskInfo(t,&info);if(info.id==c.task) { xideTaskViewSelect(app,t);xideMainToolbarAction(app,XIDE_ACTION_SHOW_TASKS);break; } }
    }
    if(!okay)xideMessageShow(app,"执行上下文已变化","目标或配置已不存在，请重新选择。",XUI_MSGBOX_ICON_ERROR);
    xideMainToolbarRefresh(app);xideActionsRefresh(app);xgeRenderRequest();
}
static void clicked(xui_widget widget,void* user)
{
    xide_app* app=user;xide_main_toolbar* v=app->mainToolbar;
    if(widget==v->overflow) {
        int result=openMenu(app,MENU_CONTEXT_OVERFLOW,widget);
        if(result!=XUI_OK) app->frameError=result;
        return;
    }
    int i=0;while(i<XIDE_TB_COUNT && widget!=v->controls[i])++i;if(i==XIDE_TB_COUNT)return;
    if(tools[i].action)xideActionExecute(app,commandFor(app,i));
    else {
        int result=openMenu(app,tools[i].menu,widget);
        if(result!=XUI_OK)app->frameError=result;
    }
}
static int field(int i) { return i>=XIDE_TB_WORKSPACE && i<=XIDE_TB_CONTEXT; }
static int tokenStyle(xui_widget widget,int i,int enabled)
{
    const char* icon=!enabled ? "ide.disabled" : i==XIDE_TB_RUN ? "ide.success" : i==XIDE_TB_STOP ? "ide.error" :
        i==XIDE_TB_SAVE || i==XIDE_TB_SAVE_ALL || field(i) ? "ide.accent" : "ide.text";
    const char* edge=field(i)?"ide.border":"ide.bg";
    const char* keys[]={"button.icon_color","button.normal_color","button.border_color","button.disabled_border_color"};
    const char* values[]={icon,field(i)?"ide.field":"ide.bg",edge,edge};
    xui_style_property_t props[4]={0};
    for(int j=0;j<4;++j) {
        props[j].iSize=sizeof(props[j]);props[j].sName=keys[j];
        props[j].iDirtyFlags=XUI_WIDGET_DIRTY_CACHE|XUI_WIDGET_DIRTY_RENDER;
        props[j].tValue.iSize=sizeof(props[j].tValue);props[j].tValue.iType=XUI_STYLE_VALUE_TOKEN;props[j].tValue.sText=values[j];
    }
    return xuiWidgetSetInlineStyle(widget,props,4);
}
int xideMainToolbarCreate(xide_app* app)
{
    xide_main_toolbar* v=calloc(1,sizeof(*v));if(!v)return XUI_ERROR_OUT_OF_MEMORY;
    app->mainToolbar=v;v->targetIcon=STARTUP;v->separatorTheme=-1;
    TRY(xuiWidgetSetLayoutType(app->toolbar,XUI_LAYOUT_MANUAL));
    for(int i=0;i<XIDE_TB_COUNT;++i) {
        xui_button_desc_t desc={0};desc.iSize=sizeof(desc);desc.pFont=app->uiFont;desc.sText="";
        TRY(xuiButtonCreate(app->context,&v->controls[i],&desc));TRY(xuiWidgetAddChild(app->toolbar,v->controls[i]));
        /* A regular Button reserves 10 DIP on each side, wider than a split arrow. */
        float pad=field(i) ? 5 : 1;
        TRY(xuiWidgetSetPadding(v->controls[i],(xui_thickness_t){pad,1,pad,1}));
        TRY(xuiWidgetSetAccessibleName(v->controls[i],tools[i].name));
        TRY(xuiButtonSetTextFlags(v->controls[i],XUI_TEXT_ALIGN_CENTER|XUI_TEXT_ALIGN_MIDDLE|XUI_TEXT_CLIP));
        if(tools[i].action && i!=XIDE_TB_UNDO && i!=XIDE_TB_REDO)TRY(xideActionsButton(app,v->controls[i],tools[i].action));
        else TRY(xuiButtonSetClick(v->controls[i],clicked,app));
        /* XUI cancels tooltips owned by disabled widgets. A non-focusable
           sibling receives hover only while the button cannot be pressed. */
        if(tools[i].action || i==XIDE_TB_CONFIGURATION) {
            TRY(xuiWidgetCreate(app->context,&v->disabledTips[i]));
            TRY(xuiWidgetSetFocusable(v->disabledTips[i],0));
            TRY(xuiWidgetSetVisible(v->disabledTips[i],0));
            TRY(xuiWidgetAddChild(app->toolbar,v->disabledTips[i]));
        }
        v->iconEnabled[i]=-1;
    }
    for(int j=0;j<3;++j) {
        xui_separator_desc_t sep={.iSize=sizeof(sep),.iOrientation=XUI_SEPARATOR_VERTICAL,.fThickness=1};
        TRY(xuiSeparatorCreate(app->context,&v->separators[j],&sep));
        TRY(xuiWidgetAddChild(app->toolbar,v->separators[j]));
        TRY(xuiWidgetSetHitTestVisible(v->separators[j],0));
    }
    for(size_t i=0;i<CONTEXT_ACTION_COUNT;++i) {
        const xide_action_info* info=xideActionFind(contextualActions[i]);
        xui_button_desc_t desc={.iSize=sizeof(desc),.pFont=app->uiFont,.sText=info->toolbarTitle ? info->toolbarTitle : info->title};
        TRY(xuiButtonCreate(app->context,&v->contextual[i],&desc));
        TRY(xuiWidgetAddChild(app->toolbar,v->contextual[i]));
        TRY(xideActionsButton(app,v->contextual[i],info->id));
    }
    xui_button_desc_t overflow={.iSize=sizeof(overflow),.pFont=app->uiFont,.sText="更多 ▾"};
    TRY(xuiButtonCreate(app->context,&v->overflow,&overflow));
    TRY(xuiWidgetAddChild(app->toolbar,v->overflow));
    TRY(xuiButtonSetClick(v->overflow,clicked,app));
    xui_menu_desc_t menu={0};menu.iSize=sizeof(menu);menu.pFont=app->uiFont;menu.pOwner=app->toolbar;
    TRY(xuiMenuCreate(app->context,&v->menu,&menu));TRY(xuiMenuSetSelect(v->menu,selected,app));
    return XUI_OK;
}
int xideMainToolbarRefresh(xide_app* app)
{
    xide_main_toolbar* v=app->mainToolbar;if(!v)return XUI_OK;
    xide_execution_context context;xideExecutionResolve(app,0,&context);
    int pinned=xideExecutionMode(app)==XIDE_TARGET_PROJECT;
    TRY(renderIcons(app,context.file ? FILE_ICON : pinned ? PIN : STARTUP));
    if(v->separatorTheme!=app->theme) {
        for(int j=0;j<3;++j)TRY(xuiSeparatorSetColor(v->separators[j],ideThemeColor(app->theme,IDE_BORDER)));
        v->separatorTheme=app->theme;
    }
    char text[2048];
    const xide_workspace* ws=&app->workspaceModel;
    const char* wsName=ws->name && *ws->name ? ws->name : ws->manifest ? xidePathFilename(ws->manifest) : "无工作空间";
    const char* target=context.file ? context.document ? context.document->path ? xidePathFilename(context.document->path) : "未命名" : "未打开文件"
        : context.project ? context.project->name : context.projectId && *context.projectId ? "项目不可用" : "未设启动项目";
    const char* location=context.file ? context.document && context.document->path ? context.document->path : "" :
        context.project && context.project->manifest ? context.project->manifest : "";
    snprintf(text,sizeof(text),"%s ▾",wsName);fitted(app,XIDE_TB_WORKSPACE,text);
    snprintf(text,sizeof(text),"%s ▾",target);fitted(app,XIDE_TB_TARGET,text);
    snprintf(text,sizeof(text),"%s%s",context.config,context.file?"":" ▾");fitted(app,XIDE_TB_CONFIGURATION,text);
    snprintf(text,sizeof(text),"%s · %s ▾",target,context.config);fitted(app,XIDE_TB_CONTEXT,text);
    snprintf(text,sizeof(text),"工作空间：%s\n%s",wsName,ws->manifest ? ws->manifest : "新建、打开或切换工作空间");
    tooltip(v,XIDE_TB_WORKSPACE,text);
    snprintf(text,sizeof(text),"%s · %s\n%s%s%s",context.target,context.config,location,context.reason?"\n":"",context.reason?context.reason:"");
    tooltip(v,XIDE_TB_TARGET,text);
    snprintf(text,sizeof(text),"工作空间：%s\n%s · %s\n%s%s%s",wsName,context.target,context.config,location,context.reason?"\n":"",context.reason?context.reason:"");
    tooltip(v,XIDE_TB_CONTEXT,text);
    tooltip(v,XIDE_TB_CONFIGURATION,context.file ? "单文件使用默认配置，切换到项目后可选择项目配置" : context.reason ? context.reason : context.config);
    int modal=xideActionsHasModal(app);
    for(int i=0;i<XIDE_TB_COUNT;++i) {
        int id=commandFor(app,i);
        int enabled=!modal && !(i==XIDE_TB_CONFIGURATION && context.file);
        if(id) {
            xide_action_state state=xideActionQuery(app,id);const xide_action_info* info=xideActionFind(id);
            enabled=state.enabled;
            const char* reason=state.reason ? state.reason:"";
            const char* file=app->activeDocument && app->activeDocument->open ?
                app->activeDocument->path ? app->activeDocument->path : "未命名文件" : "未打开文件";
            const char* subject=i<XIDE_TB_WORKSPACE ? file : context.target;
            if(i==XIDE_TB_SAVE_ALL || i==XIDE_TB_NEW || i==XIDE_TB_OPEN)subject="";
            if(i==XIDE_TB_STOP) {
                xide_task* task=xideTaskViewSelected(app);xide_task_info ti={0};xideTaskInfo(task,&ti);
                if(task)snprintf(text,sizeof(text),"停止当前任务  Shift+F5\n%s · #%llu%s%s",xideTaskProjectName(task),(unsigned long long)ti.id,*reason?"\n":"",reason);
                else snprintf(text,sizeof(text),"停止当前任务  Shift+F5\n%s",*reason?reason:"未选择任务");
            } else {
                snprintf(text,sizeof(text),"%s%s%s%s%s%s%s%s%s",info->title,info->shortcut ? "  ":"",info->shortcut ? info->shortcut:"",
                         *subject?"\n":"",subject,i>=XIDE_TB_BUILD?" · ":"",i>=XIDE_TB_BUILD?context.config:"",*reason?"\n":"",reason);
            }
            tooltip(v,i,text);
        } else if(!field(i) && i!=XIDE_TB_TASKS)tooltip(v,i,tools[i].name);
        if(!id || i==XIDE_TB_UNDO || i==XIDE_TB_REDO) {
            if(xuiWidgetGetEnabled(v->controls[i])!=enabled)TRY(xuiWidgetSetEnabled(v->controls[i],enabled));
        }
        if(v->iconEnabled[i]!=enabled) {
            TRY(tokenStyle(v->controls[i],i,enabled));
            v->iconEnabled[i]=enabled;
        }
    }
    size_t active=0;for(size_t i=0;i<xideTasksCount(app->tasks);++i) { xide_task_info ti={0};xideTaskInfo(xideTasksAt(app->tasks,i),&ti);if(ti.state<XIDE_TASK_SUCCEEDED)++active; }
    xide_task* task=xideTaskViewSelected(app);xide_task_info ti={0};xideTaskInfo(task,&ti);
    if(task)snprintf(text,sizeof(text),"#%llu · %s · %s\n%zu 个活动任务，点击选择任务与查看输出",
                     (unsigned long long)ti.id,xideTaskProjectName(task),taskState(ti),active);
    else snprintf(text,sizeof(text),"任务与输出\n%s",xideTaskViewCompiler(app) ? "就绪" : "工具链未配置");
    tooltip(v,XIDE_TB_TASKS,text);
    char shortStatus[1024];
    if(task)snprintf(shortStatus,sizeof(shortStatus),"#%llu %s ▾",(unsigned long long)ti.id,taskState(ti));
    else snprintf(shortStatus,sizeof(shortStatus),"%s ▾",xideTaskViewCompiler(app) ? "任务" : "未配置");
    fitted(app,XIDE_TB_TASKS,shortStatus);
    return XUI_OK;
}
static void place(xui_widget widget,float* x,float y,float width,float height,float gap)
{
    xuiWidgetSetRect(widget,(xui_rect_t){*x,y,width,height});*x+=width+gap;
}
int xideMainToolbarContextHeight(xide_app* app)
{
    return app->activeDocument && app->activeDocument->open && app->activeDocument->formView ? xideUiHeight(app,36) : 0;
}

static void layoutContext(xide_app* app,float width,int commonHeight,float scale,float returnX)
{
    xide_main_toolbar* v=app->mainToolbar;
    int shown=xideMainToolbarContextHeight(app)>0;

    int design=shown && xideFormViewIsDesign(app->activeDocument);
    float total=0,gap=4*scale,x=8*scale;
    float widths[CONTEXT_ACTION_COUNT];
    for(size_t i=0;i<CONTEXT_ACTION_COUNT;++i) {
        int id=contextualActions[i];
        int navigation=id>=XIDE_ACTION_FORM_DESIGN && id<=XIDE_ACTION_FORM_BUSINESS;
        int preview=id==XIDE_ACTION_FORM_PREVIEW || id==XIDE_ACTION_FORM_PREVIEW_SIZE;
        v->contextShown[i]=shown && (design || (navigation && !preview));
        widths[i]=(navigation ? 94 : 70)*scale;
        if(v->contextShown[i]) total+=widths[i]+gap;
    }
    float overflowWidth=76*scale,available=width-x-8*scale;
    int overflow=shown && total>available;
    if(overflow) available-=overflowWidth+gap;
    for(size_t i=0;i<CONTEXT_ACTION_COUNT;++i) {
        xui_widget button=v->contextual[i];
        if(returnX>0 && contextualActions[i]==XIDE_ACTION_FORM_DESIGN) {
            label(button,"返回设计");
            if(!xuiWidgetGetVisible(button))xuiWidgetSetVisible(button,1);
            xuiWidgetSetRect(button,(xui_rect_t){returnX,(commonHeight-30*scale)/2,94*scale,30*scale});
            continue;
        }
        int visible=v->contextShown[i] && widths[i]+gap<=available;
        if(xuiWidgetGetVisible(button)!=visible) xuiWidgetSetVisible(button,visible);
        if(!visible) continue;
        int id=contextualActions[i];
        if(id==XIDE_ACTION_FORM_DESIGN) label(button,design ? "设计" : "返回设计");
        if(id==XIDE_ACTION_FORM_SNAP) label(button,xideFormActionChecked(app,id) ? "吸附开" : "吸附关");
        place(button,&x,commonHeight+2*scale,widths[i],30*scale,gap);
        available-=widths[i]+gap;
    }
    if(xuiWidgetGetVisible(v->overflow)!=overflow) xuiWidgetSetVisible(v->overflow,overflow);
    if(overflow) place(v->overflow,&x,commonHeight+2*scale,overflowWidth,30*scale,gap);
}
/* Widths in font-scaled DIP. Each pass collapses a whole command group.
   Task state and editor selection never move the execution buttons. */
static float occupied(const float widths[],int breaks[])
{
    int group=0,any=0;
    float total=16;
    for(int i=0;i<XIDE_TB_COUNT;++i) {
        if(i==XIDE_TB_UNDO || i==XIDE_TB_WORKSPACE || i==XIDE_TB_BUILD) {
            breaks[group++]=any;
            if(any)total+=12;
            any=0;
        }
        total+=widths[i];
        if(widths[i]>0)any=1;
    }
    return total;
}
static void hideRange(float widths[],int start,int last)
{
    for(int i=start;i<=last;++i)widths[i]=0;
}
void xideMainToolbarLayout(xide_app* app)
{
    xide_main_toolbar* v=app->mainToolbar;if(!v)return;
    float scale=xideUiFontScale(app),width=xuiWidgetGetRect(app->toolbar).fW;
    float available=width/scale;
    int height=xideUiHeight(app,40),breaks[3];
    /* Related source tabs keep the route back to the canvas in the main row.
       The form navigation command still lives in the Find menu on small screens. */
    int back=available>=600 && app->activeDocument && !app->activeDocument->formView &&
             xuiWidgetGetEnabled(v->contextual[0]);
    if(back)available-=100;
    float w[XIDE_TB_COUNT];
    for(int i=0;i<XIDE_TB_COUNT;++i)w[i]=tools[i].icon==DOWN?16:30;
    w[XIDE_TB_WORKSPACE]=140;w[XIDE_TB_TARGET]=184;w[XIDE_TB_CONFIGURATION]=130;w[XIDE_TB_CONTEXT]=0;
    w[XIDE_TB_TASKS]=136;
    if(xideFormViewIsDesign(app->activeDocument))hideRange(w,XIDE_TB_CUT,XIDE_TB_FORMAT);
    if(occupied(w,breaks)>available)hideRange(w,XIDE_TB_REPLACE,XIDE_TB_FORMAT);
    if(occupied(w,breaks)>available) {
        w[XIDE_TB_WORKSPACE]=120;w[XIDE_TB_TARGET]=156;w[XIDE_TB_CONFIGURATION]=116;
    }
    if(occupied(w,breaks)>available)hideRange(w,XIDE_TB_CUT,XIDE_TB_PASTE);
    if(occupied(w,breaks)>available) {
        w[XIDE_TB_NEW_MENU]=w[XIDE_TB_OPEN_MENU]=w[XIDE_TB_SAVE_MENU]=0;
        w[XIDE_TB_TASKS]=32;
    }
    if(occupied(w,breaks)>available) {
        hideRange(w,XIDE_TB_WORKSPACE,XIDE_TB_CONFIGURATION);
        w[XIDE_TB_CONTEXT]=202;
    }
    if(occupied(w,breaks)>available)hideRange(w,XIDE_TB_FIND,XIDE_TB_FIND_MENU);
    if(occupied(w,breaks)>available)hideRange(w,XIDE_TB_NEW,XIDE_TB_OPEN_MENU);
    if(occupied(w,breaks)>available)hideRange(w,XIDE_TB_UNDO,XIDE_TB_REDO);
    if(occupied(w,breaks)>available)w[XIDE_TB_SAVE_ALL]=w[XIDE_TB_TEST]=0;
    if(occupied(w,breaks)>available)w[XIDE_TB_BUILD]=w[XIDE_TB_STOP_MENU]=0;
    if(occupied(w,breaks)>available)w[XIDE_TB_SAVE]=0;
    if(available<300)w[XIDE_TB_RUN_MENU]=0;
    if(w[XIDE_TB_CONTEXT]>0)w[XIDE_TB_CONTEXT]=fmaxf(40,fminf(308,available-occupied(w,breaks)+w[XIDE_TB_CONTEXT]));
    float extra=fmaxf(0,available-occupied(w,breaks));
    float x=8*scale,h=30*scale,y=(height-h)/2,returnX=0;
    int group=0;
    for(int i=0;i<XIDE_TB_COUNT;++i) {
        if(i==XIDE_TB_UNDO || i==XIDE_TB_WORKSPACE || i==XIDE_TB_BUILD) {
            xui_widget sep=v->separators[group];
            if(xuiWidgetGetVisible(sep)!=breaks[group])xuiWidgetSetVisible(sep,breaks[group]);
            if(breaks[group]) {
                xuiWidgetSetRect(sep,(xui_rect_t){x+5*scale,y+5*scale,scale,20*scale});
                x+=12*scale;
            }
            ++group;
        }
        if(i==XIDE_TB_TASKS) {
            if(back) { returnX=x+2*scale;x+=100*scale; }
            x+=extra*scale;
        }
        xui_widget button=v->controls[i];int visible=w[i]>0;
        if(xuiWidgetGetVisible(button)!=visible)xuiWidgetSetVisible(button,visible);
        xui_widget hit=v->disabledTips[i];
        int showTip=visible && !xuiWidgetGetEnabled(button);
        if(hit && xuiWidgetGetVisible(hit)!=showTip)xuiWidgetSetVisible(hit,showTip);
        if(!visible)continue;
        float inset=field(i)?2*scale:0;
        x+=inset;
        place(button,&x,y,w[i]*scale-inset*2,h,inset);
        if(hit && showTip)xuiWidgetSetRect(hit,xuiWidgetGetRect(button));
        float size=tools[i].icon==DOWN ? 12 : 18;
        xuiButtonSetIconLayout(button,XUI_BUTTON_ICON_LEFT,size*scale,(field(i)||i==XIDE_TB_TASKS)?4*scale:0);
        if(field(i) || i==XIDE_TB_TASKS)fitted(app,i,v->captions[i]);
        else label(button,v->icons[0]?"":tools[i].icon==DOWN?"▾":tools[i].name);
    }
    layoutContext(app,width,height,scale,returnX);
}
int xideMainToolbarAction(xide_app* app,int action)
{
    if(action==XIDE_ACTION_FORM_ARRANGE) {
        xide_main_toolbar* v=app->mainToolbar;
        if(!v) return 0;
        for(size_t i=0;i<CONTEXT_ACTION_COUNT;++i) if(contextualActions[i]==action) {
            xui_widget button=v->contextual[i];
            return openMenu(app,MENU_ARRANGE,xuiWidgetGetVisible(button) ? button : v->overflow)==XUI_OK;
        }
    }
    if(action==XIDE_ACTION_TARGET_CONFIGURATIONS) {
        xide_execution_context context;xideExecutionResolve(app,0,&context);
        return context.project && xideConfigurationViewOpenProject(app,context.project->id);
    }
    if(action==XIDE_ACTION_SHOW_TASKS) {
        return xideTaskViewShow(app)==XUI_OK;
    }
    return 0;
}
void xideMainToolbarLanguageMenu(xide_app* app) { if(app->mainToolbar)openMenu(app,MENU_LANGUAGE,app->statusBar); }
xui_widget xideMainToolbarControl(xide_app* app,int control) { return app->mainToolbar && control>=0 && control<XIDE_TB_COUNT ? app->mainToolbar->controls[control] : NULL; }
xui_widget xideMainToolbarMenu(xide_app* app) { return app->mainToolbar ? app->mainToolbar->menu : NULL; }
void xideMainToolbarDestroy(xide_app* app)
{
    xide_main_toolbar* v=app->mainToolbar;if(!v)return;
    clearChoices(v);free(v->choices);for(int i=0;i<ICON_COUNT;++i)if(v->icons[i])app->proxy.surfaceDestroy(&app->proxy,v->icons[i]);free(v);app->mainToolbar=NULL;
}
