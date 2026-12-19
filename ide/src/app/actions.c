#include "ui/debug_view.h"
#include "ui/profile_view.h"
#include "ui/import_view.h"
#include "ui/template_view.h"
#include "ui/rename_view.h"
#include "ui/symbol_rename_view.h"
#include "app/actions.h"
#if XIDE_ENABLE_C_LSP
#include "ui/c_completion_view.h"
#endif
#include "ui/completion_view.h"
#include "app/xide_app.h"
#include "ui/editor_view.h"
#include "ui/form_view.h"
#include "ui/find_view.h"
#include "services/ui_font.h"
#include "ui/workspace_view.h"
#include "ui/task_view.h"
#include "services/execution_target.h"
#include "ui/main_toolbar.h"
#include "platform/path.h"
#include "ui/configuration_view.h"
#include "ui/references_view.h"
#include "ui/resource_view.h"
#include "ui/toolchain_view.h"
#include "ui/package_view.h"
#include "ui/language_view.h"
#include "ui/font_view.h"
#include "ui/settings_view.h"
#include "ui/association_view.h"
#include "ui/recovery_view.h"
#include "ui/file_changes_view.h"
#include "ui/goto_view.h"
#include "ui/catalog_view.h"
#include "ui/workbench_windows.h"
#include "services/update_client.h"
#include "ui/about_view.h"
#include "ui/home_view.h"
#include <stdlib.h>
#include <string.h>
enum requirement { WORKBENCH, FROM_SCRIPT, BUILT_TASK, WORKSPACE_VIEW, WORKSPACE, RECENT, IMPORT_VIEW, PROJECT, AVAILABLE_PROJECT, REFERENCES, RESOURCES, NEW_RESOURCE, ADD_FILE, REMOVE_FILE, RENAME_SELECTED_FILE, MIGRATE_PROJECT, PROPERTIES,
    DOCUMENTS, DOCUMENT, NAMED_DOCUMENT, RENAME_DOCUMENT, DIRTY_DOCUMENTS, UNDO, REDO, WRITABLE_DOCUMENT, SELECTED_TEXT, WRITABLE_SELECTION, NONEMPTY_DOCUMENT, LINE_COMMENT, COMPLETION, SIGNATURE, GOTO_VIEW, BUILD, RUN, BUILD_FILE, TEST, STOP, INPUT, TASK_VIEW, FONT_VIEW, RECOVERY_VIEW, CHANGES_VIEW, TOOLCHAIN_VIEW, PACKAGES_VIEW, SAVED_CHECK, CURRENT_CHECK, CANCEL_CHECK, DEFINITION, TYPE_DEFINITION, IMPLEMENTATION, HOVER, SOURCE_DECLARATION, SOURCE_DOCUMENT, FIND_REFERENCES, WORKSPACE_SYMBOLS, CALL_HIERARCHY, TYPE_HIERARCHY };
