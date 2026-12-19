#include "services/analysis_context.h"
#include "platform/path.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static xls_context* contextFail(xide_model_error* error,int code,const char* message)
{ if(error) { error->code=code; snprintf(error->message,sizeof(error->message),"%s",message); } return NULL; }
static xls_context* create(const xls_context_spec* spec,xide_model_error* error)
{
    enum xls_context_error status;
    xls_context* result=xlsContextCreate(spec,16u*1024u*1024u,&status);
    if(result) { if(error) memset(error,0,sizeof(*error)); return result; }
    return contextFail(error,status==XLS_CONTEXT_MEMORY ? XIDE_MODEL_MEMORY : XIDE_MODEL_INVALID,
        status==XLS_CONTEXT_LIMIT ? "Analysis context capacity exceeded." : "Invalid analysis context or unavailable memory.");
}
static xls_context_strings strings(const xide_strings* value)
{ return (xls_context_strings){(const char* const*)value->items,value->count}; }
xls_context* xideAnalysisProjectContext(const xide_project* project,const char* configuration,
    const char* profile,const char* packagePath,xide_model_error* error)
{
    if(!project || !project->available || !project->manifest || !project->entry ||
        (project->configurationCount && !project->configurations) || (project->files.count && !project->files.items))
        return contextFail(error,XIDE_MODEL_INVALID,"An available decoded project is required.");
    const char* id=configuration ? configuration : project->activeConfiguration;
    const xide_configuration* chosen=NULL;
    if(project->configurationCount) {
        if(id && *id) for(size_t i=0;i<project->configurationCount;++i)
            if(!strcmp(project->configurations[i].id,id)) { chosen=&project->configurations[i]; break; }
        if(!chosen) return contextFail(error,XIDE_MODEL_INVALID,"Analysis configuration does not exist.");
    } else if(id && *id) return contextFail(error,XIDE_MODEL_INVALID,"Implicit project configuration has no ID.");
    if(project->files.count>65536) return contextFail(error,XIDE_MODEL_INVALID,"Too many analysis members.");
    char* directory=xidePathDirectory(project->manifest);
    const char** members=project->files.count ? xrtMalloc(project->files.count*sizeof(*members)) : NULL;
    if(!directory || (project->files.count && !members)) {
        free(directory); xrtFree(members); return contextFail(error,XIDE_MODEL_MEMORY,"Cannot capture analysis context.");
    }
    for(size_t i=0;i<project->files.count;++i) members[i]=project->files.items[i].path;
    xls_context_spec spec={.kind=XLS_CONTEXT_PROJECT,.project=project->manifest,.configuration=chosen ? chosen->id : "",
        .entry=project->entry,.directory=directory,.analysisProfile=profile,.targetKind=project->kind,.packagePath=packagePath};
    const xvalue* packages=project->source ? xrtValueObjectGet(project->source,xrtStrView("packageReferences")) : NULL;
    if(packages && xrtValueType(packages)!=XVALUE_ARRAY) {
        xrtFree(members);free(directory);
        return contextFail(error,XIDE_MODEL_INVALID,"Invalid packageReferences array.");
    }
    if(packages && xrtValueCount(packages)) {
        size_t size=0;
        char* json=xrtJsonStringify(packages,false,&size);
        if(!json) {xrtFree(members);free(directory);return contextFail(error,XIDE_MODEL_MEMORY,"Cannot capture package references.");}
        spec.packageRevision=(xrtHash64(json,size)&INT64_MAX)|1;
        xrtFree(json);
    }
    /* Reuse the retained project snapshot; nativeLinkage is a compiler-level
     * project field, independent of IDE run environment and configuration UI. */
    const xvalue* linkage=project->source ? xrtValueObjectGet(project->source,(xstrview){"nativeLinkage",13}) : NULL;
    const char* names[]={"win_x64","win_x64","linux_x64","android_arm64"};
    const xvalue* target=project->source ? xrtValueObjectGet(project->source,xrtStrView("analysisTarget")) : NULL;
    if(target) {
        xstrview name={0};
        if(xrtValueGetString(target,&name)) for(int i=1;i<=3;i++)
            if(name.Size==strlen(names[i]) && !memcmp(name.Data,names[i],name.Size))spec.clangTarget=i;
        if(!spec.clangTarget) {
            xrtFree(members);free(directory);
            return contextFail(error,XIDE_MODEL_INVALID,"Invalid analysisTarget. Expected win_x64, linux_x64 or android_arm64.");
        }
        const xvalue* selected=xrtValueObjectGet(project->source,xrtStrView("clangNativeLinkage"));
        if(selected)linkage=selected;
    }
    if(linkage) {
        xstrview value={0};int valid=xrtValueGetString(linkage,&value);
        if(valid && value.Size==4 && !memcmp(value.Data,"auto",4)) spec.nativeSelection=XLS_NATIVE_AUTO_JIT;
        else if(valid && value.Size==6 && !memcmp(value.Data,"static",6)) spec.nativeSelection=XLS_NATIVE_STATIC;
        else if(valid && value.Size==7 && !memcmp(value.Data,"dynamic",7)) spec.nativeSelection=XLS_NATIVE_DYNAMIC;
        else {xrtFree(members);free(directory);return contextFail(error,XIDE_MODEL_INVALID,"Expected project nativeLinkage auto, static or dynamic.");}
    }
    spec.lists[XLS_CONTEXT_MEMBERS]=(xls_context_strings){members,project->files.count};
    spec.lists[XLS_CONTEXT_C_SOURCES]=strings(&project->cSources);
    spec.lists[XLS_CONTEXT_RESOURCES]=strings(&project->resources);
    if(chosen) {
        spec.lists[XLS_CONTEXT_INCLUDES]=strings(&chosen->includePaths);
        spec.lists[XLS_CONTEXT_LIBRARY_PATHS]=strings(&chosen->libraryPaths);
        spec.lists[XLS_CONTEXT_LINK_LIBRARIES]=strings(&chosen->linkLibraries);
        spec.lists[XLS_CONTEXT_C_SYSTEM_INCLUDES]=strings(&chosen->cAnalysis.systemIncludes);
        spec.lists[XLS_CONTEXT_C_FORCED_INCLUDES]=strings(&chosen->cAnalysis.forcedIncludes);
        spec.lists[XLS_CONTEXT_C_DEFINES]=strings(&chosen->cAnalysis.defines);
        spec.lists[XLS_CONTEXT_C_UNDEFINES]=strings(&chosen->cAnalysis.undefines);
    }
    const xvalue* targets=project->source ? xrtValueObjectGet(project->source,(xstrview){"targetOptions",13}) : NULL;
    if(spec.clangTarget && spec.nativeSelection==XLS_NATIVE_AUTO_JIT) spec.nativeSelection=XLS_NATIVE_AUTO_AOT;
    const xvalue* platform=targets ? xrtValueObjectGet(targets,xrtStrView(names[spec.clangTarget])) : NULL;
    if(spec.clangTarget==3) {
        const xvalue* api=xrtValueObjectGet(project->source,xrtStrView("analysisApiLevel"));
        const xvalue* activity=platform?xrtValueObjectGet(platform,xrtStrView("activity")):NULL;
        int64 n=24;bool enabled=false;
        if((api && (!xrtValueGetInt(api,&n) || n<21 || n>99)) || (activity && !xrtValueGetBool(activity,&enabled))) {
            xrtFree(members);free(directory);
            return contextFail(error,XIDE_MODEL_INVALID,"Invalid Android analysisApiLevel or activity.");
        }
        spec.apiLevel=(int)n;spec.activity=enabled;
    }
    const xvalue* layers[]={project->source,platform};
    const char* defines[1024];size_t count=0;
    for(size_t k=0;k<2;++k) {
        const xvalue* list=layers[k] ? xrtValueObjectGet(layers[k],(xstrview){"xlDefines",9}) : NULL;
        if(!list)continue;
        if(xrtValueType(list)!=XVALUE_ARRAY || xrtValueCount(list)>1024-count)goto badDefines;
        for(size_t j=0;j<xrtValueCount(list);++j) {
            xstrview value={0};
            if(!xrtValueGetString(xrtValueArrayGet(list,j),&value) || !value.Size || memchr(value.Data,0,value.Size))goto badDefines;
            defines[count++]=value.Data;
        }
    }
    spec.lists[XLS_CONTEXT_XL_DEFINES]=(xls_context_strings){defines,count};
    xls_context* result=create(&spec,error); xrtFree(members); free(directory); return result;
badDefines:
    xrtFree(members);free(directory);
    return contextFail(error,XIDE_MODEL_INVALID,"Invalid project xlDefines array.");
}
xls_context* xideAnalysisFileContext(const char* path,const char* base,
    const char* profile,const char* packagePath,xide_model_error* error)
{
    if(!path || !*path) return contextFail(error,XIDE_MODEL_INVALID,"A source path is required.");
    char* absolute=xidePathResolve(base,path); char* directory=absolute ? xidePathDirectory(absolute) : NULL;
    enum xls_context_kind kind=absolute && xidePathHasExtension(absolute,".xl") ? XLS_CONTEXT_XLANG : XLS_CONTEXT_C;
    if(!absolute || !directory || (kind==XLS_CONTEXT_C && !xidePathHasExtension(absolute,".c"))) {
        free(absolute); free(directory); return contextFail(error,XIDE_MODEL_INVALID,"Expected a standalone .xl or .c source.");
    }
    xls_context_spec spec={.kind=kind,.entry=absolute,.directory=directory,.analysisProfile=profile,
        .targetKind="exe",.packagePath=packagePath};
    const char* member=absolute;
    spec.lists[XLS_CONTEXT_MEMBERS]=(xls_context_strings){&member,1};
    xls_context* result=create(&spec,error); free(absolute); free(directory); return result;
}
