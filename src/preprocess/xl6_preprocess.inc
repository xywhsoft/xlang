/* Included by xl6_lexer_api.c so the standalone, embedded and LSP frontends
 * use exactly the same preprocessing implementation. */
#include "src/preprocess/xl6_preprocess.h"
#include "src/lexer/xl6_literal_span.h"
#include "src/common/xl6_compiler_tls.h"
#include "include/xl_version.h"
#include <stdint.h>
#include <stdarg.h>

#if defined(_WIN32) && defined(__TINYC__)
static XL6_CompilerTls ppSlot;
const XL6_PpOptions *xl6PpCurrent(void) { return xl6CompilerTlsGet(&ppSlot); }
int xl6PpBind(const XL6_PpOptions *o) { return xl6CompilerTlsSet(&ppSlot,(void*)o); }
#else
static _Thread_local const XL6_PpOptions *ppOptions;
const XL6_PpOptions *xl6PpCurrent(void) { return ppOptions; }
int xl6PpBind(const XL6_PpOptions *o) { ppOptions=o; return 1; }
#endif

#define PP_DEPTH 64
#define PP_CONDITIONS 128
#define PP_ARGS 64
#define PP_BUCKETS 257
#define PP_LIMIT (64u * 1024u * 1024u)

typedef struct { const char *s; size_t n; } PpText;
typedef struct { char *s; size_t n,cap; } PpBuffer;
typedef struct PpMacro {
    PpText name,body,*args;
    int count,line,expanding;
    struct PpMacro *next;
} PpMacro;
typedef struct { int parent,active,taken,otherwise,line; } PpBranch;
typedef struct { size_t from,to,begin,end; int definition; } PpEdit;
typedef struct {
    const char *original;
    PpBuffer expanded;
    PpEdit *edits;
    size_t count,cap;
    size_t *lines,lineCount;
    size_t columnOffset[2];
    int columnLine[2],columnValue[2];
} PpMap;
typedef struct {
    const char *path;
    XL6_DiagList *diags;
    PpMap *map;
    PpMacro *table[PP_BUCKETS];
    PpBranch branches[PP_CONDITIONS];
    int level,line,column,failed,condition,depth,windows;
    size_t budget;
    PpMacro *chain[PP_DEPTH];
} PpState;

