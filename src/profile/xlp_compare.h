#ifndef XLP_COMPARE_H
#define XLP_COMPARE_H
#include "xlp_reader.h"

enum {XP_SELF, XP_OUTER, XP_CALLS, XP_MAX, XP_DELTA, XP_AVG, XP_P95};
enum {XP_WHOLE, XP_FRAME, XP_CALL};

typedef struct {
    XpSymbol *symbol,*before,*now;
    double key,baseline,current;
} XpRow;
static double xpValue(const XpReport* r,const XpSymbol* s,int per)
{
    if (!s) return 0;
    if (per==XP_CALL) return s->stats.calls?(double)s->stats.sum/s->stats.calls:0;
    if (per==XP_FRAME) return r->frames?(double)s->stats.self/r->frames:0;
    return (double)s->stats.self;
}
static int xpNameCompare(const void* a,const void* b)
{
    const XpSymbol *x=((const XpRow*)a)->symbol,*y=((const XpRow*)b)->symbol;
    int d=strcmp(x->file,y->file);
    return d?d:strcmp(x->name,y->name);
}
static int xpPositionCompare(const void* a,const void* b)
{
    int d=xpNameCompare(a,b);
    const XpSymbol *x=((const XpRow*)a)->symbol,*y=((const XpRow*)b)->symbol;
    if (d) return d;
    if (x->line!=y->line) return x->line<y->line?-1:1;
    return (x->column>y->column)-(x->column<y->column);
}
static int xpRank(const void* a,const void* b)
{
    double d=((const XpRow*)b)->key-((const XpRow*)a)->key;
    return d? (d<0?-1:1):xpPositionCompare(a,b);
}
static int xpCompatible(const XpReport* a,const XpReport* b)
{
    return a->complete && b->complete && a->started && b->started && !a->preview && !b->preview &&
        a->jit==b->jit && a->filtered==b->filtered && a->subtree==b->subtree &&
        !strcmp(a->platform,b->platform) && !strcmp(a->method,b->method) &&
        !strcmp(a->unit,b->unit) && !strcmp(a->configuration,b->configuration) &&
        !strcmp(xpString(xpField(a->header,"rules")),xpString(xpField(b->header,"rules")));
}
static int xpUsed(const XpSymbol* s)
{
    return s && (s->stats.calls || s->stats.cuts || s->stats.samples || s->stats.outer || s->stats.self);
}
/* Match a moved definition only when its qualified name is unique in that
 * file in both builds. Ambiguous overloaded symbols require a position. */
static XpRow* xpRows(const XpReport* r,const XpReport* base,int sort,int per,size_t* count)
{
    size_t len=0;
    *count=0;
    XpRow* rows=(XpRow*)calloc(r->count+(base?base->count:0)+1,sizeof(*rows));
    if (!rows) return NULL;
    for (int pass=0;pass<2;++pass) {
        const XpReport* q=pass?base:r;
        if (q) for (size_t i=0;i<q->capacity;++i) if (q->symbols[i]) {
            XpSymbol* s=q->symbols[i];
            rows[len++]=(XpRow){.symbol=s,.now=pass?NULL:s,.before=pass?s:NULL};
        }
    }
    if (base) qsort(rows,len,sizeof(*rows),xpPositionCompare);
    for (size_t i=0;i<len;) {
        size_t end=i+1;
        if (base) while (end<len && !xpNameCompare(rows+i,rows+end)) ++end;
        for (size_t j=i;j<end;++j) {
            XpRow row=rows[j];
            if (j+1<end && (end-i==2 || !xpPositionCompare(&row,rows+j+1)) &&
                !!row.now!=!!rows[j+1].now) {
                ++j;
                if (row.now) row.before=rows[j].before;
                else row.symbol=row.now=rows[j].now;
            }
            if (!r->preview && !xpUsed(row.now) && !xpUsed(row.before)) continue;
            row.baseline=xpValue(base,row.before,per);
            row.current=xpValue(r,row.now,per);
            const XpStats* s=&row.symbol->stats;
            row.key=sort==XP_OUTER?s->outer:sort==XP_CALLS?(r->sample?s->samples:s->calls):
                sort==XP_MAX?s->max:sort==XP_AVG?(s->calls?(double)s->sum/s->calls:0):
                sort==XP_P95?xpQuantile(s,95):sort==XP_DELTA?row.current-row.baseline:row.current;
            rows[(*count)++]=row;
        }
        i=end;
    }
    qsort(rows,*count,sizeof(*rows),xpRank);
    return rows;
}
#endif
