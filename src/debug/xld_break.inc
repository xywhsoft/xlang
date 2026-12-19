/* Conditions and log interpolation are evaluated against the same frozen
 * snapshot as watches. A filtered hit resumes the original step operation. */
static int xldHitRule(const char* rule,int64_t hits)
{
    if (!*rule) return 1;
    while (*rule==' ') ++rule;
    char op=*rule;
    if (*rule=='%' || *rule=='>' || *rule=='<' || *rule=='=') ++rule;
    int equal=*rule=='=';
    if (equal) ++rule;
    char* end=NULL;
    errno=0;
    int64_t n=strtoll(rule,&end,10);
    while (*end==' ') ++end;
    if (errno || *end || n<=0) return -1;
    if (op=='%') return hits%n==0;
    if (op=='>') return equal?hits>=n:hits>n;
    if (op=='<') return equal?hits<=n:hits<n;
    return hits==n;
}
static int xldLog(XldSession* s,const char* message)
{
    XldBuffer b={0};
    char expr[4096],result[4097];
    int ok=0;
    while (*message) {
        if ((*message=='{' || *message=='}') && message[1]==*message) {
            if (!xldAppend(&b,message,1)) goto done;
            message+=2;
        } else if (*message=='{') {
            const char* start=++message;
            const char* end=strchr(start,'}');
            if (!end || (size_t)(end-start)>=sizeof(expr)) goto done;
            memcpy(expr,start,(size_t)(end-start)); expr[end-start]=0;
            const char* error=xldEvaluate(xldFrame(s,0),expr,result,sizeof(result),NULL,NULL,NULL);
            if (error || !xldAppend(&b,result,strlen(result))) goto done;
            message=end+1;
        } else if (!xldAppend(&b,message++,1)) goto done;
    }
    if (xldAppend(&b,"\n",1)) {
        s->notify(s,"console",b.data,b.len);
        ok=1;
    }
done:
    free(b.data);
    return ok;
}
static int xldShouldStop(XldSession* s)
{
    xvalue* site=xldSite(s,xdInt(xldFrame(s,0),"site"));
    int stop=0,clear=0;
    for (size_t i=0;i<s->pointCount;++i) {
        XldBreak* point=s->points+i;
        point->triggered=0;
        if (!xldMatches(point,site)) continue;
        const char* cond=xdText(point->options,"condition");
        const char* log=xdText(point->options,"logMessage");
        int allowed=xldHitRule(xdText(point->options,"hitCondition"),++point->hits);
        if (!allowed) continue;
        int truth=1;
        const char* error=allowed<0?"Invalid hit condition.":NULL;
        if (*cond && !error) {
            char out[4097];
            error=xldEvaluate(xldFrame(s,0),cond,out,sizeof(out),NULL,NULL,&truth);
        }
        if (!truth && !error) continue;
        if (*log && !error) {
            if (xldLog(s,log)) continue;
            error="Invalid logpoint expression.";
        }
        if (error) {
            xldNotify(s,"console",error);
            xldNotify(s,"console","\n");
        }
        if (point->temporary) clear=1;
        else point->triggered=1;
        stop=1;
    }
    if (clear) {
        xldRemoveTemporary(s);
        xldBind(s);
    }
    return stop;
}
