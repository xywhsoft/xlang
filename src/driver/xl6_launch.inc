/* One project layout and argument policy for debug and profile launches.
 * program/config/prefix are borrowed. The caller owns args, selected and
 * the temporary image (when present). */
typedef struct {
    const char *program,*prefix;
    xvalue *config,*args,*selected;
    int jit;
    char* exe;
} XlLaunch;
static char* xlLaunchResolve(const char* base,const char* path)
{
    if (!base || xrtPathIsRooted(path)) return xrtPathAbs(path);
    char* joined=xrtPathJoin(base,path);
    char* result=joined?xrtPathAbs(joined):NULL;
    xrtFree(joined);
    return result;
}
/* Reserve a unique image beside the product for loader lookups and
 * path.appDir(). Never give the caller the product's own path. */
static int xlLaunchOutput(XlLaunch* s,const char* base,xvalue* selected)
{
    const char* directory=xdText(s->config,"outputDirectory");
    const char* output=xdText(selected,"output");
    if (!*directory && !*output) return 1;
    char* dir=NULL;
    if (*directory) dir=xlLaunchResolve(base,directory);
    else {
        char* product=xlLaunchResolve(base,output);
        if (product) dir=xrtPathParent(product);
        xrtFree(product);
    }
    int ok=dir && xrtDirCreateAll(dir);
    if (ok && !s->jit) {
        xfile file=xrtFileTemp(dir,s->prefix,".exe",&s->exe);
        ok=file && xrtClose(file);
    }
    xrtFree(dir);
    return ok;
}

enum { XL_LAUNCH_ARG_LIMIT=256 };
/* The IDE selects a configuration per session. Standalone clients use the
 * project's active configuration, falling back to the first declared one. */
static int xlLaunchProject(XlLaunch* s)
{
    size_t n=0;
    bytes raw=xrtFileReadAllLimit(s->program,8*1024*1024,&n);
    if (!raw) return 0;
    size_t bom=n>=3 && !memcmp(raw,"\xef\xbb\xbf",3)?3:0;
    xvalue* root=xrtJsonParse((xstrview){(const char*)raw+bom,n-bom});
    xrtFree(raw);
    char* base=xrtPathParent(s->program);
    xvalue* ide=xdGet(root,"ide");
    xvalue* configs=xdGet(ide,"configurations");
    const char* id=xdText(s->config,"configurationId");
    if (!*id) id=xdText(ide,"activeConfiguration");
    xvalue* selected=NULL;
    int ok=0;
    if (!base || !root || (configs && xrtValueType(configs)!=XVALUE_ARRAY)) goto done;
    if (configs && xrtValueCount(configs)) {
        for (size_t i=0;i<xrtValueCount(configs);++i) {
            xvalue* item=xdAt(configs,i);
            if (!*id || !strcmp(xdText(item,"id"),id)) { selected=item; break; }
        }
        if (!selected || xrtValueType(selected)!=XVALUE_OBJECT) goto done;
    } else if (*id && (configs || strcmp(id,"development"))) goto done;

    /* Keep client buildArgs restricted to -D/-U. Resolve project search
     * paths against the manifest even when the target has a custom cwd. */
    const char* keys[]={"includePaths","libraryPaths","linkLibraries"};
    const char* options[]={"--inc-path","--lib-path","--link"};
    s->args=xrtValueArray();
    if (!s->args) goto done;
    for (size_t i=0;i<sizeof(keys)/sizeof(keys[0]);++i) {
        xvalue* list=xdGet(selected,keys[i]);
        if (!list) continue;
        if (xrtValueType(list)!=XVALUE_ARRAY) goto done;
        if (xrtValueCount(list)>(XL_LAUNCH_ARG_LIMIT-xrtValueCount(s->args))/2) {
            goto done;
        }
        for (size_t j=0;j<xrtValueCount(list);++j) {
            const char* value=xdString(xdAt(list,j));
            if (!*value || (i==2 && *value=='-')) goto done;
            char* path=i==2?NULL:xlLaunchResolve(base,value);
            if (i!=2 && !path) goto done;
            int added=xrtValueArrayAppendNew(s->args,xrtValueString(xdView(options[i]))) &&
                xrtValueArrayAppendNew(s->args,xrtValueString(xdView(path?path:value)));
            xrtFree(path);
            if (!added) goto done;
        }
    }

    if (selected) s->selected=xrtValueRetain(selected);
    ok=xlLaunchOutput(s,base,selected);
done:
    xrtFree(base);
    xrtValueRelease(root);
    return ok;
}
