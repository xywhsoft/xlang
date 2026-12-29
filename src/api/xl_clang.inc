/* Clang AOT. Consume the same checked emission and ownership plan as TCC.
 * No shell expansion, no execution of a binary produced for a foreign ABI. */
typedef struct XLClangJob {
    XL_Context *ctx;
    const XL6_ClangOptions *cfg;
    XL6_CompileUnit *unit;
    const XL_StringList *extra;
    char *dir, *internal, *runtime, *publicHeaders, *runtimeHeaders, *libraryDir, *objectResponse;
    char triple[96], sysroot[4096];
    XL_StringList objects, namedLibs;
    const char **args;
    size_t count, capacity;
    int shared, xgeActivity;
    int cacheReady, cacheHits, cacheMisses;
    unsigned char compilerHash[32];
} XLClangJob;

static int xlClangPush(XLClangJob *job, const char* value)
{
    if (job->count>=65536) return 0;
    if (job->count>=job->capacity) {
        size_t cap=job->capacity?job->capacity*2:128;
        const char** args=xrtRealloc(job->args,cap*sizeof(*args));
        if (!args) return 0;
        job->args=args;
        job->capacity=cap;
    }
    job->args[job->count++]=value;
    return 1;
}

static int xlClangArg(XLClangJob *job, const char* value)
{
    return value && *value!='@' && xlClangPush(job,value);
}

static int xlClangRun(XLClangJob* job, const char* program, const char* output)
{
    xprocessconfig config;
    xprocessrunoptions options;
    xprocessresult result={0};
    xrtProcessConfigInit(&config);
    xrtProcessRunOptionsInit(&options);
    config.Program=program;
    config.Args=job->args;
    config.ArgCount=job->count;
    config.HideWindow=true;
    options.Timeout=300000;
    options.StdoutLimit=options.StderrLimit=128*1024;
    options.Overflow=XPROCESS_OVERFLOW_KEEP_FIRST;
    int ran=xrtProcessRun(&config,&options,&result);
    int ok=ran && xrtProcessResultSuccess(&result) && xrtFileExists(output);
    if (!ok) {
        if (!ran) xlSetError2(job->ctx,"cannot launch Clang toolchain",program);
        else if (result.Wait==XWAIT_TIMEOUT) xlSetError(job->ctx,"Clang timed out");
        else {
            char detail[8192];
            int n=result.StderrSize<sizeof(detail)-1?(int)result.StderrSize:(int)sizeof(detail)-1;
            snprintf(detail,sizeof(detail),"%.*s",n,n?(const char*)result.Stderr:"");
            xlSetError2(job->ctx,"Clang build failed",n?detail:program);
        }
    }
    xrtProcessResultUnit(&result);
    return ok;
}

/* Extract only the runtime units selected by the compiler, never host .o files. */
static int xlClangSource(XLClangJob* job,const char* source)
{
#ifdef XL_STATIC_TCC_VFS
    char name[1024],key[1024];
    size_t size=0;
    if (snprintf(name,sizeof(name),"__xl_compiler/%s",source)>=(int)sizeof(name) ||
        snprintf(key,sizeof(key),"__xl_clang/%s",source)>=(int)sizeof(key) ||
        !tcc_vfs_read_builtin(key,NULL,0,&size) || !size) {
        xlSetError2(job->ctx,"missing embedded runtime source",source);
        return 0;
    }
    char* path=xrtPathJoin(job->dir,name);
    char* parent=path?xrtPathParent(path):NULL;
    unsigned char* data=xrtMalloc(size);
    int ok=data && parent && (xrtDirExists(parent) || xrtDirCreateAll(parent)) &&
        tcc_vfs_read_builtin(key,data,size,&size) && xrtFileWriteAll(path,(xbytesview){data,size});
    xrtFree(path);xrtFree(parent);xrtFree(data);
    if (!ok) xlSetError2(job->ctx,"cannot unpack runtime unit",source);
    return ok;
#else
    xlSetError(job->ctx,"Clang requires the compiler SDK with embedded runtime sources");
    return 0;
#endif
}

