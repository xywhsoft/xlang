/* Native resource policies and cold domain through the real ForeignView graph.
 * C callback state is intentionally resident in this executable; script/module
 * code residency is qualified separately by the end-to-end package tests. */
#include <xge3_runtime.h>
#include "tests/xui/xui_test_recorder.h"
static xui_test_recorder_t recording;
static int makeContext(xui_context* output)
{
    xuiTestRecorderInit(&recording);
    return xuiTestCreate(&recording.hooks, NULL, output);
}
#include "src/api/xl_foreign_error.h"
#include "src/runtime/xl6_native_callback.h"
#include "src/runtime/xl6_ownership_domains.h"
#include "src/runtime/xl6_callback_failure.h"
#include <assert.h>
#include <stdio.h>

typedef struct Payload {unsigned* disposed;bool fail;} Payload;
static int finalize(xui_resource_group group,void* raw)
{Payload* payload=raw;assert(group==recording.hooks.group);++*payload->disposed;return payload->fail ? -7:XUI_OK;}
static XL6_ForeignView* createFont(xui_resource_group group,unsigned* disposed,bool fail,xui_font* output)
{
    void* payload=NULL;assert(xuiFontCreateOwned(group,sizeof(Payload),finalize,output,&payload)==XUI_OK);
    *(Payload*)payload=(Payload){disposed,fail};
    XL6_ForeignView* view=xl6ForeignViewCreateRootWithDomainV1(*output,&xl6Xui3FontPolicy,&xl6Xui3OwnershipDomainV1,NULL);
    assert(view);return view;
}
static void shared(void)
{
    unsigned disposed=0;xui_context context=NULL;assert(makeContext(&context)==XUI_OK);
    XL6_ForeignView* contextView=xl6ForeignViewCreateRootWithDomainV1(context,&xl6Xui3ContextPolicy,&xl6Xui3OwnershipDomainV1,NULL);assert(contextView);
    xui_font font=NULL;XL6_ForeignView* view=createFont(recording.hooks.group,&disposed,false,&font);
    assert(xuiFontAddRef(font)==XUI_OK);
    assert(xl6ForeignViewCloseV1(contextView) && xl6ForeignViewReleaseV1(contextView));
    assert(xuiInternalFontGroup(font)==recording.hooks.group && !disposed);
    XL6_ForeignViewCallV1 call={0};assert(xl6ForeignViewCallBeginV1(view,&call,NULL,0));
    assert(xl6ForeignViewCloseV1(view) && !disposed);assert(xl6ForeignViewCallEndV1(&call));
    assert(xl6ForeignViewReleaseV1(view) && !disposed);
    assert(xuiFontReleaseChecked(font)==XUI_OK && disposed==1);
}
static void failed(bool oom)
{
    unsigned disposed=0;xui_context context=NULL;assert(makeContext(&context)==XUI_OK);
    xui_font font=NULL;XL6_ForeignView* view=createFont(recording.hooks.group,&disposed,true,&font);
    assert(xuiDestroyChecked(context)==XUI_OK);
    xl6_error_scope scope={0};assert(xl6ErrorScopeBegin(&scope));
    if(oom)assert(xrtMemDebugFailAfter(0));
    assert(!xl6ForeignViewCloseV1(view));
    if(oom){assert(xrtMemDebugFailTriggered());xrtMemDebugFailClear();}
    xl6_error_result result=xl6ErrorScopeEnd(&scope);assert(!result.ok);
    if(!oom)assert(result.error && xrtErrorCode(result.error)==-7);
    xrtErrorFree(result.error);assert(disposed==1);
    assert(xl6ForeignViewCloseV1(view) && xl6ForeignViewReleaseV1(view));
}
static void protectedWidget(void)
{
#if XUI_ENABLE_WINDOW
    xui_context context=NULL;xui_widget window=NULL;
    assert(xuiCreate(&context)==XUI_OK && xuiWindowCreate(context,&window,NULL)==XUI_OK);
    xui_widget client=xuiWindowGetClientWidget(window);assert(client && xuiWidgetGetContext(client)==context);
    xl6_error_scope scope={0};assert(xl6ErrorScopeBegin(&scope));assert(xrtMemDebugFailAfter(0));
    assert(!xl6Xui3WidgetPolicy.Destroy(client));
    assert(xrtMemDebugFailTriggered());xrtMemDebugFailClear();
    xl6_error_result failure=xl6ErrorScopeEnd(&scope);
    assert(!failure.ok && (!failure.error || xrtErrorKind(failure.error)==XERR_MEMORY));xrtErrorFree(failure.error);
    assert(xuiWidgetGetContext(client)==context);xuiDestroy(context);
#endif
}
static void failedContext(bool oom,bool priorNull)
{
    unsigned disposed=0;xui_context context=NULL;
    assert(makeContext(&context)==XUI_OK);
    xui_resource_group group=recording.hooks.group;
    xui_font font=NULL;void* payload=NULL;
    assert(xuiFontCreateOwned(group,sizeof(Payload),finalize,&font,&payload)==XUI_OK);*(Payload*)payload=(Payload){&disposed,true};
    assert(xuiSetDefaultFont(context,font)==XUI_OK && xuiFontReleaseChecked(font)==XUI_OK);
    XL6_ForeignView* view=xl6ForeignViewCreateRootWithDomainV1(context,&xl6Xui3ContextPolicy,&xl6Xui3OwnershipDomainV1,NULL);assert(view);
    xl6_error_scope scope={0};assert(xl6ErrorScopeBegin(&scope));if(priorNull)xl6ErrorScopeCaptureFailure(&scope);
    if(oom)assert(xrtMemDebugFailAfter(0));
    assert(!xl6ForeignViewCloseV1(view));
    if(oom)xrtMemDebugFailClear();
    xl6_error_result result=xl6ErrorScopeEnd(&scope);
    if(result.ok || disposed!=1)fprintf(stderr,"Context outcome: oom=%d priorNull=%d ok=%d disposed=%u kind=%d code=%lld\n",oom,priorNull,result.ok,disposed,(int)xrtErrorKind(result.error),(long long)xrtErrorCode(result.error));
    assert(!result.ok && disposed==1);
    if(priorNull)assert(!result.error);else if(!oom)assert(result.error && xrtErrorCode(result.error)==-7);
    xrtErrorFree(result.error);assert(xl6ForeignViewCloseV1(view) && xl6ForeignViewReleaseV1(view));
}
int main(void)
{
    assert(!xl6Xge3RuntimeBindV1());assert(xrtMemDebugEnable(true));shared();failed(false);failed(true);protectedWidget();failedContext(false,false);failedContext(true,false);failedContext(false,true);
    uint64_t pending,total;assert(xl6CallbackFailureCountV1(&pending,&total) && !pending);
    puts("actual Context/Font policies: shared native owner, consumed failed close, aggregate FinishV2 domain: PASS");return 0;
}