static int ppSpace(char c) { return c==' ' || c=='\t' || c=='\v' || c=='\f'; }
static int ppNl(char c) { return c=='\r'||c=='\n'; }
static int ppDigit(char c) { return c>='0' && c<='9'; }
static int ppId(char c) { return xl6LiteralIdentByte((unsigned char)c); }
static int ppHead(char c) { return ppId(c) && !ppDigit(c); }
static int ppEq(PpText a,PpText b) { return a.n==b.n && (!a.n || !memcmp(a.s,b.s,a.n)); }
static int ppIs(PpText a,const char *b) { return a.n==strlen(b) && !memcmp(a.s,b,a.n); }
static void ppSkip(PpText *t) { while(t->n && ppSpace(*t->s)){++t->s;--t->n;} }
static PpText ppTrim(PpText t) { ppSkip(&t);while(t.n && ppSpace(t.s[t.n-1]))--t.n;return t; }
static PpText ppName(PpText *t)
{
    PpText name={t->s,0};
    if(t->n && ppHead(t->s[0])) while(name.n<t->n && ppId(t->s[name.n]))++name.n;
    t->s+=name.n;t->n-=name.n;
    return name;
}
static int ppEat(PpText *t,char c)
{
    if(!t->n || t->s[0]!=c)return 0;
    ++t->s;--t->n;return 1;
}
static int ppReserved(PpText n)
{
    return (n.n>=6 && !memcmp(n.s,"XL_OS_",6)) || (n.n>=8 && !memcmp(n.s,"XL_ARCH_",8)) ||
           ppIs(n,"XL_BACKEND_CLANG") || ppIs(n,"XL_HAS_EMBEDDED_TCC") ||
           ppIs(n,"XL_PTR_BITS") || ppIs(n,"XL_VERSION_CODE") || ppIs(n,"__LINE__") ||
           ppIs(n,"__FILE__") || ppIs(n,"defined");
}
static int ppValidName(PpText n)
{
    XL6_Lexer lexer;
    if(!n.n || n.n>512 || ppReserved(n))return 0;
    char name[513];memcpy(name,n.s,n.n);name[n.n]=0;
    if(!xl6LexerOpen(&lexer,name))return 0;
    XL6_Token t=xl6LexerNext(&lexer);
    xl6LexerClose(&lexer);
    return t.kind==XL6_TK_IDENT && t.len==n.n;
}
int xl6PpSet(XL6_PpOptions *o,const char *name,const char *value)
{
    if(!o || !name || !ppValidName((PpText){name,strlen(name)}) ||
       (value && (strlen(value)>65536 || strpbrk(value,"\r\n")))) return 0;
    XL6_PpDefine **at=&o->defines;
    /* Bytewise order gives equivalent configurations identical digests. */
    while(*at && strcmp((*at)->name,name)<0)at=&(*at)->next;
    XL6_PpDefine *old=(*at && !strcmp((*at)->name,name))?*at:NULL,*item=NULL;
    if(!old && !value)return 1;
    if(value){
        item=xrtMalloc(sizeof(*item));
        if(!item)return 0;
        item->name=xrtStrDupN(name,strlen(name));item->value=xrtStrDupN(value,strlen(value));
        if(!item->name || !item->value){xrtFree(item->name);xrtFree(item->value);xrtFree(item);return 0;}
        item->next=old?old->next:*at;
    }
    *at=item?item:(old?old->next:NULL);
    if(old){xrtFree(old->name);xrtFree(old->value);xrtFree(old);}
    return 1;
}
void xl6PpClear(XL6_PpOptions *o)
{
    while(o->defines){
        XL6_PpDefine *d=o->defines;o->defines=d->next;
        xrtFree(d->name);xrtFree(d->value);xrtFree(d);
    }
}
int xl6PpNeeded(const char *s)
{
    const XL6_PpOptions *o=xl6PpCurrent();
    return (o && o->defines) || strchr(s,'#') || strstr(s,"XL_") || strstr(s,"__LINE__") || strstr(s,"__FILE__");
}
static int ppFail(PpState *p,const char *fmt,...)
{
    if(!p->failed){
        char msg[1024];va_list args;
        va_start(args,fmt);vsnprintf(msg,sizeof(msg),fmt,args);va_end(args);
        size_t n=strlen(msg);
        for(int i=p->depth-1;i>=0 && n<sizeof(msg)-50;--i){
            PpMacro *m=p->chain[i];
            if(m){snprintf(msg+n,sizeof(msg)-n," <- %.*s (line %d)",(int)m->name.n,m->name.s,m->line);n=strlen(msg);}
        }
#ifdef XL6_DIAG_PP
        if(p->diags)p->diags->ppFailed=1;
#endif
        xl6DiagAddFile(p->diags,p->path,p->line,p->column?p->column:1,msg);
    }
    p->failed=1;return 0;
}
static void ppWarn(PpState *p,PpText message)
{
    const XL6_PpOptions *o=xl6PpCurrent();
#ifdef XL6_DIAG_PP
    char *copy=xrtStrDupN(message.s,message.n);
    if(copy){xl6DiagWarn(p->diags,p->path,p->line,1,copy);xrtFree(copy);}
#endif
    if(!o || !o->quiet)xl6ConsolePrintf(XL6_CONSOLE_STDERR,"%s:%d:1: warning: %.*s\n",p->path,p->line,(int)message.n,message.s);
}
static int ppPut(PpState *p,PpBuffer *b,const char *s,size_t n)
{
    if(p->failed)return 0;
    if(n>PP_LIMIT-b->n || n>p->budget)return ppFail(p,"preprocessor expansion exceeds byte limit");
    p->budget-=n;
    if(b->n+n>=b->cap){
        size_t cap=(b->n+n)*2+64;
        char *data=xrtRealloc(b->s,cap);
        if(!data)return ppFail(p,"preprocessor out of memory");
        b->s=data;b->cap=cap;
    }
    if(n)memcpy(b->s+b->n,s,n);
    b->n+=n;b->s[b->n]=0;return 1;
}
static PpMacro **ppFind(PpState *p,PpText name)
{
    unsigned h=0;
    for(size_t i=0;i<name.n;++i)h=h*33+(unsigned char)name.s[i];
    PpMacro **slot=&p->table[h%PP_BUCKETS];
    while(*slot && !ppEq((*slot)->name,name))slot=&(*slot)->next;
    return slot;
}
static void ppRemove(PpMacro **slot)
{
    PpMacro *m=*slot;
    if(m){*slot=m->next;xrtFree(m->args);xrtFree(m);}
}
static int ppKnown(PpState *p,PpText name)
{
    if(ppIs(name,"__FILE__") || ppIs(name,"__LINE__"))return 1;
    if(*ppFind(p,name))return 1;
    if(ppReserved(name) && !ppIs(name,"XL_BACKEND_CLANG") && !ppIs(name,"XL_HAS_EMBEDDED_TCC") &&
       !ppIs(name,"XL_OS_WINDOWS") && !ppIs(name,"XL_OS_LINUX") &&
       !ppIs(name,"XL_OS_ANDROID") && !ppIs(name,"XL_ARCH_ARM64") && !ppIs(name,"XL_ARCH_X64"))
        ppFail(p,"unknown reserved macro '%.*s'",(int)name.n,name.s);
    return 0;
}

