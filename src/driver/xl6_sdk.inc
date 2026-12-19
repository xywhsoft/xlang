/* The registry belongs to the developer, not to a project. Never take the
 * compiler executable from a project file. Each host gets its own paths. */
#include "src/backend/xl6_target.h"
XLC_API int xlcSelectTargetV1(XLC_Context*,int,const XL6_ClangOptions*);
static XL6_ClangOptions xlTool;
static int xlSelectedTarget, xlOptimizationExplicit, xlAnalyzeClang, xlActivityAllowed;
static char xlProjectOptimization[4];
#ifdef _WIN32
#define XL_CLANG_BIN "bin/clang.exe"
#define XL_NDK_HOST "windows-x86_64"
#else
#define XL_CLANG_BIN "bin/clang"
#define XL_NDK_HOST "linux-x86_64"
#endif

static int xlTargetId(const char* name)
{
    for (int i=1;i<=3;i++) if (name && !strcmp(name,xl6TargetName(i))) return i;
    return 0;
}

static void xlToolClear(void)
{
    xrtFree((char*)xlTool.compiler);
    xrtFree((char*)xlTool.sysroot);
    xrtFree((char*)xlTool.include);
    xrtFree((char*)xlTool.extensions);
    xrtFree((char*)xlTool.common);
    memset(&xlTool,0,sizeof(xlTool));
}

static char* xlToolDir(int id)
{
    char* root=xrtEnvGet("XLANG_SDK_ROOT");
    if (!root || !*root) {
        xrtFree(root);
        char* home=xrtPathHome();
        root=home?xrtPathJoin(home,".xlang/toolchains"):NULL;
        xrtFree(home);
    }
    char* host=root?xrtPathJoin(root,XLC_NATIVE_TARGET):NULL;
    char* dir=host?xrtPathJoin(host,xl6TargetName(id)):NULL;
    xrtFree(root);xrtFree(host);
    return dir;
}

static char* xlToolField(const xvalue* value,const char* key)
{
    xstrview result;
    return value && xrtValueGetString(xrtValueObjectGet(value,xrtStrView(key)),&result) &&
        result.Size && !memchr(result.Data,0,result.Size)?xrtStrDupView(result):NULL;
}