#define XC_ARG(s) do { if (!xlClangArg(job,(s))) return 0; } while(0)
static int xlClangBase(XLClangJob* job)
{
    job->count=0;
    XC_ARG(job->triple);
    if (*job->sysroot) XC_ARG(job->sysroot);
    XC_ARG(job->cfg->optimization);
    if (job->cfg->lto) XC_ARG("-flto");
    return 1;
}

/* The declaration SDK restores feature guards from the module selection
 * present before the first include. Share that selection with the native
 * compiler and the C environment query, including project sidecars. */
static int xlClangNativeArg(void* user,const char* kind,const char* name,const char* value,int system)
{
    XLClangJob* job=(XLClangJob*)user;
    (void)system;
    if (!strcmp(kind,"define") && value && !strcmp(value,"1"))
        return xlClangArg(job,"-D") && xlClangArg(job,name);
    if (!strcmp(kind,"include"))
        return xlClangArg(job,"-I") && xlClangArg(job,name);
    return 0;
}

static int xlClangCompileArgs(XLClangJob* job,const char* source,const char* obj,int typed,int importEnv,int runtimeSource)
{
    if (!xlClangBase(job)) return 0;
    XC_ARG("-std=gnu11"); XC_ARG("-ffunction-sections"); XC_ARG("-fdata-sections");
    XC_ARG("-DXL_STATIC_EMBED");
    /* Clang and LLD provide section splitting and dead stripping for all
     * supported targets. Expose the same contract as xlVisitNativeLink. */
    if (job->unit->importDeps.nativeLinkFlags) XC_ARG("-DXL6_NATIVE_LINK_SCHEMA=1");
    if (job->shared) XC_ARG("-DXL6_BUILD_SHARED");
    if (job->xgeActivity) XC_ARG("-DXL_ANDROID_XGE");
    if (job->cfg->target==XL6_TARGET_ANDROID && job->shared && !job->objects.count)
        XC_ARG("-Dmain=xl_android_main");
    if (job->cfg->target==XL6_TARGET_WIN) {
        XC_ARG("-D_CRT_SECURE_NO_WARNINGS");XC_ARG("-DWIN32_LEAN_AND_MEAN");
    } else {
        XC_ARG("-D_GNU_SOURCE"); XC_ARG("-fPIC");
    }
    if (typed==1 || typed==2) XC_ARG("-DXL6_TYPED_ASYNC");
    if (typed==2) XC_ARG("-DXL6_CAPTURE_NO_FUTURE");
    if (typed==3) XC_ARG("-DXL6_BYTE_OWNERS");
    if (typed==4) XC_ARG("-DXL_ANDROID_ARGV");
    /* Extracted runtime .c files have no adjacent .inc fragments. Resolve
     * their quoted includes against the matching private SDK directory. */
    if (runtimeSource) { XC_ARG("-iquote"); XC_ARG(job->runtimeHeaders); }
    XC_ARG("-I"); XC_ARG(job->dir);
    XC_ARG("-I"); XC_ARG(job->internal);
    XC_ARG("-I"); XC_ARG(job->publicHeaders);
    XC_ARG("-I"); XC_ARG(job->runtime);
    XC_ARG("-I"); XC_ARG(job->cfg->include);
    for (size_t i=0;i<job->ctx->includePaths.count;i++) {
        XC_ARG("-I");XC_ARG(job->ctx->includePaths.items[i]);
    }
    if (importEnv) {
        if (!xlVisitNativeSources(job->ctx,xlClangNativeArg,job,job->unit,job->extra)) return 0;
    } else {
        for (size_t i=0;i<job->unit->importDeps.includeDirs.count;i++) {
            XC_ARG("-I");XC_ARG(job->unit->importDeps.includeDirs.items[i]);
        }
    }
    XC_ARG("-c");XC_ARG(source);XC_ARG("-o");XC_ARG(obj);
    return 1;
}

