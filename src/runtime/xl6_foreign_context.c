#include "src/common/xl6_xrt.h"
#include "xl6_foreign_context.h"
#include <stdlib.h>
#if defined(_WIN32)
#include <windows.h>
#include "src/api/xl_foreign_error.h"
static DWORD contextKeys[XL6_FOREIGN_CONTEXT_KEY_COUNT_V1];
static XL6_BorrowedFlsKey contextRegistrations[XL6_FOREIGN_CONTEXT_KEY_COUNT_V1];
#define CONTEXT_GET(key) FlsGetValue(contextKeys[key])
#define CONTEXT_SET(key,value) (FlsSetValue(contextKeys[key],value)!=0)
#else
#include <pthread.h>
static pthread_key_t contextKeys[XL6_FOREIGN_CONTEXT_KEY_COUNT_V1];
#define CONTEXT_GET(key) pthread_getspecific(contextKeys[key])
#define CONTEXT_SET(key,value) (pthread_setspecific(contextKeys[key],value)==0)
#endif
static xonce contextOnce=XRT_ONCE_INIT;
static xatomic32 contextReady;

/* Successful initialization publishes all of the immutable slot indices. */
#if defined(__TINYC__) && defined(__x86_64__)
_Static_assert(_Alignof(xatomic32)>=sizeof(uint32),"context readiness must be aligned");
#define CONTEXT_READY() __extension__ ({ \
    uint32 ready; \
    __asm__ __volatile__("movl (%1), %0" : "=r"(ready) : "r"(&contextReady.Value) : "memory"); \
    ready; \
})
#elif (defined(__GNUC__) || defined(__clang__)) && !defined(__TINYC__)
#define CONTEXT_READY() __atomic_load_n(&contextReady.Value,__ATOMIC_ACQUIRE)
#else
#define CONTEXT_READY() xrtAtomic32Load(&contextReady,XMEMORY_ACQUIRE)
#endif

static bool initialize(void* unused)
{
    (void)unused;unsigned count=0;
    for(;count<XL6_FOREIGN_CONTEXT_KEY_COUNT_V1;++count){
#if defined(_WIN32)
        contextKeys[count]=xl6BorrowedFlsAllocateV1(&contextRegistrations[count]);
        if(contextKeys[count]==FLS_OUT_OF_INDEXES)break;
#else
        if(pthread_key_create(&contextKeys[count],NULL))break;
#endif
    }
    if(count==XL6_FOREIGN_CONTEXT_KEY_COUNT_V1){xrtAtomic32Store(&contextReady,1,XMEMORY_RELEASE);return true;}
    while(count){
        --count;
#if defined(_WIN32)
        if(!xl6BorrowedFlsFreeV1(&contextRegistrations[count]))abort();
#else
        if(pthread_key_delete(contextKeys[count]))abort();
#endif
    }
    return false;
}
static bool contextMemoryFailure(void)
{
    xrtSetErrorKind(XERR_MEMORY);return false;
}
static bool contextInitialize(void)
{ return xrtOnce(&contextOnce,initialize,NULL) || contextMemoryFailure(); }
bool xl6ForeignContextReadyV1(void)
{ return CONTEXT_READY() || contextInitialize(); }
void* xl6ForeignContextGetV1(XL6_ForeignContextKeyV1 key)
{
    if((unsigned)key>=XL6_FOREIGN_CONTEXT_KEY_COUNT_V1)abort();
    return CONTEXT_GET(key);
}
void* xl6ForeignContextTryGetV1(XL6_ForeignContextKeyV1 key)
{
    if((unsigned)key>=XL6_FOREIGN_CONTEXT_KEY_COUNT_V1)abort();
    return CONTEXT_READY() ? CONTEXT_GET(key) : NULL;
}
bool xl6ForeignContextSetV1(XL6_ForeignContextKeyV1 key,void* value)
{
    if((unsigned)key>=XL6_FOREIGN_CONTEXT_KEY_COUNT_V1)abort();
    return CONTEXT_SET(key,value) || contextMemoryFailure();
}
bool xl6ForeignContextCallEnterV1(XL6_ForeignCallContextV1* scope,const void* owner)
{
    if(!scope || scope->self || scope->older || scope->newer || scope->owner){xrtSetErrorKind(XERR_ARGUMENT);return false;}
    if(!CONTEXT_READY() && !contextInitialize())return false;
    XL6_ForeignCallContextV1* older=CONTEXT_GET(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1);
    if(!CONTEXT_SET(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1,scope))return contextMemoryFailure();
    scope->self=scope;scope->older=older;scope->owner=owner;if(older)older->newer=scope;return true;
}
bool xl6ForeignContextCallContainsV1(const XL6_ForeignCallContextV1* scope)
{
    if(!scope || scope->self!=scope)return false;
    for(const XL6_ForeignCallContextV1* item=CONTEXT_GET(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1);item;item=item->older)
        if(item==scope)return true;
    return false;
}
bool xl6ForeignContextCallOwnsV1(const void* owner)
{
    if(!owner)return false;
    for(const XL6_ForeignCallContextV1* item=CONTEXT_GET(XL6_FOREIGN_CONTEXT_VIEW_CALLS_V1);item;item=item->older)
        if(item->owner==owner)return true;
    return false;
}
void xl6ForeignContextCallLeaveV1(XL6_ForeignCallContextV1* scope)
{
    if(!xl6ForeignContextCallContainsV1(scope))abort();
    xl6ForeignContextCallUnlinkV1(scope);
}