/* Analysis needs package paths even on a machine without the target compiler. */
enum { XL_TOOL_BUILD, XL_TOOL_INSTALL, XL_TOOL_ANALYZE };
static int xlToolRead(int id,int argc,char** argv,int purpose)
{
    const int install=purpose==XL_TOOL_INSTALL;
    char *dir=xlToolDir(id),*file=dir?xrtPathJoin(dir,"target.json"):NULL;
    xvalue *saved=!install && file && xrtFileExists(file)?xrtJsonParseFile(file):NULL;
    char *app=xrtPathAppDir(),*compiler=NULL,*root=NULL,*ndk=NULL;
    char *api=xlToolField(saved,"api");
    const char *a=xlcShellFindValue(argc,argv,"--api-level",3);
    const char *cc=xlcShellFindValue(argc,argv,"--clang",3);
    const char *sr=xlcShellFindValue(argc,argv,"--sysroot",3);
    const char *android=xlcShellFindValue(argc,argv,"--ndk",3);
    const char *ext=xlcShellFindValue(argc,argv,"--extlibs",3);
    const char *level=a?a:(api?api:"24");
    int ok=0;
    xlToolClear();
    xlTool.target=id;
    xlTool.apiLevel=24;
    if (!app || !file || (id!=XL6_TARGET_ANDROID && (a || android)) || (cc && android)) goto finish;
    if (id==XL6_TARGET_ANDROID) {
        char* end=NULL;
        long n=strtol(level,&end,10);
        if (*end || n<21 || n>99) goto finish;
        xlTool.apiLevel=(int)n;
    }
    xlTool.include=xrtPathJoin(app,"include");
    xlTool.isolated=ext!=NULL;
    if (!ext && !install && (purpose==XL_TOOL_BUILD || xlAnalyzeClang))
        xlTool.common=xrtPathJoin(app,"toolchains/packages/common");
    xlTool.extensions=ext?xrtPathAbs(ext):xlToolField(saved,"extensions");
    if (!xlTool.extensions && id!=XL6_HOST_TARGET && dir) {
        char* legacy=xrtPathJoin(dir,"extlibs");
        if (legacy && xrtDirExists(legacy)) xlTool.extensions=legacy;
        else xrtFree(legacy);
    }
    if (!xlTool.extensions && (id!=XL6_HOST_TARGET || purpose!=XL_TOOL_ANALYZE || xlAnalyzeClang)) {
        char* targets=xrtPathJoin(app,"toolchains/targets");
        char* target=targets?xrtPathJoin(targets,xl6TargetName(id)):NULL;
        char* bundled=target?xrtPathJoin(target,"extlibs"):NULL;
        if (bundled && xrtDirExists(bundled)) xlTool.extensions=bundled;
        else xrtFree(bundled);
        xrtFree(target);xrtFree(targets);
    }
    if (ext && (!xlTool.extensions || !xrtDirExists(xlTool.extensions))) goto finish;
    if (purpose==XL_TOOL_ANALYZE) { ok=1; goto finish; }
    compiler=cc?xrtPathAbs(cc):xlToolField(saved,"compiler");
    root=sr?xrtPathAbs(sr):(android?NULL:xlToolField(saved,"sysroot"));
    if (id==XL6_TARGET_ANDROID && (android || !compiler)) {
        ndk=android?xrtPathAbs(android):xrtEnvGet("ANDROID_NDK_HOME");
        if (!ndk) ndk=xrtEnvGet("ANDROID_NDK_ROOT");
        xrtFree(compiler);
        compiler=ndk?xrtPathJoin(ndk,"toolchains/llvm/prebuilt/" XL_NDK_HOST "/" XL_CLANG_BIN):NULL;
    }
    if (!compiler && !android && !cc) {
        /* Resolve the portable SDK relative to xl, never to the current project.
         * Keep an external compiler paired with its own registered sysroot. */
        compiler=xrtPathJoin(app,"toolchains/llvm/" XL_CLANG_BIN);
        if (compiler && xrtFileExists(compiler)) {
            if (!root) {
                char* targets=xrtPathJoin(app,"toolchains/targets");
                char* target=targets?xrtPathJoin(targets,xl6TargetName(id)):NULL;
                root=target?xrtPathJoin(target,"sysroot"):NULL;
                if (root && !xrtDirExists(root)) { xrtFree(root);root=NULL; }
                xrtFree(target);xrtFree(targets);
            }
            if (id==XL6_TARGET_ANDROID && !root) goto finish;
        } else {
            xrtFree(compiler);
            compiler=NULL;
            if (id==XL6_TARGET_ANDROID) goto finish;
            compiler=xrtEnvGet("XLANG_CLANG");
#ifndef _WIN32
            if (!compiler) compiler=xrtStrDup("/usr/bin/clang");
#endif
        }
    }
    if (!compiler || !xrtFileExists(compiler) || !xrtPathIsAbs(compiler) ||
        !xlTool.include || (root && !xrtDirExists(root)) ||
        (id==XL6_TARGET_LINUX && id!=XL6_HOST_TARGET && !root)) goto finish;
    if (install) {
        xvalue* o=xrtValueObject();
        ok=o && xrtValueObjectSetNew(o,xrtStrView("compiler"),xrtValueString(xrtStrView(compiler))) &&
            (!root || xrtValueObjectSetNew(o,xrtStrView("sysroot"),xrtValueString(xrtStrView(root)))) &&
            (!ext || xrtValueObjectSetNew(o,xrtStrView("extensions"),xrtValueString(xrtStrView(xlTool.extensions)))) &&
            xrtValueObjectSetNew(o,xrtStrView("api"),xrtValueString(xrtStrView(level))) &&
            (xrtDirExists(dir) || xrtDirCreateAll(dir)) && xrtJsonStringifyFile(file,o,true);
        xrtValueRelease(o);
        if (!ok) goto finish;
    }
    xlTool.compiler=compiler;compiler=NULL;
    xlTool.sysroot=root;root=NULL;
    ok=1;
finish:
    xrtFree(dir);xrtFree(file);xrtFree(app);xrtFree(compiler);xrtFree(root);xrtFree(ndk);xrtFree(api);
    xrtValueRelease(saved);
    return ok;
}

