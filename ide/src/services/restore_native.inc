/* Retry only a missing, manifest-pinned native payload. Do not search PATH,
 * guess by filename, download files, or replace a modified installation. */
static void observeMissingLibrary(xide_task* task,const char* line)
{
    const char* marker="error: file '";
    const char* start=strstr(line,marker);
    if(!start || task->missingLibrary)return;
    start+=strlen(marker);
    const char* end=strstr(start,"' not found");
    if(!end || end-start<5 || end-start>32767 || _strnicmp(end-4,".dll",4))return;
    char* path=malloc((size_t)(end-start)+1);
    if(!path)return;
    memcpy(path,start,end-start);path[end-start]=0;
    task->missingLibrary=xidePathResolveLexical(task->directory,path);
    free(path);
}
static int packageRootAllowed(xide_task* task,const char* root,const char* sdk)
{
    if(!root || !sdk)return 0;
    if(xidePathEqual(root,sdk))return 1;
    char* paths=copy(task->packagePath);int found=0;
    for(char* part=paths;part && !found;){
        char* next=strchr(part,';');if(next)*next++=0;
        char* dir=*part ? xidePathResolveLexical(task->directory,part):NULL;
        if(dir && xidePathEqual(root,dir))found=1;
        free(dir);part=next;
    }
    free(paths);return found;
}
static int restoreNativeFile(xide_task* task)
{
    char* missing=task->missingLibrary;
    const char* name=xidePathFilename(missing);
    char* dir=xidePathDirectory(missing);
    char* pkg=dir ? xidePathDirectory(dir):NULL;
    char* root=pkg ? xidePathDirectory(pkg):NULL;
    char* bin=xidePathDirectory(task->compiler);
    char* sdk=bin ? xidePathResolveLexical(bin,"extlibs"):NULL;
    char* manifest=pkg ? xidePathResolveLexical(pkg,"xlang.package.json"):NULL;
    char* output=xidePathDirectory(task->output);
    char* cached=output ? xidePathResolveLexical(output,name):NULL;
    char* local=sdk && pkg ? xidePathResolveLexical(sdk,xidePathFilename(pkg)):NULL;
    char* native=local ? xidePathResolveLexical(local,"native"):NULL;
    char* installed=native ? xidePathResolveLexical(native,name):NULL;
    char* stage=dir ? xidePathResolveLexical(dir,xidePathFilename(task->artifact)):NULL;
    xvalue* document=NULL;
    int repaired=0;
    if(!manifest || !stage || !deliveryLeaf(name) || _stricmp(xidePathFilename(dir),"native") ||
       !packageRootAllowed(task,root,sdk) || xideIoExists(missing))goto done;
    size_t size=0;
    unsigned char* bytes=xideIoReadAllLimit(manifest,4*1024*1024,&size);
    if(bytes)document=xrtJsonParse((xstrview){(const char*)bytes,size});
    xrtFree(bytes);
    xvalue* meta=document ? xrtValueObjectGet(document,view("native")):NULL;
    const char* digest=deliveryText(meta,"sha256");
    if(strcmp(deliveryText(document,"format"),"xlang-package-1") || strlen(digest)!=64 ||
       strcmp(deliveryText(meta,"linkage"),"dynamic") ||
       strcmp(deliveryText(meta,"platform"),XIDE_RELEASE_TARGET) ||
       _stricmp(deliveryText(meta,"loadName"),name))goto done;
    const char* options[]={installed,cached};
    for(size_t i=0;i<2 && !repaired && !interrupted(task);++i){
        char hash[65];
        if(!options[i] || !xideIoExists(options[i]) || !deliveryDigest(task,options[i],hash) ||
           _stricmp(hash,digest) || !xideIoCopy(options[i],stage,0))continue;
        repaired=deliveryDigest(task,stage,hash) && !_stricmp(hash,digest) &&
                 xideIoMove(stage,missing,0);
        if(!repaired)taskRemoveFile(stage);
    }
done:
    xrtValueRelease(document);free(dir);free(pkg);free(root);free(bin);free(sdk);free(output);
    free(manifest);free(cached);free(local);free(native);free(installed);free(stage);
    return repaired;
}
