/* Expression evaluation stays on the adapter side, over immutable values.
 * No symbol resolver, method calls, getters or arbitrary target addresses. */
#include <ctype.h>
#include <math.h>
typedef struct {
    int kind;
    int64_t integer;
    double real;
    const char* text;
    xvalue* node;
} XldValue;
typedef struct {
    const char* at;
    xvalue* frame;
    const char* error;
    unsigned depth,skip;
    char strings[4096];
    size_t used;
} XldParser;

static xvalue* xldLookup(xvalue* values,const char* name,int scope)
{
    xvalue* match=NULL;
    for (size_t i=0;values && i<xrtValueCount(values);++i) {
        xvalue* v=xdAt(values,i);
        if (strcmp(xdText(v,"name"),name)) continue;
        int which=(int)xdInt(v,"scope");
        if (scope>=0 && which!=scope) continue;
        if (!match || which<=xdInt(match,"scope")) match=v;
    }
    return match;
}
static int xldTruth(XldValue v)
{
    if (v.kind==5) return v.text && *v.text;
    if (v.kind==6) return v.text && strcmp(v.text,"null");
    return v.kind==4?v.real!=0:v.integer!=0;
}
static double xldFloat(XldValue v) { return v.kind==4?v.real:(double)v.integer; }
static XldValue xldIntValue(int64_t n) { return (XldValue){.kind=2,.integer=n}; }
static XldValue xldBoolean(int v) { return (XldValue){.kind=1,.integer=v!=0}; }
static XldValue xldInvalid(XldParser* p,const char* error)
{
    if (!p->error) p->error=error;
    return xldIntValue(0);
}
static void xldSpace(XldParser* p)
{
    while (isspace((unsigned char)*p->at)) ++p->at;
}
static int xldToken(XldParser* p,const char* token)
{
    xldSpace(p);
    if (strncmp(p->at,token,strlen(token))) return 0;
    p->at+=strlen(token);
    return 1;
}
static XldValue xldNodeValue(XldParser* p,xvalue* node)
{
    if (p->skip) return xldIntValue(0);
    if (!node) return xldInvalid(p,"Unknown name, member or index.");
    if (xdBool(node,"uninitialized",0)) return xldInvalid(p,"Variable is not initialized.");
    const char* text=xdText(node,"value");
    XldValue v={.kind=(int)xdInt(node,"kind"),.node=node,.text=text};
    if (v.kind==1) v.integer=!strcmp(text,"true");
    else if (v.kind==2 || v.kind==3) {
        errno=0; v.integer=strtoll(text,NULL,10);
        if (errno==ERANGE) return xldInvalid(p,"Outside signed 64-bit evaluation range.");
    } else if (v.kind==4) v.real=strtod(text,NULL);
    else if (!v.kind) return xldInvalid(p,"Value is unavailable.");
    return v;
}
static XldValue xldExpression(XldParser*,int);
static int xldIdentifier(XldParser* p,char* name,size_t size)
{
    xldSpace(p);
    const char* start=p->at;
    for (;;) {
        unsigned char c=(unsigned char)*p->at;
        if (c!='_' && c<128 && !isalnum(c)) break;
        ++p->at;
    }
    size_t n=(size_t)(p->at-start);
    if (!n || n>=size) return 0;
    memcpy(name,start,n); name[n]=0;
    return 1;
}
static XldValue xldPrimary(XldParser* p)
{
    char name[512];
    if (xldToken(p,"(")) {
        XldValue v=xldExpression(p,1);
        if (!xldToken(p,")")) return xldInvalid(p,"Expected ')'.");
        return v;
    }
    if (*p->at=='!' || *p->at=='-' || *p->at=='+') {
        char op=*p->at++;
        XldValue v=xldExpression(p,7);
        if (op=='!') return xldBoolean(!xldTruth(v));
        if (v.kind>4) return xldInvalid(p,"Expected a number.");
        if (op=='-' && v.integer==INT64_MIN) return xldInvalid(p,"Integer overflow.");
        if (op=='-') { v.integer=-v.integer; v.real=-v.real; }
        v.node=NULL;
        return v;
    }
    if (*p->at=='"') {
        const char* start=p->at++;
        while (*p->at && *p->at!='"') {
            if (*p->at=='\\' && p->at[1]) ++p->at;
            ++p->at;
        }
        if (*p->at!='"') return xldInvalid(p,"Unterminated string.");
        ++p->at;
        xvalue* str=xrtJsonParse((xstrview){start,(size_t)(p->at-start)});
        const char* text=xdString(str);
        size_t n=strlen(text)+1;
        if (!str || n>sizeof(p->strings)-p->used) {
            xrtValueRelease(str); return xldInvalid(p,"Invalid string.");
        }
        char* copy=p->strings+p->used;
        memcpy(copy,text,n); p->used+=n;
        xrtValueRelease(str);
        return (XldValue){.kind=5,.text=copy};
    }
    if (isdigit((unsigned char)*p->at)) {
        char* end;
        errno=0;
        int64_t value=strtoll(p->at,&end,10);
        if (*end=='.' || *end=='e' || *end=='E') {
            double real=strtod(p->at,&end);
            if (!isfinite(real)) return xldInvalid(p,"Invalid floating point literal.");
            p->at=end;
            return (XldValue){.kind=4,.real=real};
        }
        if (errno==ERANGE) return xldInvalid(p,"Integer overflow.");
        p->at=end;
        return xldIntValue(value);
    }
    if (!xldIdentifier(p,name,sizeof(name))) return xldInvalid(p,"Expected a name or literal.");
    if (!strcmp(name,"true") || !strcmp(name,"false")) return xldBoolean(!strcmp(name,"true"));
    if (!strcmp(name,"null")) return (XldValue){.kind=6,.text="null"};
    xvalue* node=xldLookup(xdGet(p->frame,"values"),name,-1);
    for (;;) {
        if (xldToken(p,".")) {
            if (!xldIdentifier(p,name,sizeof(name))) return xldInvalid(p,"Expected a field name.");
        } else if (xldToken(p,"[")) {
            XldValue idx=xldExpression(p,1);
            if (!xldToken(p,"]")) return xldInvalid(p,"Expected ']'.");
            if (idx.kind==5) snprintf(name,sizeof(name),"%s",idx.text);
            else if (idx.kind==2 || idx.kind==3) snprintf(name,sizeof(name),"[%lld]",(long long)idx.integer);
            else return xldInvalid(p,"Expected an integer index or string key.");
        } else break;
        node=xldLookup(xdGet(node,"children"),name,-1);
    }
    return xldNodeValue(p,node);
}
static XldValue xldBinary(XldParser* p,const char* op,XldValue a,XldValue b)
{
    if (p->skip) return xldIntValue(0);
    if (!strcmp(op,"&&")) return xldBoolean(xldTruth(a)&&xldTruth(b));
    if (!strcmp(op,"||")) return xldBoolean(xldTruth(a)||xldTruth(b));
    int floating=a.kind==4 || b.kind==4;
    int64_t x=a.integer,y=b.integer,z=0;
    double f=xldFloat(a),g=xldFloat(b);
    int cmp=floating?(f>g)-(f<g):(x>y)-(x<y);
    if (a.kind>=5 || b.kind>=5) {
        if (a.kind!=b.kind) return xldInvalid(p,"Incompatible operands.");
        if (a.kind==6 && xldTruth(a) && xldTruth(b))
            return xldInvalid(p,"Object comparison is unavailable.");
        cmp=strcmp(a.text,b.text);
    }
    if (!strcmp(op,"==")) return xldBoolean(cmp==0);
    if (!strcmp(op,"!=")) return xldBoolean(cmp!=0);
    if (!strcmp(op,">=")) return xldBoolean(cmp>=0);
    if (!strcmp(op,"<=")) return xldBoolean(cmp<=0);
    if (*op=='<') return xldBoolean(cmp<0);
    if (*op=='>') return xldBoolean(cmp>0);
    if (a.kind>4 || b.kind>4) return xldInvalid(p,"Expected numeric operands.");
    if ((*op=='/' || *op=='%') && !xldTruth(b)) return xldInvalid(p,"Division by zero.");
    if (floating) {
        if (*op=='%') return xldInvalid(p,"Remainder requires integers.");
        double r=*op=='+'?f+g:*op=='-'?f-g:*op=='*'?f*g:f/g;
        if (!isfinite(r)) return xldInvalid(p,"Floating point overflow.");
        return (XldValue){.kind=4,.real=r};
    }
    if ((*op=='+' && __builtin_add_overflow(x,y,&z)) ||
        (*op=='-' && __builtin_sub_overflow(x,y,&z)) ||
        (*op=='*' && __builtin_mul_overflow(x,y,&z)) ||
        ((*op=='/' || *op=='%') && x==INT64_MIN && y==-1))
        return xldInvalid(p,"Integer overflow.");
    if (*op=='/') z=x/y;
    if (*op=='%') z=x%y;
    return xldIntValue(z);
}
static XldValue xldExpression(XldParser* p,int min)
{
    static const struct { const char* op; int level; } ops[]={
        {"||",1},{"&&",2},{"==",3},{"!=",3},{"<=",4},{">=",4},{"<",4},{">",4},
        {"+",5},{"-",5},{"*",6},{"/",6},{"%",6},{NULL,0}};
    if (++p->depth>32) return xldInvalid(p,"Expression nesting exceeds 32.");
    XldValue a=xldPrimary(p);
    while (!p->error) {
        int i=0;
        while (ops[i].op && (ops[i].level<min || !xldToken(p,ops[i].op))) ++i;
        if (!ops[i].op) break;
        int skip=(ops[i].level==1 && xldTruth(a)) || (ops[i].level==2 && !xldTruth(a));
        p->skip+=skip;
        XldValue b=xldExpression(p,ops[i].level+1);
        p->skip-=skip;
        if (!p->error) a=xldBinary(p,ops[i].op,a,b);
    }
    --p->depth;
    return a;
}
static const char* xldEvaluate(xvalue* frame,const char* expression,char* display,size_t size,
                               const char** type,xvalue** node,int* truth)
{
    if (!frame) return "Unknown or expired frame.";
    if (!*expression || strlen(expression)>4095) return "Expected an expression of 1 to 4095 bytes.";
    XldParser parser={.at=expression,.frame=frame};
    XldValue value=xldExpression(&parser,1);
    if (parser.error) return parser.error;
    xldSpace(&parser);
    if (*parser.at) return "Unexpected token. Function calls and assignments are disabled.";
    if (node) *node=value.node;
    if (truth) *truth=xldTruth(value);
    if (type) *type=value.node?xdText(value.node,"type"):
        value.kind==1?"bool":value.kind==4?"float":value.kind==5?"string":value.kind==6?"null":"int";
    if (value.kind==1) snprintf(display,size,"%s",value.integer?"true":"false");
    else if (value.kind==4) snprintf(display,size,"%.17g",value.real);
    else if (value.kind>=5) snprintf(display,size,"%s",value.text);
    else snprintf(display,size,"%lld",(long long)value.integer);
    return NULL;
}