static int xlSdkCommand(int argc,char** argv)
{
    if (argc>=3 && !strcmp(argv[2],"doctor")) {
        int id=xlTargetId(xlcShellFindValue(argc,argv,"--target",3));
        if (!id) return 1;
        int ready=xlToolRead(id,argc,argv,XL_TOOL_BUILD);
        char* runtime=xlTool.include?xrtPathJoin(xlTool.include,"__xl_runtime/xrt.h"):NULL;
        int headers=runtime && xrtFileExists(runtime);
        int ext=xlTool.extensions && xrtDirExists(xlTool.extensions);
        int common=xlTool.common && xrtDirExists(xlTool.common);
        xl6ConsolePrintf(XL6_CONSOLE_STDOUT,
            "%s Clang=%s\nsysroot=%s\nheaders=%s\nextlibs=%s\ncommon=%s\napiLevel=%d\n",
            xl6TargetName(id),ready?xlTool.compiler:"unavailable",xlTool.sysroot?xlTool.sysroot:"default",
            headers?runtime:"missing",ext?xlTool.extensions:"missing",common?xlTool.common:"none",
            id==XL6_TARGET_ANDROID?xlTool.apiLevel:0);
        xrtFree(runtime);
        xlToolClear();
        return ready && headers && ext?0:1;
    }
    int install=argc>=4 && !strcmp(argv[2],"install");
    int id=install?xlTargetId(argv[3]):0;
    if ((!install && (argc!=3 || strcmp(argv[2],"list"))) || (install && !id)) {
        xl6ConsolePuts(XL6_CONSOLE_STDERR,"xl sdk list | xl sdk install <target> [--clang path] [--sysroot dir] [--ndk dir] [--api-level N] [--extlibs dir]\n");
        return 1;
    }
    if (install) {
        for (int i=4;i<argc;i+=2) {
            if (i+1>=argc || (strcmp(argv[i],"--clang") && strcmp(argv[i],"--sysroot") &&
                strcmp(argv[i],"--ndk") && strcmp(argv[i],"--api-level") && strcmp(argv[i],"--extlibs"))) {
                xl6ConsolePuts(XL6_CONSOLE_STDERR,"invalid SDK registration option\n");
                return 1;
            }
        }
    }
    int success=1;
    for (int i=1;i<=3;i++) {
        if (id && i!=id) continue;
        int available=xlToolRead(i,argc,argv,install);
        xl6ConsolePrintf(XL6_CONSOLE_STDOUT,"%s%s  %s%s%s%s%s\n",xl6TargetName(i),i==XL6_HOST_TARGET?" [native TCC]":"",
            available?xlTool.compiler:"Clang SDK not configured",available && xlTool.sysroot?"  sysroot=":"",
            available && xlTool.sysroot?xlTool.sysroot:"",
            available && xlTool.extensions?"  extlibs=":"",available && xlTool.extensions?xlTool.extensions:"");
        if (install && !available) success=0;
    }
    xlToolClear();
    return success?0:1;
}

