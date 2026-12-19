/* One in-memory script in two hosts. Define XLC_DEBUG_HOST for the
 * compiler host and opt in to debugging via XLD_ATTACH and XLD_WAIT.
 * The default build only links the slim runtime. */
#ifdef XLC_DEBUG_HOST
#include "xlc.h"
#else
#include "xl.h"
#endif
#include <stdio.h>

static const char script[] =
    "#ifdef INITIAL_VALUE\n"
    "int n = INITIAL_VALUE\n"
    "#else\n"
    "int n = 0\n"
    "#end\n"
    "println(n)\n";

int main(void)
{
#ifdef XLC_DEBUG_HOST
    XLC_Context* ctx = xlcCreateContext(NULL);
    if (!ctx) return 1;
    int ok = xlcSetDebugMode(ctx, 1) &&
             xlcSetMacro(ctx, "INITIAL_VALUE", "42") &&
             xlcAddSourceString(ctx, "inventory.xl", script) &&
             xlcRun(ctx, 0, NULL);
    if (!ok) fprintf(stderr, "%s\n", xlcGetLastError(ctx));
    xlcDestroyContext(ctx);
#else
    XL_Context* ctx = xlCreateContext(NULL);
    if (!ctx) return 1;
    int ok = xlSetMacro(ctx, "INITIAL_VALUE", "42") &&
             xlRunScriptString(ctx, script);
    xlClearMacros(ctx);
    if (ok) ok = xlRunScriptString(ctx, script);
    if (!ok) fprintf(stderr, "%s\n", xlGetLastError(ctx));
    xlDestroyContext(ctx);
#endif
    return ok ? 0 : 1;
}