enum check_kind { NO_CHECK, THEME_CHECK, LANGUAGE_CHECK, STARTUP_CHECK, GENERATED_CHECK, WINDOW_CHECK, LAYOUT_CHECK, FORM_CHECK, ANALYSIS_CHECK };
typedef struct action_def { xide_action_info info; enum requirement need; enum check_kind check; int (*execute)(xide_app*,int); } action_def;
static int fontAction(xide_app* a,int id) { return xideSettingsViewAction(a,id); }
static int recoveryAction(xide_app* a,int id) { (void)id; return xideRecoveryViewOpen(a); }
static int packageAction(xide_app* app,int id) { (void)id; return xidePackageOpen(app); }
static int toolchainAction(xide_app* a,int id) { (void)id; return xideToolchainViewOpen(a); }
static int resourceAction(xide_app* a,int id) { return id==XIDE_ACTION_NEW_RESOURCE ? xideResourceViewOpenNew(a) : xideResourceViewOpen(a); }
static int referencesAction(xide_app* a,int id) { (void)id; return xideReferencesViewOpen(a); }
static int renameAction(xide_app* a,int id) { (void)id; return xideRenameViewOpen(a); }
static int symbolRenameAction(xide_app* a,int id) { (void)id; return xideSymbolRenameOpen(a); }
static int importAction(xide_app* a,int id) { (void)id; return xideImportViewOpen(a); }
static int changesAction(xide_app* a,int id) { (void)id; return xideFileChangesViewOpen(a); }
static int gotoAction(xide_app* a,int id) { (void)id; return xideGotoViewOpen(a); }
static int aboutAction(xide_app* a,int id) { (void)id; return xideAboutViewOpen(a); }
static int sourceAction(xide_app* a,int id) { return xideCatalogSourceOpen(a,id==XIDE_ACTION_SOURCE_DOCUMENT); }
static int recentAction(xide_app*,int);
static int contextHelp(xide_app* a,int id) {(void)id;return xideCatalogFollowNow(a,1);}
#define A(id,name,title,shorttitle,chord,key,mods,scope,cmd,need,check,proc) {{id,name,title,shorttitle,chord,key,mods,scope,cmd},need,check,proc}
#define W(id,name,title,need) A(id,name,title,NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,need,NO_CHECK,xideWorkspaceAction)
#define E(id,name,title,chord,key,mods,need,scope,cmd) A(id,name,title,NULL,chord,key,mods,scope,cmd,need,NO_CHECK,xideEditorAction)
#define V(id,name,title) A(id,name,title,NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,WINDOW_CHECK,xideWorkbenchAction)
#define L(id,name,title) A(id,name,title,NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,LAYOUT_CHECK,xideWorkbenchAction)
#define F(id,name,title,check) A(id,name,title,title,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,check,xideFormAction)
static const action_def definitions[]={
    A(XIDE_ACTION_NEW,"file.new","新建…","新建","Ctrl+N",'N',XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideNewOpenAction),
    A(XIDE_ACTION_OPEN,"file.open","打开…","打开","Ctrl+O",'O',XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideNewOpenAction),
    A(XIDE_ACTION_IMPORT_FORM,"file.importForm","导入 XGE 旧界面…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideFormImportAction),
    A(XIDE_ACTION_SETTINGS_ASSOCIATIONS,"settings.associations","文件关联…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideAssociationViewAction),
    A(XIDE_ACTION_SETTINGS,"settings.open","全部设置…",NULL,"Ctrl+,",188,XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_SETTINGS_EDITOR,"settings.editor","编辑器设置…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_SETTINGS_DOCUMENTS,"settings.documents","文档与帮助设置…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_SETTINGS_COMPILER,"settings.compiler","编译器设置…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_SETTINGS_APPEARANCE,"settings.appearance","外观设置…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_SETTINGS_LANGUAGE,"settings.language","语言服务设置…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_SETTINGS_FILE,"settings.file","打开设置文件",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_ABOUT,"help.about","关于 xlang…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,aboutAction),
    A(XIDE_ACTION_UPDATE_CHECK,"help.checkUpdates","检查更新…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideUpdateAction),
    A(XIDE_ACTION_UPDATE_REPAIR,"help.repairInstallation","更新／修复安装…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideUpdateAction),
    A(XIDE_ACTION_RESET,"view.resetLayout","重置当前布局","恢复布局",NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideWorkbenchAction),
    L(XIDE_ACTION_LAYOUT_AUTO,"view.layout.auto","自动切换布局"),
    L(XIDE_ACTION_LAYOUT_UI,"view.layout.ui","固定 UI 布局"),
    L(XIDE_ACTION_LAYOUT_CODE,"view.layout.code","固定代码布局"),
    F(XIDE_ACTION_FORM_DESIGN,"form.design","返回设计",NO_CHECK),
    F(XIDE_ACTION_FORM_LAYOUT,"form.layoutSource","生成布局",NO_CHECK),
    F(XIDE_ACTION_FORM_EVENTS,"form.eventSource","生成事件",NO_CHECK),
    F(XIDE_ACTION_FORM_BUSINESS,"form.businessSource","业务代码",NO_CHECK),
    F(XIDE_ACTION_FORM_PREVIEW,"form.preview","预览窗体",NO_CHECK),
    F(XIDE_ACTION_FORM_PREVIEW_SIZE,"form.previewSize","预览尺寸…",NO_CHECK),
    F(XIDE_ACTION_FORM_UNDO,"form.undo","撤销",NO_CHECK),
    F(XIDE_ACTION_FORM_REDO,"form.redo","重做",NO_CHECK),
    F(XIDE_ACTION_FORM_ALIGN_LEFT,"form.alignLeft","左对齐",NO_CHECK),
    F(XIDE_ACTION_FORM_ALIGN_TOP,"form.alignTop","顶对齐",NO_CHECK),
    F(XIDE_ACTION_FORM_ZOOM_IN,"form.zoomIn","放大",NO_CHECK),
    F(XIDE_ACTION_FORM_ZOOM_OUT,"form.zoomOut","缩小",NO_CHECK),
    F(XIDE_ACTION_FORM_SNAP,"form.snap","吸附",FORM_CHECK),
    F(XIDE_ACTION_FORM_ALIGN_CENTER,"form.alignCenter","水平居中",NO_CHECK),
    F(XIDE_ACTION_FORM_ALIGN_RIGHT,"form.alignRight","右对齐",NO_CHECK),
    F(XIDE_ACTION_FORM_ALIGN_MIDDLE,"form.alignMiddle","垂直居中",NO_CHECK),
    F(XIDE_ACTION_FORM_ALIGN_BOTTOM,"form.alignBottom","底对齐",NO_CHECK),
    F(XIDE_ACTION_FORM_DISTRIBUTE_H,"form.distributeHorizontal","水平等距",NO_CHECK),
    F(XIDE_ACTION_FORM_DISTRIBUTE_V,"form.distributeVertical","垂直等距",NO_CHECK),
    F(XIDE_ACTION_FORM_BRING_FORWARD,"form.bringForward","前移一位",NO_CHECK),
    F(XIDE_ACTION_FORM_SEND_BACKWARD,"form.sendBackward","后移一位",NO_CHECK),
    A(XIDE_ACTION_FORM_ARRANGE,"form.arrange","排列","排列 ▾",NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideMainToolbarAction),
    A(XIDE_ACTION_ONLINE_TUTORIAL,"help.tutorial","在线教程",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideHomeAction),
    A(XIDE_ACTION_HOME_OPEN_RECENT,"home.openRecent","打开历史记录",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideHomeAction),
    A(XIDE_ACTION_HOME_CLEAR,"home.clearRecent","清空历史记录",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideHomeAction),
    A(XIDE_ACTION_TEMPLATE_CREATE,"template.create","创建模板",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideTemplateViewAction),
    V(XIDE_ACTION_VIEW_COMMANDS,"view.commands","命令列表"),
    V(XIDE_ACTION_VIEW_WORKSPACE,"view.workspace","工作空间"),
    V(XIDE_ACTION_VIEW_PROPERTIES,"view.properties","项目属性"),
    A(XIDE_ACTION_VIEW_HOME,"view.home","首页",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideHomeAction),
    V(XIDE_ACTION_VIEW_HELP,"view.commandHelp","集成帮助"),
    V(XIDE_ACTION_VIEW_PROBLEMS,"view.problems","问题"),
    V(XIDE_ACTION_VIEW_OUTPUT,"view.output","构建输出"),
    V(XIDE_ACTION_VIEW_TERMINAL,"view.terminal","终端"),
    V(XIDE_ACTION_VIEW_TASKS,"view.tasks","任务"),
    V(XIDE_ACTION_VIEW_OUTLINE,"view.outline","文档大纲"),
    V(XIDE_ACTION_VIEW_USAGES,"view.references","引用与实现"),
    V(XIDE_ACTION_VIEW_DEBUG,"view.debug","调试"),
    A(XIDE_ACTION_DEBUG_START,"debug.start","开始调试 / 继续",NULL,"F6",XUI_KEY_F6,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_JIT,"debug.jit","即时编译调试",NULL,"Ctrl+Shift+F6",XUI_KEY_F6,XUI_MOD_CTRL|XUI_MOD_SHIFT,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_ATTACH,"debug.attach","附加到进程…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_PAUSE,"debug.pause","暂停调试",NULL,"Ctrl+F6",XUI_KEY_F6,XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_NEXT,"debug.next","逐过程",NULL,"F10",XUI_KEY_F10,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_IN,"debug.in","逐语句",NULL,"F11",XUI_KEY_F11,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_OUT,"debug.out","跳出函数",NULL,"Shift+F11",XUI_KEY_F11,XUI_MOD_SHIFT,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_STOP,"debug.stop","结束调试",NULL,"Shift+F6",XUI_KEY_F6,XUI_MOD_SHIFT,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_BREAK,"debug.break","切换断点",NULL,"F9",XUI_KEY_F9,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_CURSOR,"debug.cursor","运行到光标",NULL,"Ctrl+F10",XUI_KEY_F10,XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_CLEAR,"debug.clear","清除全部断点",NULL,"Ctrl+Shift+F9",XUI_KEY_F9,XUI_MOD_CTRL|XUI_MOD_SHIFT,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    A(XIDE_ACTION_DEBUG_WATCH,"debug.watch","添加监视",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideDebugAction),
    V(XIDE_ACTION_VIEW_PROFILE,"view.profile","性能分析"),
    A(XIDE_ACTION_PROFILE_ALL,"profile.all","分析整个项目",NULL,"Ctrl+Shift+F7",XUI_KEY_F7,XUI_MOD_CTRL|XUI_MOD_SHIFT,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideProfileAction),
    A(XIDE_ACTION_PROFILE_TRACE,"profile.trace","追踪一段执行",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideProfileAction),
    A(XIDE_ACTION_PROFILE_SAMPLE,"profile.sample","CPU 采样",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideProfileAction),
    A(XIDE_ACTION_PROFILE_ADD,"profile.add","光标处的函数加入分析组",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideProfileAction),
    A(XIDE_ACTION_PROFILE_GROUP,"profile.group","分析指定函数",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideProfileAction),
    A(XIDE_ACTION_PROFILE_OPEN,"profile.open","打开性能报告…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideProfileAction),
    A(XIDE_ACTION_PROFILE_STOP,"profile.stop","结束性能采集",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideProfileAction),
    V(XIDE_ACTION_VIEW_CALLS,"view.calls","层级"),
    V(XIDE_ACTION_VIEW_FORM_TOOLBOX,"view.formToolbox","工具箱"),
    V(XIDE_ACTION_VIEW_FORM_TREE,"view.formTree","控件树"),
    V(XIDE_ACTION_VIEW_FORM_PROPERTIES,"view.formProperties","控件属性"),
    A(XIDE_ACTION_THEME_CLASSIC,"view.theme.classic","经典浅色",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,THEME_CHECK,xideWorkbenchAction),
    A(XIDE_ACTION_THEME_GRAPHITE,"view.theme.graphite","石墨深色",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,THEME_CHECK,xideWorkbenchAction),
    A(XIDE_ACTION_THEME_PAPER,"view.theme.paper","暖纸白",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,THEME_CHECK,xideWorkbenchAction),
    A(XIDE_ACTION_THEME_OCEAN,"view.theme.ocean","海洋蓝",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,THEME_CHECK,xideWorkbenchAction),
    A(XIDE_ACTION_SAVE_WORKSPACE,"workspace.save","保存工作空间和项目",NULL,"Ctrl+Alt+S",'S',XUI_MOD_CTRL|XUI_MOD_ALT,XIDE_SHORTCUT_GLOBAL,0,WORKSPACE,NO_CHECK,xideWorkspaceAction),
    W(XIDE_ACTION_SAVE_WORKSPACE_AS,"workspace.saveAs","工作空间另存为…",WORKSPACE),
    W(XIDE_ACTION_ADD_PROJECT,"project.add","添加已有项目…",WORKSPACE),
    W(XIDE_ACTION_PROJECT_FROM_FILE,"project.fromFile","从当前脚本创建工程…",FROM_SCRIPT),
    W(XIDE_ACTION_PROJECT_STANDALONE,"project.standalone","独立打开所选工程",AVAILABLE_PROJECT),
    A(XIDE_ACTION_SHOW_GENERATED,"project.generated","显示窗体生成文件",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKSPACE_VIEW,GENERATED_CHECK,xideWorkspaceAction),
    W(XIDE_ACTION_REMOVE_PROJECT,"project.remove","从工作空间移除项目",PROJECT),
    A(XIDE_ACTION_SET_STARTUP,"project.setStartup","设为启动项目",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,AVAILABLE_PROJECT,STARTUP_CHECK,xideWorkspaceAction),
    W(XIDE_ACTION_ADD_FILE,"project.addFile","添加已有文件…",ADD_FILE),
    W(XIDE_ACTION_REMOVE_FILE,"project.removeFile","移除所选文件引用",REMOVE_FILE),
    A(XIDE_ACTION_RENAME_SELECTED_FILE,"project.renameFile","重命名所选文件…",NULL,"F2",XUI_KEY_F2,0,XIDE_SHORTCUT_WORKSPACE,0,RENAME_SELECTED_FILE,NO_CHECK,xideWorkspaceAction),
    W(XIDE_ACTION_MIGRATE_PROJECT_MANIFEST,"project.moveManifest","迁移项目清单…",MIGRATE_PROJECT),
    W(XIDE_ACTION_MIGRATE_PROJECT_DIRECTORY,"project.moveDirectory","迁移项目目录…",MIGRATE_PROJECT),
    A(XIDE_ACTION_IMPORT_LEGACY,"project.importLegacy","导入旧工作空间或项目…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,IMPORT_VIEW,NO_CHECK,importAction),
    W(XIDE_ACTION_CONFIGURATIONS,"project.configurations","构建、运行与测试配置…",AVAILABLE_PROJECT),
    W(XIDE_ACTION_APPLY_PROPERTIES,"project.applyProperties","应用项目属性",PROPERTIES),
    A(XIDE_ACTION_PACKAGES,"project.packages","扩展库管理（xlpm）…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,PACKAGES_VIEW,NO_CHECK,packageAction),
    A(XIDE_ACTION_REFERENCES,"project.references","项目文件、资源与库引用…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,REFERENCES,NO_CHECK,referencesAction),
    A(XIDE_ACTION_RESOURCES,"project.resources","Windows 资源属性…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,RESOURCES,NO_CHECK,resourceAction),
    A(XIDE_ACTION_NEW_RESOURCE,"project.newResource","新建 Windows 资源配置…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,NEW_RESOURCE,NO_CHECK,resourceAction),
    A(XIDE_ACTION_SAVE_FILE,"file.save","保存文件","保存","Ctrl+S",'S',XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,NO_CHECK,xideEditorAction),
    E(XIDE_ACTION_SAVE_FILE_AS,"file.saveAs","文件另存为…","Ctrl+Shift+S",'S',XUI_MOD_CTRL|XUI_MOD_SHIFT,DOCUMENT,XIDE_SHORTCUT_GLOBAL,0),
    E(XIDE_ACTION_SAVE_ALL_FILES,"file.saveAll","保存所有文件","Ctrl+Shift+Alt+S",'S',XUI_MOD_CTRL|XUI_MOD_SHIFT|XUI_MOD_ALT,DIRTY_DOCUMENTS,XIDE_SHORTCUT_GLOBAL,0),
    E(XIDE_ACTION_CLOSE_FILE,"file.close","关闭文件","Ctrl+W",'W',XUI_MOD_CTRL,DOCUMENT,XIDE_SHORTCUT_GLOBAL,0),
    A(XIDE_ACTION_RENAME_FILE,"file.rename","重命名当前文件…",NULL,"F2",XUI_KEY_F2,0,XIDE_SHORTCUT_EDITOR,0,RENAME_DOCUMENT,NO_CHECK,renameAction),
    A(XIDE_ACTION_RENAME_SYMBOL,"editor.renameSymbol","重命名符号…",NULL,"Ctrl+F2",XUI_KEY_F2,XUI_MOD_CTRL,XIDE_SHORTCUT_EDITOR,0,DOCUMENT,NO_CHECK,symbolRenameAction),
    A(XIDE_ACTION_FORMAT_DOCUMENT,"editor.formatDocument","格式化文档",NULL,"Shift+Alt+F",'F',XUI_MOD_SHIFT|XUI_MOD_ALT,XIDE_SHORTCUT_EDITOR,0,DOCUMENT,NO_CHECK,xideLanguageViewFormatAction),
    A(XIDE_ACTION_FORMAT_SELECTION,"editor.formatSelection","格式化选区",NULL,NULL,0,0,XIDE_SHORTCUT_EDITOR,0,DOCUMENT,NO_CHECK,xideLanguageViewFormatAction),
    A(XIDE_ACTION_EXPAND_SELECTION,"editor.expandSelection","扩大语法选区",NULL,"Shift+Alt+Right",XUI_KEY_RIGHT,XUI_MOD_SHIFT|XUI_MOD_ALT,XIDE_SHORTCUT_EDITOR,0,DOCUMENT,NO_CHECK,xideLanguageViewSelectSyntaxAction),
    A(XIDE_ACTION_SHRINK_SELECTION,"editor.shrinkSelection","缩小语法选区",NULL,"Shift+Alt+Left",XUI_KEY_LEFT,XUI_MOD_SHIFT|XUI_MOD_ALT,XIDE_SHORTCUT_EDITOR,0,DOCUMENT,NO_CHECK,xideLanguageViewSelectSyntaxAction),
    A(XIDE_ACTION_QUICK_FIX,"editor.quickFix","快速修复…",NULL,"Ctrl+.",'.',XUI_MOD_CTRL,XIDE_SHORTCUT_EDITOR,0,DOCUMENT,NO_CHECK,xideLanguageViewQuickFixAction),
    E(XIDE_ACTION_RELOAD_FILE,"file.reload","重新加载文件",NULL,0,0,NAMED_DOCUMENT,XIDE_SHORTCUT_GLOBAL,0),
    A(XIDE_ACTION_LANGUAGE_C,"editor.language.c","当前文件使用 C 语法",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,LANGUAGE_CHECK,xideEditorAction),
    A(XIDE_ACTION_LANGUAGE_XLANG,"editor.language.xlang","当前文件使用 xlang 语法",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,LANGUAGE_CHECK,xideEditorAction),
    A(XIDE_ACTION_LANGUAGE_TEXT,"editor.language.text","当前文件使用纯文本",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,LANGUAGE_CHECK,xideEditorAction),
    A(XIDE_ACTION_LANGUAGE_JSON,"editor.language.json","当前文件使用 JSON 语法",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,LANGUAGE_CHECK,xideEditorAction),
    A(XIDE_ACTION_LANGUAGE_XLON,"editor.language.xlon","当前文件使用 XLON 语法",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,LANGUAGE_CHECK,xideEditorAction),
    A(XIDE_ACTION_LANGUAGE_JSONL,"editor.language.jsonl","当前文件使用 JSONL 语法",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,LANGUAGE_CHECK,xideEditorAction),
    A(XIDE_ACTION_LANGUAGE_XLONL,"editor.language.xlonl","当前文件使用 XLONL 语法",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,DOCUMENT,LANGUAGE_CHECK,xideEditorAction),
    E(XIDE_ACTION_EDITOR_UNDO,"editor.undo","撤销","Ctrl+Z",'Z',XUI_MOD_CTRL,UNDO,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_UNDO),
    E(XIDE_ACTION_EDITOR_REDO,"editor.redo","重做","Ctrl+Y",'Y',XUI_MOD_CTRL,REDO,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_REDO),
    E(XIDE_ACTION_EDITOR_CUT,"editor.cut","剪切","Ctrl+X",'X',XUI_MOD_CTRL,WRITABLE_SELECTION,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_CUT),
    E(XIDE_ACTION_EDITOR_COPY,"editor.copy","复制","Ctrl+C",'C',XUI_MOD_CTRL,SELECTED_TEXT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_COPY),
    E(XIDE_ACTION_EDITOR_PASTE,"editor.paste","粘贴","Ctrl+V",'V',XUI_MOD_CTRL,WRITABLE_DOCUMENT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_PASTE),
    E(XIDE_ACTION_EDITOR_SELECT_ALL,"editor.selectAll","全选","Ctrl+A",'A',XUI_MOD_CTRL,NONEMPTY_DOCUMENT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_SELECT_ALL),
    E(XIDE_ACTION_EDITOR_INDENT,"editor.indent","增加缩进","Ctrl+]",']',XUI_MOD_CTRL,WRITABLE_DOCUMENT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_INDENT),
    E(XIDE_ACTION_EDITOR_OUTDENT,"editor.outdent","减少缩进","Ctrl+[",'[',XUI_MOD_CTRL,WRITABLE_DOCUMENT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_OUTDENT),
    E(XIDE_ACTION_EDITOR_COMMENT,"editor.toggleLineComment","切换行注释","Ctrl+/",'/',XUI_MOD_CTRL,LINE_COMMENT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_TOGGLE_LINE_COMMENT),
    E(XIDE_ACTION_EDITOR_FIND,"editor.find","查找…","Ctrl+F",'F',XUI_MOD_CTRL,DOCUMENT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_OPEN_FIND),
    E(XIDE_ACTION_EDITOR_REPLACE,"editor.replace","替换…","Ctrl+H",'H',XUI_MOD_CTRL,WRITABLE_DOCUMENT,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_OPEN_REPLACE),
    A(XIDE_ACTION_EDITOR_GOTO,"editor.gotoLine","跳转到行…",NULL,"Ctrl+G",'G',XUI_MOD_CTRL,XIDE_SHORTCUT_EDITOR,XUI_CODE_COMMAND_GOTO_LINE,GOTO_VIEW,NO_CHECK,gotoAction),
    E(XIDE_ACTION_EDITOR_COMPLETE,"editor.complete","代码补全","Ctrl+Space",XUI_KEY_SPACE,XUI_MOD_CTRL,COMPLETION,XIDE_SHORTCUT_EDITOR,0),
    A(XIDE_ACTION_SIGNATURE,"language.signatureHelp","参数提示",NULL,"Ctrl+Shift+Space",XUI_KEY_SPACE,XUI_MOD_CTRL|XUI_MOD_SHIFT,XIDE_SHORTCUT_EDITOR,0,SIGNATURE,NO_CHECK,xideSignatureViewAction),
    A(XIDE_ACTION_ANALYSIS_PROJECT,"analysis.project","分析目标 · 跟随工程",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKSPACE,ANALYSIS_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_ANALYSIS_WIN,"analysis.win","分析目标 · Windows x64 Clang",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKSPACE,ANALYSIS_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_ANALYSIS_LINUX,"analysis.linux","分析目标 · Linux x64",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKSPACE,ANALYSIS_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_ANALYSIS_ANDROID,"analysis.android","分析目标 · Android ARM64",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKSPACE,ANALYSIS_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_CLANG_WIN,"task.clangWin","构建 Windows x64 · Clang",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,BUILD,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_CLANG_LINUX,"task.clangLinux","构建 Linux x64 · Clang",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,BUILD,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_CLANG_ANDROID,"task.clangAndroid","构建 Android ARM64 · NDK",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,BUILD,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_BUILD,"task.build","构建当前目标","构建","F7",XUI_KEY_F7,0,XIDE_SHORTCUT_GLOBAL,0,BUILD,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_RUN,"task.run","构建并运行当前目标","运行","F5",XUI_KEY_F5,0,XIDE_SHORTCUT_GLOBAL,0,RUN,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_BUILD_FILE,"task.buildFile","构建当前文件",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,BUILD_FILE,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_RUN_FILE,"task.runFile","构建并运行当前文件",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,BUILD_FILE,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_TEST,"task.test","运行所选项目测试","测试","Ctrl+F7",XUI_KEY_F7,XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,TEST,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_STOP,"task.stop","停止当前任务","停止","Shift+F5",XUI_KEY_F5,XUI_MOD_SHIFT,XIDE_SHORTCUT_GLOBAL,0,STOP,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_STOP_ALL,"task.stopAll","停止全部任务",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,STOP,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_TARGET_CONFIGURATIONS,"task.configurations","编辑目标配置…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,TASK_VIEW,NO_CHECK,xideMainToolbarAction),
    A(XIDE_ACTION_SHOW_TASKS,"task.show","查看任务与输出",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,TASK_VIEW,NO_CHECK,xideMainToolbarAction),
    A(XIDE_ACTION_OUTPUT_FOLDER,"task.outputFolder","打开输出目录",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,BUILT_TASK,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_OUTPUT_CONTENTS,"task.outputContents","查看运行文件组成",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,BUILT_TASK,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_OPEN_RECENT,"file.openRecent","最近打开",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,RECENT,NO_CHECK,recentAction),
#if XIDE_ENABLE_C_LSP
    A(XIDE_ACTION_C_SERVER,"language.cServer","选择 C 语言服务器…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideCCompletionViewAction),
#endif
    A(XIDE_ACTION_COMPILER,"task.compiler","选择 xlang 编译器…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,TASK_VIEW,NO_CHECK,xideSettingsViewAction),
    A(XIDE_ACTION_CLOSE_INPUT,"task.closeInput","关闭会话输入",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,INPUT,NO_CHECK,xideTaskViewAction),
    A(XIDE_ACTION_TOOLCHAIN_INFO,"task.toolchainInfo","工具链信息…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,TOOLCHAIN_VIEW,NO_CHECK,toolchainAction),
    A(XIDE_ACTION_CHECK_CURRENT,"language.check","检查当前文档（含未保存依赖）",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,CURRENT_CHECK,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_OUTLINE,"language.outline","文档大纲",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,WORKBENCH,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_HOVER,"language.hover","符号信息",NULL,"Ctrl+I",'I',XUI_MOD_CTRL,XIDE_SHORTCUT_EDITOR,0,HOVER,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_CONTEXT_HELP,"help.selection","当前符号帮助",NULL,"F1",XUI_KEY_F1,0,XIDE_SHORTCUT_EDITOR,0,DOCUMENT,NO_CHECK,contextHelp),
    A(XIDE_ACTION_DEFINITION,"language.definition","转到定义",NULL,"F12",XUI_KEY_F12,0,XIDE_SHORTCUT_EDITOR,0,DEFINITION,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_TYPE_DEFINITION,"language.typeDefinition","转到类型定义",NULL,"Ctrl+Shift+F12",XUI_KEY_F12,XUI_MOD_CTRL|XUI_MOD_SHIFT,XIDE_SHORTCUT_EDITOR,0,TYPE_DEFINITION,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_IMPLEMENTATION,"language.implementation","转到实现",NULL,"Ctrl+F12",XUI_KEY_F12,XUI_MOD_CTRL,XIDE_SHORTCUT_EDITOR,0,IMPLEMENTATION,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_FIND_REFERENCES,"language.findReferences","查找引用",NULL,"Shift+F12",XUI_KEY_F12,XUI_MOD_SHIFT,XIDE_SHORTCUT_EDITOR,0,FIND_REFERENCES,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_CALL_HIERARCHY,"language.callHierarchy","查看调用层级",NULL,"Ctrl+Shift+H",'H',XUI_MOD_CTRL|XUI_MOD_SHIFT,XIDE_SHORTCUT_EDITOR,0,CALL_HIERARCHY,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_TYPE_HIERARCHY,"language.typeHierarchy","查看类型层级",NULL,"Ctrl+Alt+H",'H',XUI_MOD_CTRL|XUI_MOD_ALT,XIDE_SHORTCUT_EDITOR,0,TYPE_HIERARCHY,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_WORKSPACE_SYMBOLS,"language.workspaceSymbols","搜索工作空间符号…",NULL,"Ctrl+T",'T',XUI_MOD_CTRL,XIDE_SHORTCUT_GLOBAL,0,WORKSPACE_SYMBOLS,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_CHECK_SAVED,"language.checkSaved","检查已保存的 xlang 源码",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,SAVED_CHECK,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_CANCEL_CHECK,"language.cancelCheck","取消源码检查",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,CANCEL_CHECK,NO_CHECK,xideLanguageViewAction),
    A(XIDE_ACTION_EDITOR_FONT,"view.codeFont","代码字体…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,FONT_VIEW,NO_CHECK,fontAction),
    A(XIDE_ACTION_UI_FONT,"view.uiFont","界面字体…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,FONT_VIEW,NO_CHECK,fontAction),
    A(XIDE_ACTION_RECOVERY,"view.recovery","会话与恢复…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,RECOVERY_VIEW,NO_CHECK,recoveryAction),
    A(XIDE_ACTION_FILE_CHANGES,"view.diskChanges","磁盘变化…",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,CHANGES_VIEW,NO_CHECK,changesAction),
    A(XIDE_ACTION_SOURCE_DECLARATION,"help.sourceDeclaration","查看声明来源",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,SOURCE_DECLARATION,NO_CHECK,sourceAction),
    A(XIDE_ACTION_SOURCE_DOCUMENT,"help.sourceDocument","查看文档来源",NULL,NULL,0,0,XIDE_SHORTCUT_GLOBAL,0,SOURCE_DOCUMENT,NO_CHECK,sourceAction)
};
#undef A
#undef E
#undef W
typedef struct binding { struct binding* next; xui_widget widget; int kind,action; xui_widget_event_proc keyHandler,contextHandler,pointerHandler; void *keyUser,*contextUser,*pointerUser; } binding;
/* XUI owns the edit history. Store only IDE selection endpoints for block
   commands. A different revision (typing, reload, external edit) invalidates
   the record, including when a document slot is reused. */
typedef struct selection_mark {
    uint64_t document,revision;
    uint32_t version;
    int redo;
    xui_code_selection_t before,after;
} selection_mark;
struct xide_actions { selection_mark marks[32];unsigned nextMark; xui_widget recentMenu;xvalue* recentSource;binding* bindings; int depth; xui_widget_event_proc commandHandler; void* commandUser; };
static void recentSelected(xui_widget w,int index,int value,void* user){(void)w;(void)index;xide_app* a=user;xide_settings snapshot={0};snapshot.source=a->actions->recentSource;const char* path=value>0 ? xideSettingsRecentPath(&snapshot,(size_t)value-1):NULL;if(value<0)xideActionExecute(a,XIDE_ACTION_VIEW_HOME);else if(path)xideHomeOpenPath(a,path);}
static void recentRefresh(xide_app* a){
    xide_actions* actions=a->actions;if(actions->recentMenu&&xuiMenuGetFont(actions->recentMenu)!=a->uiFont)xuiMenuSetFont(actions->recentMenu,a->uiFont);if(!actions->recentMenu||(actions->recentSource==a->preferences.source&&xuiMenuGetItemCount(actions->recentMenu)))return;
    xide_settings snapshot={0};snapshot.source=a->preferences.source;xui_menu_item_t items[XIDE_RECENT_LIMIT]={0};size_t total=xideSettingsRecentCount(&snapshot),count=total<12 ? total:12;
    for(size_t i=0;i<count;++i){items[i].sText=xideSettingsRecentPath(&snapshot,i);items[i].iValue=(int)i+1;items[i].iState=XUI_MENU_ITEM_ENABLED;}
    if(total>count){items[count].sText="查看全部历史记录…";items[count].iValue=-1;items[count++].iState=XUI_MENU_ITEM_ENABLED;}
    if(!count){items[0].sText="暂无历史记录";}
    int result=xuiMenuSetItems(actions->recentMenu,items,count ? (int)count:1);if(result!=XUI_OK){a->frameError=result;return;}
    xvalue* source=a->preferences.source ? xrtValueRetain(a->preferences.source):NULL;xrtValueRelease(actions->recentSource);actions->recentSource=source;
}
static int recentAction(xide_app* a,int id){(void)id;recentRefresh(a);xui_rect_t r=xuiWidgetGetWorldRect(a->menuBar);return xuiMenuOpenAt(a->actions->recentMenu,a->menuBar,r.fX,r.fY+r.fH)==XUI_OK;}
size_t xideActionCount(void) { return sizeof(definitions)/sizeof(*definitions); }
const xide_action_info* xideActionAt(size_t index) { return index<xideActionCount() ? &definitions[index].info : NULL; }
static const action_def* definition(int id) { for(size_t i=0;i<xideActionCount();++i) if(definitions[i].info.id==id) return &definitions[i]; return NULL; }
const xide_action_info* xideActionFind(int id) { const action_def* d=definition(id); return d ? &d->info : NULL; }
const xide_action_info* xideActionNamed(const char* name) { if(name) for(size_t i=0;i<xideActionCount();++i) if(!strcmp(name,definitions[i].info.name)) return &definitions[i].info; return NULL; }
int xideActionsHasOtherModal(xide_app* a)
{ return a && (xideFormViewsHasModal(a) || xideSymbolRenameIsModal(a) || xideLanguageViewWorkspaceSymbolsIsOpen(a) || xideDialogIsOpen(xideHomeNewWindow(a)) || xideAssociationViewIsOpen(a) || xideSettingsViewIsOpen(a) || xideAboutViewIsOpen(a) || xideFileDialogBusy(a) || xideMessageBusy(a) || xideCatalogSourceIsOpen(a) || xideGotoViewIsOpen(a) || xidePackageIsOpen(a) || xideToolchainViewIsOpen(a) || xideResourceViewIsOpen(a) || xideImportViewIsOpen(a) || xideRenameViewIsOpen(a) || xideRenameViewHasPending(a) || xideTemplateViewIsOpen(a) || xideReferencesViewIsOpen(a) || xideConfigurationViewIsOpen(a) || xideFontViewIsOpen(a) || xideRecoveryViewIsOpen(a) || xideFileChangesViewIsOpen(a)); }
int xideActionsHasModal(xide_app* a)
{ return a && (xideUpdateIsModal(a) || xideActionsHasOtherModal(a)); }
const char* xideActionLanguage(int id)
{
    switch(id){
    case XIDE_ACTION_LANGUAGE_C:return "c";
    case XIDE_ACTION_LANGUAGE_XLANG:return "xlang";
    case XIDE_ACTION_LANGUAGE_TEXT:return "text";
    case XIDE_ACTION_LANGUAGE_JSON:return "json";
    case XIDE_ACTION_LANGUAGE_XLON:return "xlon";
    case XIDE_ACTION_LANGUAGE_JSONL:return "jsonl";
    case XIDE_ACTION_LANGUAGE_XLONL:return "xlonl";
    default:return NULL;
    }
}
xide_action_state xideActionQuery(xide_app* a,int id)
{
    const action_def* d=definition(id); xide_action_state state={0,0,"未知动作或工作台尚未就绪"};
    if(!a || !a->actions || !d || !a->context) return state;
    int windowState=d->check==WINDOW_CHECK ? xideWorkbenchWindowVisible(a,xideWorkbenchWindowForAction(id)):-1;
    xide_document* doc=a->activeDocument && a->activeDocument->open ? a->activeDocument : NULL;
    xide_project* project=xideWorkspaceFindProject(&a->workspaceModel,a->selectedProject);
    xide_project* startup=xideWorkspaceFindProject(&a->workspaceModel,a->workspaceModel.startupProject);
    if(d->check==THEME_CHECK) state.checked=a->theme==id-XIDE_ACTION_THEME_CLASSIC;
    else if(d->check==LANGUAGE_CHECK && doc) { const char* mode=xideActionLanguage(id);state.checked=mode && !strcmp(doc->language,mode); }
    else if(d->check==STARTUP_CHECK) state.checked=project && startup==project;
    else if(d->check==GENERATED_CHECK)state.checked=xideWorkspaceViewShowsGenerated(a);
    else if(d->check==WINDOW_CHECK) state.checked=windowState>0;
    else if(d->check==LAYOUT_CHECK) state.checked=a->workbenchPreference==id-XIDE_ACTION_LAYOUT_AUTO;
    else if(d->check==ANALYSIS_CHECK) state.checked=xideExecutionAnalysisTarget(a)==id-XIDE_ACTION_ANALYSIS_PROJECT;
    else if(d->check==FORM_CHECK) state.checked=xideFormActionChecked(a,id);
    int templateCreate=id==XIDE_ACTION_TEMPLATE_CREATE && xideTemplateViewIsOpen(a) && !xideMessageBusy(a) && !xideFileDialogBusy(a);
    if(!xideSymbolRenameAllowsAction(a,id)){state.reason="符号修改正在应用或等待恢复；收尾后可继续保存、文件操作和构建";return state;}
    if(id!=XIDE_ACTION_STOP && id!=XIDE_ACTION_STOP_ALL && !templateCreate && xideActionsHasModal(a)) { state.reason="请先完成或关闭当前设置窗口"; return state; }
    if(id>=XIDE_ACTION_PROFILE_ALL && id<=XIDE_ACTION_PROFILE_STOP) {
        state.enabled=xideProfileEnabled(a,id);
        state.reason=state.enabled?NULL:"请检查分析会话、调试状态及当前目标";
        return state;
    }
    if(id>=XIDE_ACTION_DEBUG_START && id<=XIDE_ACTION_DEBUG_WATCH) {
        state.enabled=xideDebugEnabled(a,id);
        state.reason=state.enabled?NULL:"请检查调试状态、当前 xlang 源文件和编译器设置";
        return state;
    }
    if(id==XIDE_ACTION_RENAME_SYMBOL){state.enabled=xideSymbolRenameCanOpen(a);state.reason=state.enabled?NULL:"请将光标放在已同步的可编辑 .xl 文件中，并使用支持符号重命名的语言服务";return state;}
    if((id>=XIDE_ACTION_FORM_DESIGN && id<=XIDE_ACTION_FORM_BUSINESS) ||
       (id>=XIDE_ACTION_FORM_UNDO && id<=XIDE_ACTION_FORM_PREVIEW_SIZE)) {
        state.enabled=xideFormActionAvailable(a,id);
        state.reason=state.enabled ? NULL : "当前窗体不可执行此命令";
        return state;
    }
    if(id==XIDE_ACTION_QUICK_FIX) {
        state.enabled=xideLanguageViewCanQuickFix(a);
        state.reason=state.enabled?NULL:"请在可编辑的 .xl 文件中使用支持快速修复的语言服务";
        return state;
    }
    if(id==XIDE_ACTION_EXPAND_SELECTION || id==XIDE_ACTION_SHRINK_SELECTION) {
        state.enabled=xideLanguageViewCanSelectSyntax(a,id);
        state.reason=state.enabled?NULL:"请在支持语法选区的 .xl 文件中操作";
        return state;
    }
    if(id==XIDE_ACTION_FORMAT_DOCUMENT || id==XIDE_ACTION_FORMAT_SELECTION) {
        state.enabled=xideLanguageViewCanFormat(a,id);
        state.reason=state.enabled ? NULL : "格式化需要可编辑的 .xl 文档、支持格式化的语言服务和有效选区";
        return state;
    }
    int loaded=a->workspaceView && a->workspaceModel.source,available=project && project->available;
    if(id==XIDE_ACTION_TARGET_CONFIGURATIONS) {
        xide_execution_context target;xideExecutionResolve(a,0,&target);
        state.enabled=a->configurationView && target.project && target.project->available;
        state.reason=state.enabled ? NULL : "请选择可用项目目标后编辑配置";return state;
    }
    int writable=doc && !xuiCodeEditIsReadonly(doc->editor);
    switch(d->need) {
    case SOURCE_DECLARATION: state.enabled=xideCatalogSourceAvailable(a,0); state.reason="请先选择命令"; break;
    case SOURCE_DOCUMENT: state.enabled=xideCatalogSourceAvailable(a,1); state.reason="当前命令没有选中的帮助文档"; break;
    case WORKBENCH: state.enabled=a->dock!=NULL && (d->check!=WINDOW_CHECK || windowState>=0); break;
    case FROM_SCRIPT:
        state.enabled=doc && a->workspaceView && !xideWorkspaceViewHasDraft(a) &&
            (doc->path ? xidePathHasExtension(doc->path,".xl"):!strcmp(doc->language,"xlang"));
        state.reason="请打开 xlang 脚本，并先应用工程属性修改";break;
    case BUILT_TASK: {
        xide_task_info info={0};xideTaskInfo(xideTaskViewSelected(a),&info);
        state.enabled=info.built;state.reason="请先选择已构建成功的任务";break;
    }
    case WORKSPACE_VIEW: state.enabled=a->workspaceView!=NULL; break;
    case RECENT: state.enabled=xideSettingsRecentCount(&a->preferences)>0;state.reason="暂无历史记录";break;
    case WORKSPACE: state.enabled=loaded; state.reason="请先打开或新建工作空间"; break;
    case PROJECT: state.enabled=a->workspaceView && project; state.reason="请选择项目"; break;
    case AVAILABLE_PROJECT: state.enabled=a->workspaceView && available; state.reason="请选择可用项目"; break;
    case RESOURCES: state.enabled=a->resourceView && available && project->resources.count && !xideWorkspaceViewHasDraft(a); state.reason="请选择含资源配置的可用项目并先应用项目属性"; break;
    case NEW_RESOURCE: state.enabled=a->resourceView && available && !xideWorkspaceViewHasDraft(a); state.reason="请选择可用项目并先应用属性草稿"; break;
    case REFERENCES: state.enabled=a->referencesView && available && !xideWorkspaceViewHasDraft(a); state.reason="请选择可用项目并先应用项目属性"; break;
    case ADD_FILE: state.enabled=loaded && (!project || available); state.reason="请先打开工作空间并选择可用目标"; break;
    case REMOVE_FILE: state.enabled=xideWorkspaceViewCanRemoveFile(a); state.reason="请选择文件引用"; break;
    case RENAME_SELECTED_FILE: state.enabled=xideWorkspaceViewCanRenameFile(a); state.reason="请选择可用的普通文件，并先处理项目属性"; break;
    case IMPORT_VIEW: state.enabled=a->importView && a->workspaceView && !xideWorkspaceViewHasDraft(a); state.reason="请先处理项目属性"; break;
    case MIGRATE_PROJECT: state.enabled=xideRenameViewCanMigrateProject(a); state.reason="请选择可用项目，并先处理项目属性"; break;
    case PROPERTIES: state.enabled=(available || a->workspaceModel.manifest) && xideWorkspaceViewHasDraft(a); state.reason="当前没有待应用的属性"; break;
    case DOCUMENTS: state.enabled=a->documents.context!=NULL; break;
    case DOCUMENT: state.enabled=doc!=NULL; state.reason="请先打开或新建文档"; break;
    case GOTO_VIEW: state.enabled=doc && a->gotoView; state.reason="请先打开或新建文档"; break;
    case NAMED_DOCUMENT: state.enabled=doc && doc->path; state.reason="未命名文档没有磁盘文件可重载"; break;
    case RENAME_DOCUMENT: state.enabled=xideRenameViewCanOpen(a); state.reason="请打开已命名的普通文件，并先处理项目属性；工程清单使用专用迁移操作"; break;
    case DIRTY_DOCUMENTS: state.enabled=xideDocumentsDirty(&a->documents); state.reason="没有待保存文档"; break;
    case UNDO: state.enabled=writable && xuiCodeDocumentCanUndo(xuiCodeEditGetDocument(doc->editor)); state.reason="当前文档没有可撤销编辑"; break;
    case REDO: state.enabled=writable && xuiCodeDocumentCanRedo(xuiCodeEditGetDocument(doc->editor)); state.reason="当前文档没有可重做编辑"; break;
    case WRITABLE_DOCUMENT: state.enabled=writable; state.reason="请选择可编辑文档"; break;
    case SELECTED_TEXT: state.enabled=doc && xuiCodeSelectionHasSelection(xuiCodeEditGetSelection(doc->editor)); state.reason="请先选择要复制的正文"; break;
    case WRITABLE_SELECTION: state.enabled=writable && xuiCodeSelectionHasSelection(xuiCodeEditGetSelection(doc->editor)); state.reason="请在可编辑文档中选择正文"; break;
    case NONEMPTY_DOCUMENT: state.enabled=doc && xuiCodeDocumentGetLength(xuiCodeEditGetDocument(doc->editor))>0; state.reason="当前文档没有正文"; break;
    case LINE_COMMENT: {
        xui_code_language_t language={0};
        state.enabled=writable && xuiCodeLanguageRegistryFind(xuiCodeEditGetLanguageRegistry(doc->editor),doc->language,&language)==XUI_OK && language.sLineComment && *language.sLineComment;
        state.reason="当前文档只读或当前语法没有行注释"; break;
    }
    case SIGNATURE: state.enabled=writable && doc->path && !strcmp(doc->language,"xlang") && a->completionView && xideTaskViewCompiler(a);state.reason="请打开 xlang 源文件并选择编译器";break;
    case COMPLETION: state.enabled=writable && (!strcmp(doc->language,"xlang") || !strcmp(doc->language,"c")) && a->catalogView; state.reason="当前文档没有目录补全"; break;
    case BUILD: case RUN: case BUILD_FILE: case TEST: state=xideExecutionQuery(a,id>=XIDE_ACTION_CLANG_WIN && id<=XIDE_ACTION_CLANG_ANDROID ? XIDE_ACTION_BUILD : id); break;
    case STOP: {
        xide_task* task=xideTaskViewSelected(a);xide_task_info info={0};xideTaskInfo(task,&info);
        state.enabled=id==XIDE_ACTION_STOP_ALL ? a->tasks && xideTasksBusy(a->tasks) : task && info.state<XIDE_TASK_SUCCEEDED;
        state.reason=id==XIDE_ACTION_STOP_ALL ? "没有活动或排队任务" : "当前所选任务没有运行；可从任务列表选择其他任务";break;
    }
    case INPUT: state.enabled=xideTaskInputOpen(xideTaskViewSelected(a)); state.reason="当前所选任务没有开放的会话输入"; break;
    case TASK_VIEW: state.enabled=a->taskView!=NULL; break;
    case FONT_VIEW: state.enabled=a->fontView!=NULL; break;
    case RECOVERY_VIEW: state.enabled=a->recoveryView!=NULL; break;
    case PACKAGES_VIEW: state.enabled=xidePackageCanOpen(a); state.reason="请先选择已保存的项目，并等待构建或调试结束"; break;
    case TOOLCHAIN_VIEW: state.enabled=xideToolchainViewCanOpen(a); state.reason="请先选择编译器，或等待上次查询结束"; break;
    case SAVED_CHECK: state.enabled=xideLanguageViewCanCheck(a); state.reason="请选择保存后的 .xl 文档与编译器，并等待上次检查结束"; break;
    case CURRENT_CHECK: state.enabled=xideLanguageViewCanCheckCurrent(a); state.reason="请选择命名的 C/xlang 文档并配置相应语言服务，先处理外部冲突"; break;
    case HOVER: state.enabled=xideLanguageViewCanHover(a); state.reason="请先完成当前文档分析，并配置支持语义索引的语言服务"; break;
    case DEFINITION: state.enabled=xideLanguageViewCanDefine(a); state.reason="请先完成当前文档分析，并配置支持语义索引的语言服务"; break;
    case TYPE_DEFINITION: state.enabled=xideLanguageViewCanDefineType(a); state.reason="请打开 xlang 文档，并配置支持类型定义的语言服务"; break;
    case IMPLEMENTATION: state.enabled=xideLanguageViewCanFindImplementation(a); state.reason="请打开 xlang 源码，并使用支持实现导航的语言服务"; break;
    case FIND_REFERENCES: state.enabled=xideLanguageViewCanFindReferences(a); state.reason="请打开 xlang 源码，并使用支持查找引用的语言服务"; break;
    case CALL_HIERARCHY: state.enabled=xideLanguageViewCanCalls(a); state.reason="请打开 xlang 源码，并使用支持调用层级的语言服务"; break;
    case TYPE_HIERARCHY: state.enabled=xideLanguageViewCanTypes(a); state.reason="请打开 xlang 源码，并使用支持类型层级的语言服务"; break;
    case WORKSPACE_SYMBOLS:state.enabled=xideLanguageViewCanSearchWorkspace(a);state.reason="请等待源码检查完成，并配置可用的 xlang 工具链";break;
    case CANCEL_CHECK: state.enabled=xideLanguageViewCanCancel(a); state.reason="没有正在进行或自动复查的源码检查"; break;
    case CHANGES_VIEW: state.enabled=a->fileChangesView!=NULL; break;
    }
    if(state.enabled) state.reason=NULL;
    return state;
}
static void runEditorAction(xide_app* a,const action_def* d,int id)
{
    xide_document* doc=a->activeDocument;
    int undo=id==XIDE_ACTION_EDITOR_UNDO,redo=id==XIDE_ACTION_EDITOR_REDO;
    int block=id==XIDE_ACTION_EDITOR_INDENT || id==XIDE_ACTION_EDITOR_OUTDENT || id==XIDE_ACTION_EDITOR_COMMENT;
    if(!doc || !doc->open || doc->formView || !(undo || redo || block)){
        d->execute(a,id);return;
    }
    xui_code_document text=xuiCodeEditGetDocument(doc->editor);
    xui_code_selection_model selection=xuiCodeEditGetSelection(doc->editor);
    selection_mark mark={.document=doc->id,.revision=doc->revision,.version=xuiCodeDocumentGetVersion(text)};
    int eligible=block && xuiCodeSelectionGetState(selection,&mark.before)==XUI_OK;
    selection_mark* matched=NULL;
    if(!block)for(size_t i=0;i<32;++i){
        selection_mark* m=&a->actions->marks[i];
        if(m->document==doc->id && m->revision==doc->revision && m->version==mark.version && m->redo==redo){
            matched=m;break;
        }
    }
    d->execute(a,id);
    if(a->activeDocument!=doc || !doc->open || doc->id!=mark.document || !doc->revision)return;
    uint32_t version=xuiCodeDocumentGetVersion(text);
    if(version==mark.version)return;
    if(matched){
        const xui_code_selection_t* range=undo ? &matched->before:&matched->after;
        xuiCodeSelectionSetRange(selection,text,range->iAnchorOffset,range->iCaretOffset);
        matched->version=version;matched->revision=doc->revision;matched->redo=undo;
    }else if(eligible && xuiCodeSelectionGetState(selection,&mark.after)==XUI_OK){
        mark.version=version;mark.revision=doc->revision;
        a->actions->marks[a->actions->nextMark++%32]=mark;
    }
}
int xideActionExecute(xide_app* app,int id)
{
    const action_def* d=definition(id); if(!d) return XIDE_ACTION_UNKNOWN;
    if(!xideActionQuery(app,id).enabled) return XIDE_ACTION_DISABLED;
    if(!app->actions->depth) xideMessageBeginAction(app,id);
    ++app->actions->depth; runEditorAction(app,d,id); --app->actions->depth;
    if(!app->actions->depth) xideMessageEndOperation(app);
    xideActionsRefresh(app); xgeRenderRequest(); return XIDE_ACTION_DISPATCHED;
}
void xideDispatchAction(xide_app* app,int id) { (void)xideActionExecute(app,id); }
static int command(xui_widget widget,const xui_event_t* event,void* user)
{
    xide_app* app=user; xide_actions* actions=app->actions;
    if(!actions->depth && event->iPhase==XUI_EVENT_PHASE_CAPTURE) {
        /* A native CodeEdit shortcut/context menu targets its own document.
           Plain fields, read-only help and find inputs keep SDK behavior. */
        for(size_t j=0;j<app->documents.count;++j) {
            xide_document* doc=app->documents.items[j];
            if(!doc->open || event->pTarget!=doc->editor) continue;
            for(size_t i=0;i<xideActionCount();++i) if(definitions[i].info.codeCommand==event->iCommand && event->iCommand) {
                app->activeDocument=doc; xideActionExecute(app,definitions[i].info.id); return XUI_EVENT_DISPATCH_STOP;
            }
        }
    }
    return actions->commandHandler ? actions->commandHandler(widget,event,actions->commandUser) : XUI_OK;
}
int xideActionsInit(xide_app* app)
{
    if(!app || !app->context || !app->root) return XUI_ERROR_INVALID_ARGUMENT;
    if(app->actions) return XUI_OK;
    app->actions=calloc(1,sizeof(*app->actions)); if(!app->actions) return XUI_ERROR_OUT_OF_MEMORY;
    int ret=xuiWidgetGetEventHandler(app->root,XUI_EVENT_COMMAND,&app->actions->commandHandler,&app->actions->commandUser);
    if(ret==XUI_OK) ret=xuiWidgetSetEventHandler(app->root,XUI_EVENT_COMMAND,command,app);
    if(ret!=XUI_OK) { free(app->actions); app->actions=NULL; }
    return ret;
}
void xideActionsDestroy(xide_app* app)
{
    if(!app || !app->actions) return;
    binding* b=app->actions->bindings; while(b) { binding* next=b->next; free(b); b=next; }
    xrtValueRelease(app->actions->recentSource);free(app->actions); app->actions=NULL;
}
static int bind(xide_app* app,xui_widget widget,int kind,int id)
{
    for(binding* b=app->actions->bindings;b;b=b->next) if(b->widget==widget) { b->kind=kind; b->action=id; return XUI_OK; }
    binding* b=calloc(1,sizeof(*b)); if(!b) return XUI_ERROR_OUT_OF_MEMORY;
    b->next=app->actions->bindings; b->widget=widget; b->kind=kind; b->action=id; app->actions->bindings=b; return XUI_OK;
}
static void selected(xui_widget widget,int index,int id,void* user) { (void)widget; (void)index; xideDispatchAction(user,id); }
static void clicked(xui_widget widget,void* user)
{
    xide_app* app=user; for(binding* b=app->actions->bindings;b;b=b->next) if(b->widget==widget && b->kind==2) { xideDispatchAction(app,b->action); return; }
}
int xideActionsMenu(xide_app* app,xui_widget menu,const int* ids,size_t count)
{
    if(!app || !app->actions || !menu || !ids || !count || count>64) return XUI_ERROR_INVALID_ARGUMENT;
    xui_menu_item_t items[64]={0};
    for(size_t i=0;i<count;++i) {
        if(!ids[i]) { items[i].iType=XUI_MENU_ITEM_SEPARATOR; continue; }
        const action_def* d=definition(ids[i]); if(!d) return XUI_ERROR_INVALID_ARGUMENT;
        items[i].sText=d->info.title; items[i].sShortcut=d->info.shortcut; items[i].iValue=ids[i];
        if(ids[i]==XIDE_ACTION_OPEN_RECENT){if(!app->actions->recentMenu){xui_menu_desc_t desc={0};desc.iSize=sizeof(desc);desc.pFont=app->uiFont;desc.pOwner=menu;int result=xuiMenuCreate(app->context,&app->actions->recentMenu,&desc);if(result!=XUI_OK)return result;result=xuiMenuSetSelect(app->actions->recentMenu,recentSelected,app);if(result!=XUI_OK)return result;}items[i].pSubmenu=app->actions->recentMenu;recentRefresh(app);}
        items[i].iType=d->check==NO_CHECK ? XUI_MENU_ITEM_NORMAL : (d->check==STARTUP_CHECK || d->check==GENERATED_CHECK || d->check==WINDOW_CHECK || d->check==FORM_CHECK) ? XUI_MENU_ITEM_CHECK : XUI_MENU_ITEM_RADIO;
        if(items[i].pSubmenu)items[i].iType=XUI_MENU_ITEM_SUBMENU;
    }
    int ret=xuiMenuSetItems(menu,items,(int)count);
    if(ret==XUI_OK) ret=xuiMenuSetSelect(menu,selected,app);
    if(ret==XUI_OK) ret=bind(app,menu,0,0);
    xideActionsRefresh(app); return ret;
}
int xideActionsToolbar(xide_app* app,xui_widget toolbar,const int* ids,size_t count)
{
    if(!app || !app->actions || !toolbar || !ids || !count || count>64) return XUI_ERROR_INVALID_ARGUMENT;
    xui_toolbar_item_t items[64]={0};
    for(size_t i=0;i<count;++i) {
        if(!ids[i]) { items[i].iType=XUI_TOOLBAR_ITEM_SEPARATOR; continue; }
        const xide_action_info* d=xideActionFind(ids[i]); if(!d) return XUI_ERROR_INVALID_ARGUMENT;
        items[i].sText=d->toolbarTitle ? d->toolbarTitle : d->title; items[i].iValue=ids[i];
    }
    int ret=xuiToolbarSetItems(toolbar,items,(int)count);
    if(ret==XUI_OK) ret=xuiToolbarSetSelect(toolbar,selected,app);
    if(ret==XUI_OK) ret=bind(app,toolbar,1,0);
    xideActionsRefresh(app); return ret;
}
int xideActionsButton(xide_app* app,xui_widget button,int id)
{
    if(!app || !app->actions || !button || !definition(id)) return XUI_ERROR_INVALID_ARGUMENT;
    int ret=bind(app,button,2,id); if(ret==XUI_OK) ret=xuiButtonSetClick(button,clicked,app);
    xideActionsRefresh(app); return ret;
}
static xide_document* documentFor(xide_app* app,xui_widget widget)
{
    for(size_t i=0;i<app->documents.count;++i) if(app->documents.items[i]->open && app->documents.items[i]->editor==widget) return app->documents.items[i];
    return NULL;
}
static const action_def* codeDefinition(int command)
{ for(size_t i=0;i<xideActionCount();++i) if(command && definitions[i].info.codeCommand==command) return &definitions[i]; return NULL; }
static binding* widgetBinding(xide_app* app,xui_widget widget,int kind)
{ for(binding* b=app->actions->bindings;b;b=b->next) if(b->widget==widget && b->kind==kind) return b; return NULL; }
static xide_document* menuDocument(xide_app* app,xui_widget menu)
{ for(size_t i=0;i<app->documents.count;++i) { xide_document* d=app->documents.items[i]; if(d->open && xuiCodeEditGetMenuWidget(d->editor)==menu) return d; } return NULL; }
static const action_def* menuCodeDefinition(xui_widget menu,int index)
{
    const xui_menu_item_t* item=index>=0 ? xuiMenuGetItem(menu,index) : NULL;
    if(item && item->sText) for(size_t i=0;i<xideActionCount();++i) if((definitions[i].info.codeCommand || definitions[i].info.id==XIDE_ACTION_PROFILE_ADD) && !strcmp(item->sText,definitions[i].info.title)) return &definitions[i];
    return NULL;
}
static int nativeMenuEvent(xui_widget widget,const xui_event_t* event,void* user)
{
    xide_app* app=user; binding* b=widgetBinding(app,widget,4);
    int choose=(event->iType==XUI_EVENT_POINTER_UP && event->iButton==XUI_POINTER_BUTTON_LEFT) || (event->iType==XUI_EVENT_KEY_DOWN && (event->iKey==XUI_KEY_ENTER || event->iKey==XUI_KEY_SPACE));
    const action_def* d=choose ? menuCodeDefinition(widget,xuiMenuGetHoverIndex(widget)) : NULL;
    if(d && event->iPhase==XUI_EVENT_PHASE_TARGET) {
        xide_document* doc=menuDocument(app,widget); xuiMenuClose(widget);
        if(doc) { app->activeDocument=doc; xideActionExecute(app,d->info.id); }
        return XUI_EVENT_DISPATCH_STOP;
    }
    xui_widget_event_proc original=b ? (event->iType==XUI_EVENT_KEY_DOWN ? b->keyHandler : b->pointerHandler) : NULL;
    void* data=b ? (event->iType==XUI_EVENT_KEY_DOWN ? b->keyUser : b->pointerUser) : NULL;
    return original ? original(widget,event,data) : XUI_OK;
}
static int bindNativeMenu(xide_app* app,xui_widget editor)
{
    xui_widget menu=xuiCodeEditGetMenuWidget(editor); if(!menu || widgetBinding(app,menu,4)) return XUI_OK;
    int fontResult=xideUiFontBindMenu(app,menu); if(fontResult!=XUI_OK) return fontResult;
    xui_widget_event_proc key=NULL,pointer=NULL; void *keyUser=NULL,*pointerUser=NULL;
    int ret=xuiWidgetGetEventHandler(menu,XUI_EVENT_KEY_DOWN,&key,&keyUser);
    if(ret==XUI_OK) ret=xuiWidgetGetEventHandler(menu,XUI_EVENT_POINTER_UP,&pointer,&pointerUser);
    if(ret==XUI_OK) ret=bind(app,menu,4,0);
    if(ret!=XUI_OK) return ret;
    binding* b=app->actions->bindings; b->keyHandler=key; b->keyUser=keyUser; b->pointerHandler=pointer; b->pointerUser=pointerUser;
    ret=xuiWidgetSetEventHandler(menu,XUI_EVENT_KEY_DOWN,nativeMenuEvent,app);
    if(ret==XUI_OK) ret=xuiWidgetSetEventHandler(menu,XUI_EVENT_POINTER_UP,nativeMenuEvent,app);
    if(ret!=XUI_OK) {
        xuiWidgetSetEventHandler(menu,XUI_EVENT_KEY_DOWN,key,keyUser); xuiWidgetSetEventHandler(menu,XUI_EVENT_POINTER_UP,pointer,pointerUser);
        app->actions->bindings=b->next; free(b);
    }
    return ret;
}
static int editorContext(xui_widget widget,const xui_event_t* event,void* user)
{
    xide_app* app=user; binding* b=widgetBinding(app,widget,3);
    int ret=b && b->contextHandler ? b->contextHandler(widget,event,b->contextUser) : XUI_OK;
    int attached=bindNativeMenu(app,widget); return attached==XUI_OK ? ret : attached;
}
static int editorKey(xui_widget widget,const xui_event_t* event,void* user)
{
    xide_app* app=user; binding* b=NULL;
    for(binding* item=app->actions->bindings;item;item=item->next) if(item->widget==widget && item->kind==3) { b=item; break; }
    if(event->iPhase==XUI_EVENT_PHASE_TARGET) {
        int key=event->iKey; if(key>='a' && key<='z') key-=('a'-'A');
        if(key==XUI_KEY_F3 && !(event->iModifiers&~XUI_MOD_SHIFT) && !xideActionsHasModal(app)) {
            xide_document* doc=documentFor(app,widget);if(doc)app->activeDocument=doc;
            if(xideFindViewNavigate(app,!!(event->iModifiers&XUI_MOD_SHIFT)))return XUI_EVENT_DISPATCH_STOP;
        }
        for(size_t i=0;i<xideActionCount();++i) {
            const xide_action_info* action=&definitions[i].info;
            if(action->shortcutScope!=XIDE_SHORTCUT_EDITOR || !action->key || key!=action->key || event->iModifiers!=action->modifiers) continue;
            xide_document* doc=documentFor(app,widget); if(doc) { app->activeDocument=doc; xideActionExecute(app,action->id); }
            /* The pinned SDK handles focus-target keys before root hotkeys.
               Consume registered editor chords even when disabled. */
            return XUI_EVENT_DISPATCH_STOP;
        }
    }
    return b && b->keyHandler ? b->keyHandler(widget,event,b->keyUser) : XUI_OK;
}
static int editorCommand(xui_widget widget,int command,const void* data,int* handled,void* user)
{
    (void)data; xide_app* app=user; const action_def* d=codeDefinition(command);
    if(handled) *handled=0;
    if(!d || !handled) return XUI_ERROR_UNSUPPORTED;
    if(app->actions->depth) return XUI_OK; /* Registry's own native command. */
    xide_document* doc=documentFor(app,widget); if(doc) { app->activeDocument=doc; xideActionExecute(app,d->info.id); }
    *handled=1; return XUI_OK;
}
static int editorCommandEnabled(xui_widget widget,int command,int* enabled,void* user)
{
    xide_app* app=user; const action_def* d=codeDefinition(command); if(!d || !enabled) return XUI_ERROR_UNSUPPORTED;
    xide_document* saved=app->activeDocument; app->activeDocument=documentFor(app,widget);
    *enabled=xideActionQuery(app,d->info.id).enabled; app->activeDocument=saved; return XUI_OK;
}
int xideActionsBindEditor(xide_app* app,xui_widget editor)
{
    if(!app || !app->actions || !editor) return XUI_ERROR_INVALID_ARGUMENT;
    binding* b=NULL; for(binding* item=app->actions->bindings;item;item=item->next) if(item->widget==editor && item->kind==3) { b=item; break; }
    if(!b) {
        xui_widget_event_proc original=NULL; void* data=NULL;
        int ret=xuiWidgetGetEventHandler(editor,XUI_EVENT_KEY_DOWN,&original,&data); if(ret!=XUI_OK) return ret;
        ret=bind(app,editor,3,0); if(ret!=XUI_OK) return ret;
        b=app->actions->bindings; b->keyHandler=original; b->keyUser=data;
        ret=xuiWidgetGetEventHandler(editor,XUI_EVENT_CONTEXT_MENU,&b->contextHandler,&b->contextUser);
        if(ret==XUI_OK) ret=xuiWidgetSetEventHandler(editor,XUI_EVENT_KEY_DOWN,editorKey,app);
        if(ret==XUI_OK) ret=xuiWidgetSetEventHandler(editor,XUI_EVENT_CONTEXT_MENU,editorContext,app);
        if(ret!=XUI_OK) {
            xuiWidgetSetEventHandler(editor,XUI_EVENT_KEY_DOWN,b->keyHandler,b->keyUser); xuiWidgetSetEventHandler(editor,XUI_EVENT_CONTEXT_MENU,b->contextHandler,b->contextUser);
            app->actions->bindings=b->next; free(b); return ret;
        }
    }
    xui_code_provider_set providers=xuiCodeEditGetProviders(editor);
    int ret=xuiCodeProviderSetCommand(providers,editorCommand,app);
    if(ret==XUI_OK) ret=xuiCodeProviderSetCommandEnabled(providers,editorCommandEnabled,app);
    for(size_t i=0;ret==XUI_OK && i<xideActionCount();++i) if(definitions[i].info.codeCommand) {
        /* Native edit commands need not have a context-menu title slot. */
        const char* title=xuiCodeEditGetMenuTitle(editor,definitions[i].info.codeCommand);
        if(title && *title) ret=xuiCodeEditSetMenuTitle(editor,definitions[i].info.codeCommand,definitions[i].info.title);
    }
    return ret;
}
void xideActionsRefresh(xide_app* app)
{
    if(app&&app->actions)recentRefresh(app);
    if(!app || !app->actions || !app->context) return;
    for(binding* b=app->actions->bindings;b;b=b->next) {
        if(b->kind==3) { int ret=bindNativeMenu(app,b->widget); if(ret!=XUI_OK) app->frameError=ret; continue; }
        if(b->kind==4) {
            /* CodeEdit queries the command provider when opening its menu.
             * Only an open menu needs live updates while other tabs change. */
            if(!xuiMenuIsOpen(b->widget))continue;
            xide_document* saved=app->activeDocument; app->activeDocument=menuDocument(app,b->widget);
            if(app->activeDocument && app->activeDocument->language && !strcmp(app->activeDocument->language,"xlang")) {
                int count=xuiMenuGetItemCount(b->widget);
                const action_def* last=menuCodeDefinition(b->widget,count-1);
                if(!last || last->info.id!=XIDE_ACTION_PROFILE_ADD) {
                    const xide_action_info* profile=xideActionFind(XIDE_ACTION_PROFILE_ADD);
                    xui_menu_item_t item={.sText=profile->title,.iState=XUI_MENU_ITEM_ENABLED,.iValue=XIDE_ACTION_PROFILE_ADD};
                    xuiMenuAddItem(b->widget,&item);
                }
            }
            for(int i=0;i<xuiMenuGetItemCount(b->widget);++i) {
                const action_def* d=menuCodeDefinition(b->widget,i); if(!d) continue;
                uint32_t wanted=xideActionQuery(app,d->info.id).enabled ? XUI_MENU_ITEM_ENABLED : 0;
                if((xuiMenuGetItemState(b->widget,i)&XUI_MENU_ITEM_ENABLED)!=wanted) xuiMenuSetItemState(b->widget,i,XUI_MENU_ITEM_ENABLED,wanted);
            }
            app->activeDocument=saved; continue;
        }
        if(b->kind==2) {
            int enabled=xideActionQuery(app,b->action).enabled;
            if(xuiWidgetGetEnabled(b->widget)!=enabled) xuiWidgetSetEnabled(b->widget,enabled);
            const uint32_t priorities[]={XUI_WIDGET_STATE_DISABLED,XUI_WIDGET_STATE_ACTIVE,XUI_WIDGET_STATE_HOVER,XUI_WIDGET_STATE_FOCUS};
            uint32_t input=xuiWidgetGetInputState(b->widget),wanted=0;
            for(size_t i=0;i<sizeof(priorities)/sizeof(*priorities);++i) if(input&priorities[i]) { wanted=priorities[i]; break; }
            if(xuiWidgetGetStateId(b->widget)!=wanted) xuiWidgetSetStateId(b->widget,wanted);
            continue;
        }
        int count=b->kind ? xuiToolbarGetItemCount(b->widget) : xuiMenuGetItemCount(b->widget);
        for(int i=0;i<count;++i) {
            int id;
            if(b->kind) { const xui_toolbar_item_t* item=xuiToolbarGetItem(b->widget,i); id=item ? item->iValue : 0; }
            else { const xui_menu_item_t* item=xuiMenuGetItem(b->widget,i); id=item ? item->iValue : 0; }
            if(!definition(id)) continue;
            xide_action_state state=xideActionQuery(app,id);
            if(b->kind) { if(xuiToolbarIsItemEnabled(b->widget,i)!=state.enabled) xuiToolbarSetItemEnabled(b->widget,i,state.enabled); if(xuiToolbarGetItemChecked(b->widget,i)!=state.checked) xuiToolbarSetItemChecked(b->widget,i,state.checked); }
            else { uint32_t mask=XUI_MENU_ITEM_ENABLED|XUI_MENU_ITEM_CHECKED,wanted=(state.enabled ? XUI_MENU_ITEM_ENABLED : 0)|(state.checked ? XUI_MENU_ITEM_CHECKED : 0); if((xuiMenuGetItemState(b->widget,i)&mask)!=wanted) xuiMenuSetItemState(b->widget,i,mask,wanted); }
        }
    }
}