static int xlChooseTool(int argc,char** argv)
{
    const char *cc=NULL,*opt=NULL,*name=NULL;
    int build=!strcmp(argv[1],"build"),lto=0,strip=0,explicitTool=0;
    xlToolClear();
    for (int i=3;i<argc && strcmp(argv[i],"--");i++) {
        const char* arg=argv[i];
        if (!strcmp(arg,"--source-overlay") || !strcmp(arg,"--completion-at")) { i+=2; continue; }
        if (!strcmp(arg,"--target")) {
            if (name || ++i>=argc) goto bad;
            name=argv[i];
        } else if (!strcmp(arg,"--cc")) {
            if (cc || ++i>=argc) goto bad;
            cc=argv[i];
        } else if (!strncmp(arg,"-O",2)) {
            if (opt || strlen(arg)!=3 || !strchr("0123sz",arg[2])) goto bad;
            opt=arg;
        } else if (!strcmp(arg,"-flto")) lto=1;
        else if (!strcmp(arg,"--strip")) strip=1;
        else if (!strcmp(arg,"--clang") || !strcmp(arg,"--sysroot") ||
                 !strcmp(arg,"--ndk") || !strcmp(arg,"--api-level") || !strcmp(arg,"--extlibs")) {
            if (build || (strcmp(arg,"--extlibs") && strcmp(arg,"--api-level"))) explicitTool=1;
            if (++i>=argc) goto bad;
        } else if (xlcShellOptionTakesValue(arg)) i++;
    }
    xlSelectedTarget=name?xlTargetId(name):XL6_HOST_TARGET;
    if (!xlSelectedTarget || (cc && strcmp(cc,"clang") && strcmp(cc,"tcc"))) goto bad;
    xlcShellTarget=xl6TargetName(xlSelectedTarget);
    int cross=xlSelectedTarget!=XL6_HOST_TARGET;
    const char* cache=xlcShellFindValue(argc,argv,"--object-cache",3);
    const char* plan=xlcShellFindValue(argc,argv,"--plan-json",3);
    if ((xlcShellHasFlag(argc,argv,"--object-cache") && (!cache || !*cache)) ||
        (xlcShellHasFlag(argc,argv,"--plan-json") && (!plan || !*plan)) ||
        (!build && (plan || cache))) goto bad;
    int clang=plan || cache || opt || lto || strip || explicitTool || (cc && !strcmp(cc,"clang")) || (cross && build);
    int analysis=!strcmp(argv[1],"pp") || !strcmp(argv[1],"cgen") ||
        !strcmp(argv[1],"check") || !strcmp(argv[1],"ir");
    if (!build && (opt || lto || strip || explicitTool || ((cc || cross) && !analysis) ||
        (cc && !strcmp(cc,"tcc") && cross))) goto bad;
    xlAnalyzeClang=analysis && (cross || clang);
    int activity=xlcShellHasFlag(argc,argv,"--activity");
    int executable=xlcShellHasFlag(argc,argv,"--android-exe");
    if ((activity || executable) && ((!build && !analysis) || xlSelectedTarget!=XL6_TARGET_ANDROID ||
        (executable && (activity || xlcShellHasFlag(argc,argv,"--shared") || xlcShellHasFlag(argc,argv,"-shared"))))) goto bad;
    if (!build && xlcShellFindValue(argc,argv,"--api-level",3) && xlSelectedTarget!=XL6_TARGET_ANDROID) goto bad;
    if (!build && (xlAnalyzeClang || xlcShellFindValue(argc,argv,"--extlibs",3)) &&
        !xlToolRead(xlSelectedTarget,argc,argv,XL_TOOL_ANALYZE)) goto bad;
    xlActivityAllowed=(build || analysis) && xlSelectedTarget==XL6_TARGET_ANDROID && !executable &&
        !xlcShellHasFlag(argc,argv,"--static");
    if (clang && build) {
        if ((cc && !strcmp(cc,"tcc")) || xlcShellHasFlag(argc,argv,"--debug") ||
            xlcShellHasFlag(argc,argv,"--loadlib") || xlcShellHasFlag(argc,argv,"--input-report") ||
            xlcShellHasFlag(argc,argv,"--xrt-cc") ||
            (xlcShellHasFlag(argc,argv,"--static") && (activity || executable || strip))) goto bad;
        if (!xlToolRead(xlSelectedTarget,argc,argv,0)) {
            xl6ConsolePrintf(XL6_CONSOLE_STDERR,"Clang SDK missing or invalid for %s. Configure xl sdk install %s %s\n",
                xlcShellTarget,xlcShellTarget,xlSelectedTarget==3?"--ndk <path>":"--clang <path> [--sysroot dir]");
            return 0;
        }
        xlOptimizationExplicit=opt!=NULL;
        xlTool.optimization=opt?opt:"-O2";xlTool.lto=lto;xlTool.strip=strip;xlTool.activity=activity;
    }
    xlTool.target=xlSelectedTarget;
    xlTool.analyzeClang=xlAnalyzeClang;
    xlTool.plan=plan;
    xlTool.cache=cache;
    xlTool.profile=xlcShellFindValue(argc,argv,"--profile",3);
    if (xlTool.profile && strcmp(xlTool.profile,"cli") && strcmp(xlTool.profile,"desktop") &&
        strcmp(xlTool.profile,"server") && strcmp(xlTool.profile,"shared") && strcmp(xlTool.profile,"activity")) goto bad;
    if (activity) xlTool.profile="activity";
    if (xlTool.profile && !strcmp(xlTool.profile,"activity")) {
        if (!xlActivityAllowed) goto bad;
        xlTool.activity=1;
    }
    if (!xlTool.profile) xlTool.profile=xlcShellHasFlag(argc,argv,"--shared") ||
        (xlSelectedTarget==XL6_TARGET_ANDROID && !executable)?"shared":"cli";
    return 1;
bad:
    xl6ConsolePuts(XL6_CONSOLE_STDERR,"invalid compiler, optimization or target combination. Cross builds require Clang AOT, run/debug require native TCC\n");
    return 0;
}