#include "src/api/xl_clang_cache.inc"

static int xlClangObject(XLClangJob *job,const char* name,const char* text,int typed)
{
    char relative[64];
    snprintf(relative,sizeof(relative),"unit%zu.o",job->objects.count);
    char *source=xrtPathJoin(text?job->dir:job->internal,name);
    char *obj=xrtPathJoin(job->dir,relative);
    int nativeSource=!strncmp(name,"csrc_",5);
    /* Generated bindings include the same public headers as package C.
     * Keep their feature selection identical, while runtime units and
     * the XRT implementation retain their own module definitions. */
    int importEnv=nativeSource || !strcmp(name,"module.c");
    int ok=source && obj && (!text || xlWriteTempTextFile(job->ctx,source,text)) &&
        xlClangCompileArgs(job,source,obj,typed,importEnv,!text) &&
        (nativeSource?xlClangCachedObject(job,source,obj):xlClangRun(job,job->cfg->compiler,obj));
    if (ok) {
        char** items=xrtRealloc(job->objects.items,(job->objects.count+1)*sizeof(char*));
        if (!items) ok=0;
        else {
            job->objects.items=items;
            items[job->objects.count++]=obj;
            obj=NULL;
        }
    }
    xrtFree(source);xrtFree(obj);
    return ok;
}

/* LLD uses the input path for DT_NEEDED when an ELF library lacks a
 * SONAME. Resolve the exact reviewed file by name in our private build
 * directory. Never add the package's whole directory to the search path. */
static int xlClangLinkLibrary(XLClangJob* job,const char* lib)
{
    if (!*lib || *lib=='-' || *lib=='@') return 0;
    if (!xlTextLooksLikePath(lib)) {
        XC_ARG("-l");
    } else if (job->cfg->target!=XL6_TARGET_WIN) {
        const char* name=lib;
        for (const char* p=lib;*p;p++) if (*p=='/' || *p=='\\') name=p+1;
        const char* so=name+strlen(name);
        while (so>name && (so[-1]=='.' || (so[-1]>='0' && so[-1]<='9'))) so--;
        if (so-name>=3 && !memcmp(so-3,".so",3) && (!*so || *so=='.')) {
            char arg[1024];
            if (snprintf(arg,sizeof(arg),"-l:%s",name)>=(int)sizeof(arg)) return 0;
            char* copy=xrtPathJoin(job->libraryDir,name);
            int ok=copy && xrtFileCopy(lib,copy,false);
            xrtFree(copy);
            if (!ok) {
                xlSetError2(job->ctx,"cannot stage missing or conflicting target shared library",lib);
                return 0;
            }
            if (!xlStringListAppend(&job->namedLibs,arg)) return 0;
            lib=job->namedLibs.items[job->namedLibs.count-1];
        }
    }
    return xlClangArg(job,lib);
}

/* On Windows a large project can exhaust the process command line just
 * by repeating the absolute temporary directory. Only private unitN.o
 * paths go in this response file, never package or user supplied flags. */
static int xlClangObjectArgs(XLClangJob* job)
{
#ifdef _WIN32
    size_t length=0;
    for (size_t i=0;i<job->objects.count;i++) length+=strlen(job->objects.items[i])+3;
    if (length>16384) {
        char* path=xrtPathJoin(job->dir,"objects.rsp");
        if (!path) return 0;
        xstrbuf lines={0};
        int ok=1;
        for (size_t n=0;ok && n<job->objects.count;n++) {
            const char* obj=job->objects.items[n];
            ok=!strpbrk(obj,"\"\r\n") && xrtStrBufAppendFormat(&lines,"\"%s\"\n",obj);
        }
        /* Use the same spelling for GNU and Windows response parsers. */
        for (size_t n=0;n<lines.Size;n++) if (lines.Data[n]=='\\') lines.Data[n]='/';
        if (ok) ok=xrtFileWriteAll(path,(xbytesview){(const unsigned char*)lines.Data,lines.Size});
        xrtStrBufFree(&lines);
        if (ok) job->objectResponse=xrtStrConcat(xrtStrView("@"),xrtStrView(path));
        if (!ok || !job->objectResponse) xlSetError2(job->ctx,"cannot write Clang object list",path);
        xrtFree(path);
        return ok && job->objectResponse && xlClangPush(job,job->objectResponse);
    }
#endif
    for (size_t i=0;i<job->objects.count;i++) XC_ARG(job->objects.items[i]);
    return 1;
}

