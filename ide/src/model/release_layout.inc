/* Shared by the project editor, templates and the task queue. The caller
 * selects the owning manifest, independently from the source being edited. */
#include "model/release_layout.h"
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#endif

static int releaseLeaf(const char* s)
{
    if(!s || !*s || *s=='.' || *s==' ' || strpbrk(s,"<>:\"/\\|?*")) return 0;
    size_t n=strlen(s);
    if(n>=246 || s[n-1]=='.' || s[n-1]==' ') return 0;
    for(const unsigned char* p=(const unsigned char*)s;*p;++p) if(*p<32) return 0;
    size_t stem=strcspn(s,".");
    while(stem && s[stem-1]==' ') --stem;
    if(stem==3 && (!_strnicmp(s,"con",3)||!_strnicmp(s,"prn",3)||!_strnicmp(s,"aux",3)||!_strnicmp(s,"nul",3))) return 0;
    if(stem==4 && (!_strnicmp(s,"com",3)||!_strnicmp(s,"lpt",3)) && s[3]>='0' && s[3]<='9') return 0;
    return 1;
}
int xideReleaseDirectoryValid(const char* name)
{
    return releaseLeaf(name) && _stricmp(name,"logs");
}
static int decodeReleaseDirectory(const xvalue* ide,char* out,xide_model_error* e)
{
    const xvalue* value=get(ide,"releaseDirectory");
    if(!value) return 1;
    xstrview s;
    if(!xrtValueGetString(value,&s) || s.Size>=256 || strlen(s.Data)!=s.Size || !xideReleaseDirectoryValid(s.Data))
        return fail(e,XIDE_MODEL_INVALID,"发布目录必须是单个有效目录名，例如 release 或 dist。");
    memcpy(out,s.Data,s.Size+1);
    return 1;
}
char* xideReleaseOutput(const char* manifest,const char* directory,const char* name,const char* kind)
{
    if(!directory || !*directory) directory=XIDE_RELEASE_DEFAULT;
    if(!manifest || !kind || !xideReleaseDirectoryValid(directory) || !releaseLeaf(name)) return NULL;
    char relative[560];
    snprintf(relative,sizeof(relative),"%s/" XIDE_RELEASE_TARGET "/%s.%s",directory,name,!strcmp(kind,"exe")?"exe":"dll");
    char* base=xidePathDirectory(manifest);
    char* result=base ? xidePathResolveLexical(base,relative):NULL;
    free(base);
    return result;
}
static int followsReleaseDirectory(const xide_project* project,const xide_configuration* config)
{
    if(!config)return 0;
    if(!config->output || !*config->output)return 1;
    char* previous=xideReleaseOutput(project->manifest,project->releaseDirectory,project->name,project->kind);
    int standard=previous && xidePathLexicalEqual(previous,config->output);
    free(previous);return standard;
}
int xideReleaseSettings(xide_project* project,xide_workspace* workspace,const char* projectFolder,
                        const char* workspaceFolder,xide_model_error* e)
{
    if((project && !xideReleaseDirectoryValid(projectFolder)) ||
       (workspace && !xideReleaseDirectoryValid(workspaceFolder)))
        return fail(e,XIDE_MODEL_INVALID,"发布目录必须是单个有效目录名，例如 release 或 dist。");
    if(project && strcmp(*project->releaseDirectory ? project->releaseDirectory:XIDE_RELEASE_DEFAULT,projectFolder)) {
        xide_configuration* config=xideProjectFindConfiguration(project,"development");
        if(followsReleaseDirectory(project,config)) {
            char* output=xideReleaseOutput(project->manifest,projectFolder,project->name,project->kind);
            if(!output)return fail(e,XIDE_MODEL_INVALID,"工程名称不能用作输出文件名。");
            free(config->output);config->output=output;
        }
        strcpy(project->releaseDirectory,projectFolder);
        project->dirty=1;
    }
    if(workspace && strcmp(*workspace->releaseDirectory ? workspace->releaseDirectory:XIDE_RELEASE_DEFAULT,workspaceFolder)) {
        strcpy(workspace->releaseDirectory,workspaceFolder);
        workspace->dirty=1;
    }
    return 1;
}
