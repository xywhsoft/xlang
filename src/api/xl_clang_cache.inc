/* Opt-in, trusted local cache for native C translation units. Use the exact
 * Clang-preprocessed input, not an approximation of the include graph. */
static int xlClangCachedObject(XLClangJob* j,const char* source,const char* obj)
{
    if (!j->cfg->cache) return xlClangRun(j,j->cfg->compiler,obj);
    if (j->count<4 || strcmp(j->args[j->count-4],"-c")) return 0;
    if (!j->cacheReady) {
        size_t n=0;
        unsigned char* exe=xrtFileReadAll(j->cfg->compiler,&n);
        j->cacheReady=exe && xrtSha256(exe,n,j->compilerHash) &&
            (xrtDirExists(j->cfg->cache) || xrtDirCreateAll(j->cfg->cache));
        xrtFree(exe);
        if (!j->cacheReady) {
            xlSetError2(j->ctx,"cannot initialize native cache",j->cfg->cache);
            return 0;
        }
    }
    int ok=0;
    char *input=xrtPathJoin(j->dir,"input.i"),*entry=NULL,*stage=NULL;
    unsigned char *bytes=NULL,*packed=NULL,digest[32];
    size_t n=0;
    size_t flags=j->count-4;
    if (!input) goto done;
    j->count=flags;
    if (!xlClangArg(j,"-E") || !xlClangArg(j,"-P") || !xlClangArg(j,source) ||
        !xlClangArg(j,"-o") || !xlClangArg(j,input) || !xlClangRun(j,j->cfg->compiler,input)) goto done;
    bytes=xrtFileReadAll(input,&n);
    if (!bytes) goto done;
    xsha256 key;
    xrtSha256Init(&key);
    xrtSha256Update(&key,"xl-clang-cache-1",16);
    xrtSha256Update(&key,j->compilerHash,32);
    for (size_t i=0;i<flags;i++) {
        const char* arg=j->args[i];
        /* Scratch roots change per build. Preprocessing already resolved their contents. */
        if (!strcmp(arg,j->dir) || !strcmp(arg,j->internal)) continue;
        xrtSha256Update(&key,arg,strlen(arg)+1);
    }
    xrtSha256Update(&key,bytes,n);
    xrtSha256Final(&key,digest);
    char name[65];
    for (int i=0;i<32;i++) snprintf(name+2*i,3,"%02x",digest[i]);
    entry=xrtPathJoin(j->cfg->cache,name);
    if (!entry) goto done;
    if (xrtFileExists(entry)) {
        packed=xrtFileReadAll(entry,&n);
        if (packed && n>32 && xrtSha256(packed+32,n-32,digest) && !memcmp(packed,digest,32)) {
            ok=xrtFileWriteAll(obj,(xbytesview){packed+32,n-32});
            if (ok) j->cacheHits++;
            goto done;
        }
        xrtFree(packed);packed=NULL;
    }
    j->count=flags;
    if (!xlClangArg(j,"-c") || !xlClangArg(j,input) || !xlClangArg(j,"-o") ||
        !xlClangArg(j,obj) || !xlClangRun(j,j->cfg->compiler,obj)) goto done;
    j->cacheMisses++;
    xrtFree(bytes);
    bytes=xrtFileReadAll(obj,&n);
    if (!bytes || n>SIZE_MAX-32 || !(packed=xrtMalloc(32+n))) goto done;
    xrtSha256(bytes,n,packed);
    memcpy(packed+32,bytes,n);
    char* dir=xrtDirTemp(j->cfg->cache,".write-",NULL);
    stage=dir?xrtPathJoin(dir,name):NULL;
    ok=stage && xrtFileWriteAll(stage,(xbytesview){packed,n+32}) && xrtFileMove(stage,entry,true);
    if (dir) { xrtDirRemoveAll(dir);xrtFree(dir); }
done:
    xrtFree(stage);xrtFree(packed);xrtFree(bytes);xrtFree(entry);xrtFree(input);
    return ok;
}
