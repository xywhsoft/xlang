static int ppActive(PpState *p) { return !p->level || p->branches[p->level-1].active; }

static int ppTest(PpState *p,PpText expr)
{
    PpBuffer buf={0};int result=0;
    p->condition=1;
    if(ppExpand(p,expr,&buf,NULL,0)){
        PpText text={buf.s,buf.n};
        result=ppExpr(p,&text,1,1,0)!=0;
        if(text.n)ppFail(p,"unexpected token in #if condition");
    }
    p->condition=0;xrtFree(buf.s);
    return result;
}
static int ppDirective(PpState *p,PpText cmd,PpText t)
{
    if(ppIs(cmd,"if")||ppIs(cmd,"ifdef")||ppIs(cmd,"ifndef")){
        if(p->level==PP_CONDITIONS)return ppFail(p,"conditional nesting exceeds 128");
        int parent=ppActive(p),value=0;
        if(parent){
            if(ppIs(cmd,"if"))value=ppTest(p,t);
            else{
                PpText name=ppName(&t);
                if(!name.n || ppTrim(t).n)return ppFail(p,"expected one macro name");
                value=ppKnown(p,name)!=ppIs(cmd,"ifndef");
            }
        }
        p->branches[p->level++]=(PpBranch){parent,value,value,0,p->line};
    }else if(ppIs(cmd,"elseif")||ppIs(cmd,"elif")||ppIs(cmd,"else")||ppIs(cmd,"end")||ppIs(cmd,"endif")){
        if(!p->level)return ppFail(p,"unmatched #%.*s",(int)cmd.n,cmd.s);
        PpBranch *b=&p->branches[p->level-1];
        if(ppIs(cmd,"end")||ppIs(cmd,"endif")){
            if(t.n)return ppFail(p,"unexpected text after #end");
            --p->level;
        }else{
            if(b->otherwise)return ppFail(p,"branch after #else in group opened at line %d",b->line);
            b->otherwise=ppIs(cmd,"else");
            if(b->otherwise && t.n)return ppFail(p,"unexpected text after #else");
            b->active=b->parent && !b->taken && (b->otherwise || ppTest(p,t));
            b->taken|=b->active;
        }
    }else if(ppActive(p)){
        if(ppIs(cmd,"define")||ppIs(cmd,"undef"))return ppDefine(p,t,ppIs(cmd,"undef"));
        if(ppIs(cmd,"error"))return ppFail(p,"#error %.*s",(int)t.n,t.s);
        if(ppIs(cmd,"warning"))ppWarn(p,t);
        else return ppFail(p,"unknown directive #%.*s",(int)cmd.n,cmd.s);
    }
    return !p->failed;
}

static int ppMask(PpState *p,size_t a,size_t b)
{
    PpBuffer *out=&p->map->expanded;
    if(!ppPut(p,out,p->map->original+a,b-a))return 0;
    for(size_t i=out->n-(b-a);i<out->n;++i)if(!ppNl(out->s[i]))out->s[i]=' ';
    return 1;
}
static int ppChunk(PpState *p,size_t a,size_t b)
{
    if(a>=b)return 1;
    if(!ppActive(p))return ppMask(p,a,b);
    return ppExpand(p,(PpText){p->map->original+a,b-a},&p->map->expanded,NULL,1);
}
static size_t ppEol(const char *s,size_t n,size_t i)
{
    while(i<n && !ppNl(s[i]))++i;
    return i;
}
static size_t ppNextLine(const char *s,size_t n,size_t i)
{
    if(i==n)return i;
    return i+1+(s[i]=='\r' && i+1<n && s[i+1]=='\n');
}

/* Consume physical lines while retaining lexical boundaries in skipped
 * regions. Unselected punctuation never reaches Flex's delimiter counters. */
