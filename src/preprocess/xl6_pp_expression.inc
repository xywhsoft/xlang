/* Precedence climbing. Parse both operands but evaluate only live ones. */
typedef struct { const char *op; int precedence; } PpOp;
static const PpOp ppOps[]={
    {"||",1},{"or",1},{"&&",2},{"and",2},{"|",3},{"^",4},{"&",5},
    {"==",6},{"!=",6},{"<=",7},{">=",7},{"<<",8},{">>",8},{"<",7},{">",7},
    {"+",9},{"-",9},{"*",10},{"/",10},{"%",10}
};
static int ppMatch(PpText t,const char *op)
{
    size_t n=strlen(op);
    return t.n>=n && !memcmp(t.s,op,n) && (!ppHead(*op)||t.n==n||!ppId(t.s[n]));
}
static int64_t ppBinary(PpState *p,const PpOp *op,int64_t a,int64_t b)
{
    char c=op->op[0];
    switch(op->precedence){
    case 1:return a||b;
    case 2:return a&&b;
    case 3:return a|b;
    case 4:return a^b;
    case 5:return a&b;
    case 6:return c=='='?a==b:a!=b;
    case 7:return c=='<'?(op->op[1]?a<=b:a<b):(op->op[1]?a>=b:a>b);
    case 8:
        if(b<0 || b>=64)return ppFail(p,"invalid shift count in #if");
        if(c=='>')return a>=0?a>>b:~((~a)>>b);
        if(a<(INT64_MIN>>b) || a>(INT64_MAX>>b))break;
        return (int64_t)((uint64_t)a<<b);
    case 9:
        if(c=='+'){
            if((b>0 && a>INT64_MAX-b)||(b<0 && a<INT64_MIN-b))break;
            return a+b;
        }
        if((b<0 && a>INT64_MAX+b)||(b>0 && a<INT64_MIN+b))break;
        return a-b;
    default:
        if(c=='*'){
            if(a>0 ? (b>INT64_MAX/a || b<INT64_MIN/a) :
               a<0 && (b>0 ? a<INT64_MIN/b : b<0 && a<INT64_MAX/b))break;
            return a*b;
        }
        if(!b)return ppFail(p,"division by zero in #if");
        if(a==INT64_MIN && b==-1)break;
        return c=='/'?a/b:a%b;
    }
    return ppFail(p,"integer overflow in #if");
}
static int64_t ppExpr(PpState *p,PpText *t,int prec,int live,int depth)
{
    int64_t a=0;
    if(depth>128)return ppFail(p,"#if nesting limit exceeded");
    ppSkip(t);
    if(!t->n)return ppFail(p,"expected expression in #if");
    char c=*t->s;
    if(ppEat(t,'(')){
        a=ppExpr(p,t,1,live,depth+1);ppSkip(t);
        if(!ppEat(t,')'))return ppFail(p,"expected ')' in #if");
    }else if(strchr("!~+-",c)||ppMatch(*t,"not")){
        size_t n=c=='n'?3:1;t->s+=n;t->n-=n;
        a=ppExpr(p,t,11,live,depth+1);
        if(live){
            if(c=='!' || c=='n')a=!a;
            if(c=='~')a=~a;
            if(c=='-'){
                if(a==INT64_MIN)return ppFail(p,"integer overflow in #if");
                a=-a;
            }
        }
    }else if(ppDigit(c)){
        int base=10,digits=0;
        if(t->n>1 && c=='0'){
            char prefix=t->s[1];
            base=prefix=='x'?16:prefix=='o'?8:prefix=='b'?2:10;
            if(base!=10){t->s+=2;t->n-=2;}
        }
        while(t->n && ppId(*t->s)){
            char d=*t->s++;--t->n;
            if(d=='_')continue;
            int v=ppDigit(d)?d-'0':d>='a'&&d<='f'?d-'a'+10:d>='A'&&d<='F'?d-'A'+10:16;
            if(v>=base)return ppFail(p,"invalid integer in #if");
            if(a>(INT64_MAX-v)/base)return ppFail(p,"integer out of range in #if");
            a=a*base+v;++digits;
        }
        if(!digits)return ppFail(p,"missing digits in #if");
    }else if(ppHead(c)){
        PpText id=ppName(t);
        if(ppIs(id,"true"))a=1;
        else if(!ppIs(id,"false") && live){
            if(ppReserved(id))ppKnown(p,id);
            else{
                char msg[600];snprintf(msg,sizeof(msg),"undefined macro '%.*s' evaluates to 0",(int)(id.n>512?512:id.n),id.s);
                ppWarn(p,(PpText){msg,strlen(msg)});
            }
        }
    }else return ppFail(p,"expected integer or operand in #if");
    while(!p->failed){
        ppSkip(t);
        const PpOp *op=NULL;
        for(size_t i=0;i<sizeof(ppOps)/sizeof(ppOps[0]);++i)
            if(ppMatch(*t,ppOps[i].op)){op=&ppOps[i];break;}
        if(!op || op->precedence<prec)break;
        size_t n=strlen(op->op);t->s+=n;t->n-=n;
        int rhs=live && !(op->precedence==1 && a) && !(op->precedence==2 && !a);
        int64_t b=ppExpr(p,t,op->precedence+1,rhs,depth+1);
        if(!p->failed && live)a=ppBinary(p,op,a,b);
    }
    return a;
}
