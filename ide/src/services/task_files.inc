/* Ordinary builds use one set of private control files, never an executable
 * cache directory. Only the output image and runtime files use the target
 * volume. Test-program requests retain their independent history policy. */
static char* taskControlRoot(void)
{
    wchar_t wide[MAX_PATH+1];
    DWORD len=GetTempPathW(MAX_PATH+1,wide);
    if(!len || len>MAX_PATH) return NULL;
    char utf8[4*MAX_PATH+1];
    return WideCharToMultiByte(CP_UTF8,0,wide,-1,utf8,sizeof(utf8),NULL,NULL) ? copy(utf8) : NULL;
}
static char* taskPrivatePath(const char* root,const char* id,const char* suffix)
{
    char leaf[130];
    snprintf(leaf,sizeof(leaf),".xl-%s-%s",id,suffix);
    return root ? xidePathResolveLexical(root,leaf) : NULL;
}
static void taskRemoveFile(const char* path)
{
    wchar_t* w=path && *path ? xidePathNativeWide(path) : NULL;
    if(w) DeleteFileW(w);
    free(w);
}
static int buildFiles(xide_task* task,const char* id)
{
    char* out=xidePathDirectory(task->output);
    char* privateRoot=taskControlRoot();
    if(!out || !privateRoot) { free(out);free(privateRoot);return 0; }
    task->snapshot=task->singleFile ? copy(task->entry) : taskPrivatePath(privateRoot,id,"request.xlp");
    task->receipt=taskPrivatePath(privateRoot,id,"inputs.json");
    task->artifact=taskPrivatePath(out,id,!strcmp(task->kind,"exe") ? "image.exe":"image.dll");
    task->buildLog=copy(""); task->runLog=copy("");
    free(privateRoot); free(out);
    return task->snapshot && task->receipt && task->artifact && task->buildLog && task->runLog;
}
static int prepareBuildDirectory(xide_task* task)
{
    char *out=xidePathDirectory(task->output);
    int okay=out && xideIoCreateDirectories(out) && xidePathIsDirectory(out);
    if(!okay) setFailure(task,"无法创建输出目录 %s",out ? out:"");
    free(out);
    return okay;
}
static int resolveTaskTarget(const xide_workspace* ws,const xide_project* p,
                             const xide_configuration* c,int file,char** output,char** cwd)
{
    const char* manifest=ws && ws->manifest ? ws->manifest : p->manifest;
    const char* folder=ws && ws->manifest ? ws->releaseDirectory : p->releaseDirectory;
    const char* name=file ? xidePathFilename(p->entry):p->name;
    char* base=xidePathDirectory(p->manifest);
    if(!base || !name) { free(base);return 0; }
    char* stem=copy(name);
    if(!stem) { free(base);return 0; }
    char* dot=strrchr(stem,'.');
    if(dot && (file || !_stricmp(dot,".xlp"))) *dot=0;
    char* previous=xidePathResolveLexical(base,!strcmp(p->kind,"exe") ?
                                          "build/development/app.exe":"build/development/app.dll");
    /* Old hand-authored configurations continue to work. The generated
     * development/app default needs no manifest migration. */
    char* standard=xideReleaseOutput(p->manifest,p->releaseDirectory,stem,p->kind);
    int legacy=!file && (!ws || !ws->manifest) && c->output && *c->output &&
               (!standard || !xidePathLexicalEqual(standard,c->output)) &&
               previous && !xidePathLexicalEqual(previous,c->output);
    if(!file && ws && ws->manifest && c->output && *c->output && previous &&
       !xidePathLexicalEqual(previous,c->output) && standard && !xidePathLexicalEqual(standard,c->output)){
        /* A workspace determines location, an explicit product name survives. */
        char* explicitName=copy(xidePathFilename(c->output));
        char* extension=explicitName ? strrchr(explicitName,'.'):NULL;
        if(extension && (!_stricmp(extension,".exe") || !_stricmp(extension,".dll"))){
            *extension=0;free(stem);stem=explicitName;
        }else free(explicitName);
    }
    *output=legacy ? copy(c->output) : xideReleaseOutput(manifest,folder,stem,p->kind);
    int custom=!file && c->workingDirectory && *c->workingDirectory &&
               !xidePathLexicalEqual(c->workingDirectory,base);
    *cwd=custom ? copy(c->workingDirectory) : (*output ? xidePathDirectory(*output) : NULL);
    free(standard);free(previous);free(stem);free(base);
    return *output && *cwd;
}