static int xlClangLinkArgs(XLClangJob* job,const char* output)
{
    if (!xlClangBase(job)) return 0;
    XC_ARG("-fuse-ld=lld");
    if (job->cfg->target==XL6_TARGET_WIN) XC_ARG("--rtlib=compiler-rt");
    if (job->shared) XC_ARG("-shared");
    if (job->cfg->strip) XC_ARG("-s");
    XC_ARG("-Wl,--gc-sections");
    if (job->cfg->target!=XL6_TARGET_WIN) XC_ARG("-Wl,-z,defs");
    if (job->cfg->target==XL6_TARGET_ANDROID) {
        XC_ARG("-Wl,-z,max-page-size=16384");
        if (job->cfg->activity) XC_ARG("-Wl,-soname,libmain.so");
        if (job->xgeActivity) XC_ARG("-Wl,-u,ANativeActivity_onCreate");
    }
    if (!xlClangObjectArgs(job)) return 0;
    if (job->cfg->target!=XL6_TARGET_WIN) {
        job->libraryDir=xrtDirTemp(job->dir,"libs-",NULL);
        if (!job->libraryDir) return 0;
        XC_ARG("-L");XC_ARG(job->libraryDir);
    }
    for (size_t i=0;i<job->ctx->libraryPaths.count;i++) {
        XC_ARG("-L");XC_ARG(job->ctx->libraryPaths.items[i]);
    }
    for (int group=0;group<2;group++) {
        size_t count=group?job->unit->importDeps.links.count:job->ctx->linkLibraries.count;
        for (size_t i=0;i<count;i++) {
            const char* lib=group?job->unit->importDeps.links.items[i]:job->ctx->linkLibraries.items[i];
            if (!xlClangLinkLibrary(job,lib)) return 0;
        }
    }
    if (job->cfg->target==XL6_TARGET_WIN) {
        XC_ARG("-lws2_32");XC_ARG("-liphlpapi");XC_ARG("-lshell32");XC_ARG("-lole32");
        XC_ARG("-ladvapi32");XC_ARG("-luser32");XC_ARG("-lbcrypt");
    } else {
        if (job->cfg->target==XL6_TARGET_LINUX) XC_ARG("-pthread");
        else { XC_ARG("-llog"); if (job->cfg->activity) XC_ARG("-landroid"); }
        XC_ARG("-ldl"); XC_ARG("-lm");
    }
    XC_ARG("-o");XC_ARG(output);
    return 1;
}
#undef XC_ARG

static int xlClangArchive(XLClangJob* job,const char* output)
{
    char* directory=xrtPathParent(job->cfg->compiler);
#ifdef _WIN32
    const char *tool="llvm-ar.exe";
#else
    const char *tool="llvm-ar";
#endif
    char* ar=directory?xrtPathJoin(directory,tool):NULL;
    job->count=0;
    int ok=ar && xlClangArg(job,"rcs") && xlClangArg(job,output);
    if (ok) ok=xlClangObjectArgs(job);
    if (ok) ok=xlClangRun(job,ar,output);
    xrtFree(ar);xrtFree(directory);
    return ok;
}