/* Skip a whole opaque token. The caller decides whether to process the
 * interpolation expressions in an active f-string. */
static size_t ppOpaque(PpState *p,const char *s,size_t n,size_t i,int *kind)
{
    XL6_LiteralFrame frame;size_t content;
    *kind=0;
    if(i+1<n && s[i]=='/' && s[i+1]=='/'){
        *kind=1;
        while(i<n && !ppNl(s[i]))++i;
        return i;
    }
    if(i+1<n && s[i]=='/' && s[i+1]=='*'){
        size_t level=1;i+=2;*kind=1;
        while(i<n && level){
            if(i+1<n && s[i]=='/' && s[i+1]=='*'){++level;i+=2;}
            else if(i+1<n && s[i]=='*' && s[i+1]=='/'){--level;i+=2;}
            else ++i;
        }
        if(level)ppFail(p,"unterminated block comment");
        return i;
    }
    if(s[i]=='#'){
        *kind=2;++i;
        while(i<n && !ppNl(s[i]) && s[i]!='#')++i;
        return i<n && s[i]=='#'?i+1:i;
    }
    if(xl6LiteralOpening(s,n,i,&frame,&content)){
        XL6_LiteralSpan span=xl6ScanLiteralSpan(s,n,i,0);
        if(span.error){ppFail(p,"%s",span.error);return n;}
        *kind=frame.interpolated?3:2;
        return span.end;
    }
    return i;
}
static int ppBalanced(PpState *p,PpText value)
{
    char stack[128];
    size_t depth=0;
    for(size_t i=0;i<value.n && !p->failed;){
        int kind;
        size_t next=ppOpaque(p,value.s,value.n,i,&kind);
        if(kind){i=next;continue;}
        char c=value.s[i++];
        if(c=='(' || c=='[' || c=='{'){
            if(depth==sizeof(stack))return ppFail(p,"macro delimiter nesting limit");
            stack[depth++]=c=='('?')':c=='['?']':'}';
        }else if(c==')' || c==']' || c=='}'){
            if(!depth || stack[--depth]!=c)return ppFail(p,"unbalanced delimiter in macro definition");
        }
    }
    if(depth)return ppFail(p,"unbalanced delimiter in macro definition");
    return !p->failed;
}
static int ppInstall(PpState *p,PpText name,PpText body,int count,PpText *args,int line)
{
    if(!ppBalanced(p,body))return 0;
    PpMacro **at=ppFind(p,name);
    if(*at){
        PpMacro *old=*at;
        int same=old->count==count && ppEq(old->body,body);
        for(int i=0;same && i<count;++i)same=ppEq(old->args[i],args[i]);
        if(!same)return ppFail(p,"conflicting definition of '%.*s' (previous line %d)",(int)name.n,name.s,old->line);
        return 1;
    }
    PpMacro *m=xrtMalloc(sizeof(*m));
    if(!m)return ppFail(p,"out of memory");
    *m=(PpMacro){name,body,NULL,count,line,0,NULL};
    if(count>0){
        m->args=xrtMalloc(sizeof(*args)*count);
        if(!m->args){xrtFree(m);return ppFail(p,"out of memory");}
        memcpy(m->args,args,sizeof(*args)*count);
    }
    *at=m;return 1;
}
static int ppBuiltin(PpState *p,const char *name,const char *value)
{
    return ppInstall(p,(PpText){name,strlen(name)},(PpText){value,strlen(value)},-1,NULL,0);
}
static int ppDefine(PpState *p,PpText text,int undef)
{
    PpText name=ppName(&text),args[PP_ARGS];
    int count=-1;
    if(!ppValidName(name))return ppFail(p,"expected a non-reserved identifier for macro name");
    if(undef){
        if(ppTrim(text).n)return ppFail(p,"unexpected text after #undef");
        ppRemove(ppFind(p,name));return 1;
    }
    if(ppEat(&text,'(')){
        count=0;ppSkip(&text);
        if(!ppEat(&text,')'))for(;;){
            ppSkip(&text);
            PpText a=ppName(&text);
            if(!ppValidName(a) || count==PP_ARGS)return ppFail(p,"invalid macro parameter list");
            for(int j=0;j<count;++j)if(ppEq(a,args[j]))return ppFail(p,"duplicate macro parameter");
            args[count++]=a;
            ppSkip(&text);
            if(ppEat(&text,')'))break;
            if(!ppEat(&text,','))return ppFail(p,"expected ',' or ')' in macro parameter list");
        }
    }
    text=ppTrim(text);
    if(text.n && text.s[text.n-1]=='\\')return ppFail(p,"multiline macros are unsupported");
    return ppInstall(p,name,text,count,args,p->line);
}

#include "xl6_pp_expression.inc"
#include "xl6_pp_expand.inc"
#include "xl6_pp_input.inc"
