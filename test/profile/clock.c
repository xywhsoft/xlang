/* Exact, scheduler-independent accounting using the real collector. */
#include <__xl_runtime/xl6_profile_platform.h>
#include <assert.h>
#define XPR_COUNT 4
#define XPR_METHOD 1
#define XPR_MANUAL 1
#define XPR_DELAY 0
#define XPR_DURATION 0
#define XPR_INTERVAL 5
#define XPR_EVENTS 100
#define XPR_JIT 0
#define XPR_PREVIEW 1
#define XPR_FILTERED 0
#define XPR_SUBTREE 0
#define XPR_FOLLOW 0
#define XPR_RULES "test"

typedef struct {unsigned id,flags;int line,col;const char *name,*file,*hash,*label;} xpr_symbol;
static const xpr_symbol xpr_symbols[]={
    {1,1,1,1,"outer","clock.xl","",""},
    {2,1,2,1,"recursive","clock.xl","",""},
    {3,1,3,1,"exception","clock.xl","",""},
    {0}
};
static const char *xpr_destination="clock.xlprof",*xpr_configuration="test",*xpr_fingerprint="";
static xpr_u64 stamp=100;
#define xpr_clock() stamp
#include <__xl_runtime/xl6_profile_target.h>

int main(void)
{
    assert(xpr_start());
    xpr_scope a=xpr_enter(1);
    stamp=110;
    xpr_begin_window();
    stamp=120;
    xpr_scope b=xpr_enter(2);
    stamp=130;
    xpr_scope inner=xpr_enter(2);
    stamp=160;
    xpr_leave(&inner,0);
    stamp=180;
    xpr_leave(&b,0);
    stamp=190;
    xpr_scope c=xpr_enter(3);
    stamp=210;
    xpr_leave(&c,1);
    stamp=230;
    xpr_seal();
    xpr_leave(&a,0);
    xpr_finish();
    return 0;
}
