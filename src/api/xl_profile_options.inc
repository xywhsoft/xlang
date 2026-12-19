/* The configuration and all strings are owned by one compiler context.
 * Never enable instrumentation from process-global environment variables. */
static xvalue* xlProfileGet(const xvalue* o,const char* key)
{
    return xrtValueObjectGet(o,xrtStrView(key));
}

static const char* xlProfileString(xvalue* v)
{
    xstrview s={0};
    return v && xrtValueGetString(v,&s) && s.Data && s.Size==strlen(s.Data) ? s.Data : NULL;
}

static int xlProfileNumber(xvalue* o,const char* key,int fallback,int min,int max,int* dest)
{
    xvalue* v=xlProfileGet(o,key);
    int64 n=fallback;
    if (v && (!xrtValueGetInt(v,&n) || n<min || n>max)) return 0;
    *dest=(int)n;
    return 1;
}

static int xlProfileList(xvalue* o,const char* key,const char** dest,size_t* count)
{
    xvalue* a=xlProfileGet(o,key);
    if (!a) return 1;
    if (xrtValueType(a)!=XVALUE_ARRAY || xrtValueCount(a)>256) return 0;
    *count=xrtValueCount(a);
    if (!*count && !strcmp(key,"include")) return 0;
    for (size_t i=0;i<*count;++i) {
        const char* p=xlProfileString(xrtValueArrayGet(a,i));
        if (!p || !*p || strlen(p)>2048) return 0;
        const char* colon=strchr(p,':');
        if (colon && (!colon[1] || (strncmp(p,"symbol:",7) && strncmp(p,"file:",5) &&
            strncmp(p,"module:",7) && strncmp(p,"native:",7) && strncmp(p,"site:",5)))) return 0;
        dest[i]=p;
    }
    return 1;
}

static int xlProfileConfigure(XLC_Context* ctx,const char* json)
{
    XL6_ProfileConfig* c=NULL;
    xvalue* settings=NULL;
    if (json) {
        if (ctx->debugMode || strlen(json)>1024*1024) goto invalid;
        settings=xrtJsonParse(xrtStrView(json));
        if (!settings || xrtValueType(settings)!=XVALUE_OBJECT) goto invalid;
        for (size_t i=0;i<xrtValueCount(settings);++i) {
            static const char* keys[]={"out","root","frame","configuration","method","scope","start",
                "version","name","durationMs","delayMs","intervalMs","maxEvents","preview","include","exclude",
                "configurationId","outputDirectory","followTasks","ranges"};
            xstrview key={0};
            xrtValueObjectAt(settings,i,&key);
            size_t j=0;
            for (;j<sizeof(keys)/sizeof(keys[0]);++j)
                if (key.Size==strlen(keys[j]) && !memcmp(key.Data,keys[j],key.Size)) break;
            if (j==sizeof(keys)/sizeof(keys[0])) goto invalid;
        }
        c=xrtMalloc(sizeof(*c));
        if (!c) goto invalid;
        memset(c,0,sizeof(*c));
        c->output=xlProfileString(xlProfileGet(settings,"out"));
        c->root=xlProfileString(xlProfileGet(settings,"root"));
        c->frame=xlProfileString(xlProfileGet(settings,"frame"));
        c->configuration=xlProfileString(xlProfileGet(settings,"configuration"));
        if (!c->output || !*c->output || !xrtPathIsRooted(c->output)) goto invalid;
        const char* method=xlProfileString(xlProfileGet(settings,"method"));
        const char* scope=xlProfileString(xlProfileGet(settings,"scope"));
        const char* start=xlProfileString(xlProfileGet(settings,"start"));
        if (method && !strcmp(method,"trace")) c->method=1;
        else if (method && !strcmp(method,"sample")) c->method=2;
        else if ((method && strcmp(method,"timing")) || (!method && xlProfileGet(settings,"method"))) goto invalid;
        if (scope && !strcmp(scope,"subtree")) c->subtree=1;
        else if ((scope && strcmp(scope,"selected")) || (!scope && xlProfileGet(settings,"scope"))) goto invalid;
        if (start && !strcmp(start,"manual")) c->manual=1;
        else if ((start && strcmp(start,"auto")) || (!start && xlProfileGet(settings,"start"))) goto invalid;
        xvalue* ranges=xlProfileGet(settings,"ranges");
        if (ranges) {
            if (c->method!=1 || xrtValueType(ranges)!=XVALUE_ARRAY || xrtValueCount(ranges)>64) goto invalid;
            c->rangeCount=xrtValueCount(ranges);
            for (size_t i=0;i<c->rangeCount;++i) {
                const char* pair=xlProfileString(xrtValueArrayGet(ranges,i));
                const char* eq=pair?strchr(pair,'='):NULL;
                if (!eq || eq==pair || !eq[1] || eq-pair>=128 || strlen(pair)>2048) goto invalid;
                c->ranges[i]=pair;
            }
        }
        int version;
        if (!xlProfileNumber(settings,"version",1,1,1,&version) ||
            !xlProfileNumber(settings,"durationMs",0,0,86400000,&c->durationMs) ||
            !xlProfileNumber(settings,"delayMs",0,0,86400000,&c->delayMs) ||
            !xlProfileNumber(settings,"intervalMs",5,1,1000,&c->intervalMs) ||
            !xlProfileNumber(settings,"maxEvents",250000,1,5000000,&c->maxEvents) ||
            !xlProfileNumber(settings,"followTasks",0,0,1,&c->followTasks) ||
            !xlProfileNumber(settings,"preview",0,0,1,&c->preview) ||
            !xlProfileList(settings,"include",c->include,&c->includeCount) ||
            !xlProfileList(settings,"exclude",c->exclude,&c->excludeCount) ||
            (c->followTasks && !c->subtree) ||
            (xlProfileGet(settings,"frame") && (!c->frame || !*c->frame || c->method!=1))) goto invalid;
    }
    xlcClearUnitUnlocked(ctx);
    xrtFree(ctx->profile);
    xrtValueRelease(ctx->profileSettings);
    ctx->profile=c;
    ctx->profileSettings=settings;
    return 1;
invalid:
    xrtValueRelease(settings);
    xrtFree(c);
    xlSetError(ctx->runtime,"Invalid profile settings: specify an absolute out path, valid selectors, method and limits; disable debugging.");
    return 0;
}

static void xlProfileOptions(XLC_Context* ctx,XL6_IrCgenOptions* options)
{
    if (!ctx->profile) return;
    options->profile=ctx->profile;
    options->debugSourcePath=ctx->sourceText?ctx->virtualPath:ctx->sourcePath;
    options->debugReport=ctx->buildInputs?&ctx->buildInputs->sources:&ctx->debugSources;
}