static int ppRead(PpState *p,const char *s,size_t n)
{
    size_t start=0,i=0;
    while(i<n && !p->failed){
        size_t first=i;
        while(i<n && ppSpace(s[i]))++i;
        if(i<n && s[i]=='#'){
            size_t end=ppEol(s,n,i);
            PpText t={s+i+1,end-i-1};ppSkip(&t);
            PpText cmd=ppName(&t);
            if(cmd.n){
                if(!ppChunk(p,start,first))break;
                p->line=ppLine(p->map,i);p->column=(int)(i-first+1);
                if(ppIs(cmd,"doc") && !ppTrim(t).n){
                    int closed=0;
                    size_t after=ppNextLine(s,n,end);
                    while(after<n){
                        end=ppEol(s,n,after);
                        PpText line=ppTrim((PpText){s+after,end-after});
                        after=ppNextLine(s,n,end);
                        if(ppIs(line,"#end")){closed=1;break;}
                    }
                    if(!closed)return ppFail(p,"unterminated #doc");
                    if(ppActive(p))ppPut(p,&p->map->expanded,s+first,after-first);
                    else ppMask(p,first,after);
                    start=i=after;continue;
                }
                /* Ignore the contents of directives in a skipped group.
                 * Its delimiters still have to balance. */
                int boundary=ppIs(cmd,"end") || ppIs(cmd,"endif") || ppIs(cmd,"else");
                int candidate=ppIs(cmd,"elseif") || ppIs(cmd,"elif");
                int scan=candidate ? (p->level && p->branches[p->level-1].parent &&
                    !p->branches[p->level-1].taken) : ppActive(p);
                if(!scan && !boundary)t.n=0;
                for(size_t j=0;j<t.n;){
                    int kind;size_t next=ppOpaque(p,t.s,t.n,j,&kind);
                    if(kind==1 && (t.s[j+1]=='/' || !ppTrim((PpText){t.s+next,t.n-next}).n)){
                        t.n=j;break;
                    }
                    if(kind==2 && t.s[j]=='#' && ppIs(cmd,"define") &&
                       (next<=j+2 || t.s[next-1]!='#' || !ppDigit(t.s[j+1])))
                        return ppFail(p,"macro stringification and token pasting are unsupported");
                    j=kind?next:j+1;
                }
                if(!ppDirective(p,cmd,ppTrim(t)))break;
                i=ppNextLine(s,n,end);
                ppMask(p,first,i);start=i;continue;
            }
        }
        while(i<n && !ppNl(s[i]) && !p->failed){
            if(s[i]=='/' || s[i]=='"' || s[i]=='\'' || s[i]==96 ||
               s[i]=='r' || s[i]=='b' || s[i]=='f'){
                p->line=ppLine(p->map,i);
                p->column=1;
            }
            int kind;size_t next=ppOpaque(p,s,n,i,&kind);
            if(p->failed){ break; }
            if(kind)i=next;
            else if(ppId(s[i])){do{++i;}while(i<n && ppId(s[i]));}
            else ++i;
        }
        i=ppNextLine(s,n,i);
    }
    if(p->failed || !ppChunk(p,start,n))return 0;
    if(p->level){
        p->line=p->branches[p->level-1].line;p->column=1;
        return ppFail(p,"missing #end for conditional opened here");
    }
    return 1;
}
static void ppMapFree(PpMap *map)
{
    if(map){xrtFree(map->expanded.s);xrtFree(map->edits);xrtFree(map->lines);xrtFree(map);}
}
static int ppDump(PpState *p,XL6_Output *out)
{
    for(size_t i=0;i<PP_BUCKETS;++i)for(PpMacro *m=p->table[i];m;m=m->next){
        xl6OutputPrintf(out,"#define %.*s",(int)m->name.n,m->name.s);
        if(m->count>=0){
            xl6OutputPutc('(',out);
            for(int a=0;a<m->count;++a)xl6OutputPrintf(out,"%s%.*s",a?",":"",(int)m->args[a].n,m->args[a].s);
            xl6OutputPutc(')',out);
        }
        xl6OutputPrintf(out," %.*s // %s:%d\n",(int)m->body.n,m->body.s,m->line?p->path:"<configuration>",m->line);
    }
    xl6OutputPuts("// __FILE__ and __LINE__ are evaluated at the invocation\n",out);
    return !xl6OutputHasFailed(out);
}
static PpMap *ppProcess(const char *s,const char *path,XL6_DiagList *diags,XL6_Output *dump)
{
    PpState p={0};
    const XL6_PpOptions *o=xl6PpCurrent();
    p.diags=diags;p.path=path?path:"<source>";p.line=1;p.budget=PP_LIMIT*2;
    size_t n=strlen(s);
    if(n>PP_LIMIT){ppFail(&p,"preprocessor input too large");return NULL;}
    PpMap *map=xrtMalloc(sizeof(*map));
    if(!map){ppFail(&p,"out of memory");return NULL;}
    memset(map,0,sizeof(*map));map->original=s;p.map=map;
    size_t lines=1;
    for(size_t i=0;i<n;++i)if(s[i]=='\n' || (s[i]=='\r' && s[i+1]!='\n'))++lines;
    if(lines>8388608 || !(map->lines=xrtMalloc(lines*sizeof(size_t)))){
        ppFail(&p,"preprocessor line budget exceeded");ppMapFree(map);return NULL;
    }
    map->lines[map->lineCount++]=0;
    for(size_t i=0;i<n;){
        if(ppNl(s[i])){i=ppNextLine(s,n,i);map->lines[map->lineCount++]=i;}
        else ++i;
    }
#ifdef _WIN32
    p.windows=1;
#endif
    if(o && o->preview)p.windows=o->preview==1;
    int android=o && o->preview==3;
#ifdef _WIN32
    int cross=o && o->preview && o->preview!=1;
#else
    int cross=o && o->preview && o->preview!=2;
#endif
    ppBuiltin(&p,cross || (o && o->clang)?"XL_BACKEND_CLANG":"XL_HAS_EMBEDDED_TCC","1");
    ppBuiltin(&p,android?"XL_OS_ANDROID":p.windows?"XL_OS_WINDOWS":"XL_OS_LINUX","1");
    ppBuiltin(&p,android?"XL_ARCH_ARM64":"XL_ARCH_X64","1");ppBuiltin(&p,"XL_PTR_BITS","64");
    char version[32];snprintf(version,sizeof(version),"0x%08x",(unsigned)XL_VERSION_CODE);
    ppBuiltin(&p,"XL_VERSION_CODE",version);
    for(XL6_PpDefine *d=o?o->defines:NULL;d && !p.failed;d=d->next)ppBuiltin(&p,d->name,d->value);
    if(!p.failed && ppRead(&p,s,n) && dump && !ppDump(&p,dump))ppFail(&p,"cannot dump macros");
    for(size_t i=0;i<PP_BUCKETS;++i)while(p.table[i])ppRemove(&p.table[i]);
    if(p.failed){ppMapFree(map);return NULL;}
    return map;
}
static void ppPosition(PpMap *map,size_t *pos,int *line,int *column,int end)
{
    size_t lo=0,hi=map->count;
    while(lo<hi){
        size_t mid=lo+(hi-lo)/2;
        if(map->edits[mid].begin<*pos || (!end && map->edits[mid].begin==*pos))lo=mid+1;
        else hi=mid;
    }
    if(lo){
        PpEdit e=map->edits[lo-1];
        if(*pos>=e.end)*pos=e.to+(*pos-e.end);
        else *pos=end?e.to:e.from;
    }
    /* A masked directive can replace one UTF-8 character by several spaces,
     * changing columns even before the first substitution. */
    *line=ppLine(map,*pos);
    /* A multi-token expansion repeatedly visits the same start and end.
     * Advance the two UTF-8 cursors independently, scanning each line once. */
    size_t j=map->lines[*line-1];
    *column=1;
    if(map->columnLine[end]==*line && map->columnOffset[end]<=*pos){
        j=map->columnOffset[end];
        *column=map->columnValue[end];
    }
    for(;j<*pos;++j)if(((unsigned char)map->original[j]&192)!=128)++*column;
    map->columnOffset[end]=*pos;
    map->columnLine[end]=*line;
    map->columnValue[end]=*column;
}
int xl6LexerOpenInput(XL6_Lexer *lexer,const char *source,const char *path,XL6_DiagList *diags)
{
    if(!source)return 0;
    if(!xl6PpNeeded(source) || (path && !strcmp(path,"<f-string>")))return xl6LexerOpen(lexer,source);
    PpMap *map=ppProcess(xl6SkipUtf8Bom(source),path,diags,NULL);
    if(!map)return 0;
    if(!xl6LexerOpen(lexer,map->expanded.s?map->expanded.s:"")){ppMapFree(map);return 0;}
    lexer->sourceMap=map;
    return 1;
}