static int xlClangTyped(const XL6_ArtifactRuntimePlan* plan,const char* path)
{
    if (plan->profile==XL6_ARTIFACT_PROFILE_BYTE_OWNERS &&
        !strcmp(path,xl6ArtifactRuntimeComponentGet(XL6_ARTIFACT_OWNERSHIP_CATALOG)->source)) return 3;
    if (plan->profile==XL6_ARTIFACT_PROFILE_TYPED_ASYNC) {
#define XL6_TYPED_ASYNC_OBJECT(Id, Path, ...) \
        if (!strcmp(path,Path)) return XL6_ARTIFACT_##Id==XL6_ARTIFACT_CAPTURE && xl6ArtifactGeneratorOnlyCapture(plan)?2:1;
#include "src/compile/xl6_typed_async.inc"
#undef XL6_TYPED_ASYNC_OBJECT
    }
    return 0;
}

#include "src/api/xl_clang_plan.inc"

static int xlClangEmit(XL_Context* ctx, XL6_CompileUnit* unit,const XL_StringList* extra,
    const XL6_ArtifactRuntimePlan* plan,const XL6_IrCgenPlan* emission,
    const char* module,int outputType,const char* output)
{
    const XL6_ClangOptions* cfg=ctx->clangOptions;
    XLClangJob j={0};
    int ok=0;
    char *implementation=NULL,*header=NULL,*product=NULL;
    if (unit->importDeps.features & (XL6_IMPORT_FEATURE_XLANG_COMPILER|XL6_IMPORT_FEATURE_XLANG_RUNTIME)) {
        xlSetError(ctx,"Embedded xlang requires a target runtime. Use native TCC or select a precompiled module provider");
        return 0;
    }
    if (ctx->resourceFiles.count || ctx->loadedLibraryCount) {
        xlSetError(ctx,"Clang AOT cannot load a host library or consume TCC resources");
        return 0;
    }
    /* Never dlopen target libraries on the build host. Each load-only
     * requirement must also have a real link input in the target package. */
    for (size_t i=0;i<unit->importDeps.loadlibs.count;i++) {
        const char *lib=unit->importDeps.loadlibs.items[i];
        int found=0;
        for (size_t j=0;j<unit->importDeps.links.count;j++)
            if (!strcmp(lib,unit->importDeps.links.items[j])) { found=1;break; }
        if (found && cfg->target!=XL6_TARGET_WIN) continue;
        xlSetError2(ctx,"Clang AOT needs a target link library or static package for",lib);
        return 0;
    }
    j.ctx=ctx;j.unit=unit;j.extra=extra;j.cfg=cfg;j.shared=outputType==TCC_OUTPUT_DLL;
    char* full=xrtPathAbs(output);
    char* destination=full?xrtPathParent(full):NULL;
    j.dir=destination?xrtDirTemp(destination,".xl-clang-",NULL):NULL;
    xrtFree(full);xrtFree(destination);
    if (!j.dir) goto done;
    j.internal=xrtPathJoin(j.dir,"__xl_compiler");
    j.publicHeaders=xrtPathJoin(cfg->include,"__xl_compiler");
    j.runtime=xrtPathJoin(cfg->include,"__xl_runtime");
    j.runtimeHeaders=xrtPathJoin(cfg->include,"__xl_compiler/src/runtime");
    product=xrtPathJoin(j.dir,cfg->target==XL6_TARGET_WIN?(j.shared?"product.dll":"product.exe"):(j.shared?"product.so":"product"));
    if (!j.internal || !j.runtime || !j.publicHeaders || !j.runtimeHeaders || !product) goto done;
    if (cfg->target==XL6_TARGET_ANDROID)
        snprintf(j.triple,sizeof(j.triple),"--target=aarch64-linux-android%d",cfg->apiLevel);
    else strcpy(j.triple,cfg->target==XL6_TARGET_WIN?"--target=x86_64-w64-windows-gnu":"--target=x86_64-linux-gnu");
    if (cfg->sysroot && *cfg->sysroot &&
        snprintf(j.sysroot,sizeof(j.sysroot),"--sysroot=%s",cfg->sysroot)>=(int)sizeof(j.sysroot)) goto done;
    if (cfg->activity) {
        for (size_t i=0;i<unit->importDeps.packageInfoCount;i++)
            if (unit->importDeps.packageInfos[i].activityProvider ||
                /* Compatibility with the first shipped Android SDK. */
                !strcmp(unit->importDeps.packageInfos[i].name,"_xge_native")) j.xgeActivity=1;
    }
    if (!xlClangObject(&j,"module.c",module,0)) goto done;
    if (cfg->activity) {
        if (!j.shared || !emission->options.emitMainWrapper) {
            xlSetError(ctx,"--activity requires an Android script or main entry");
            goto done;
        }
        const char* activity="#include <__xl_runtime/xl_android_activity.h>\n";
        /* Sokol owns ANativeActivity_onCreate and all lifecycle events. */
        if (j.xgeActivity) activity="#include <__xl_runtime/xl_android_xge.h>\n";
        if (!xlClangObject(&j,"activity.c",activity,
            unit->ir.abi.entryArgumentAbi==XL6_IR_C_ABI_RUNTIME_XVALUE_PTR?4:0)) goto done;
    }
    size_t additional=extra?extra->count:0;
    if ((unit->importDeps.cSources.count || additional) &&
        !xlEmitUnitHeaderToMemoryMapped(ctx,unit,xlNativeCHeaderGuard,&header,NULL,1,emission)) goto done;
    for (size_t i=0;i<unit->importDeps.cSources.count+additional;i++) {
        const char* file=i<unit->importDeps.cSources.count?unit->importDeps.cSources.items[i]:
            extra->items[i-unit->importDeps.cSources.count];
        char name[64],*body=NULL;
        snprintf(name,sizeof(name),"csrc_%zu.c",i);
        if (!xlBuildCSourceWrapperText(ctx,file,header,&body)) goto done;
        int built=xlClangObject(&j,name,body,0);
        xrtFree(body);
        if (!built) goto done;
    }
    if (!xlClangPlan(&j,extra,output)) goto done;
    if (outputType==TCC_OUTPUT_OBJ) {
        if (!xlClangArchive(&j,product)) goto done;
        goto publish;
    }
    for (size_t i=0;i<plan->xrtSourceCount;i++)
        if (!xlClangSource(&j,plan->xrtSources[i])) goto done;
    for (size_t i=0;i<plan->sourceCount;i++) {
        const char* src=plan->sources[i];
        if (!xlClangSource(&j,src)) goto done;
        if (!strcmp(src,"src/runtime/xl6_io_reader_all_span.c") && !xlClangSource(&j,"src/runtime/xl6_io_reader_all.c")) goto done;
        if (!strcmp(src,"src/runtime/xl6_io_reader_span.c") && !xlClangSource(&j,"src/runtime/xl6_io_reader_data.c")) goto done;
        if (!xlClangObject(&j,src,NULL,xlClangTyped(plan,src))) goto done;
    }
    if (!xl6XrtTrimBuildImplementationSourceFromPlan(&unit->importDeps,additional,plan,&implementation) ||
        !xlSaveTempTextByName(ctx,"xl6_xrt_impl.c",implementation) ||
        !xlClangObject(&j,"xl6_xrt_impl.c",implementation,0) ||
        !xlClangLinkArgs(&j,product) || !xlClangRun(&j,cfg->compiler,product)) goto done;
publish:
    ok=xrtFileMove(product,output,true);
    if (!ok) xlSetError2(ctx,"cannot install Clang output",output);
done:
    if (!ok && !ctx->lastError) xlSetError(ctx,"cannot prepare Clang build");
    for (size_t i=0;i<j.objects.count;i++) xrtFree(j.objects.items[i]);
    xrtFree(j.objects.items);xrtFree(j.args);
    xlStringListFree(&j.namedLibs);
    xrtFree(j.libraryDir);xrtFree(j.objectResponse);
    xrtFree(product);xrtFree(header);xrtFree(implementation);
    xrtFree(j.internal);xrtFree(j.runtime);xrtFree(j.publicHeaders);xrtFree(j.runtimeHeaders);
    if (j.dir) { xrtDirRemoveAll(j.dir); xrtFree(j.dir); }
    return ok;
}
