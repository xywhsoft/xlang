#ifndef XL6_GENERATOR_CONTROL_H
#define XL6_GENERATOR_CONTROL_H

/* Shared private control and state transitions. Capture publication, tracing
 * and the public V1/V2/V3 tables stay with the resident implementation. */
typedef struct XL6_GeneratorFrame {
    XL6_Generator* owner; /* borrowed, attached until the single frame detach */
    XL6_CodeContextTrace trace;
    const XL6_ActivationCaptureLayoutV1* layout;
    const XL6_ActivationCaptureLayoutV2* layoutV2;
    XL6_CodeLease* lease;
    volatile int32_t references;
    const void* claim;
    size_t bytes;
    bool graph, published, active, payloadLive, cleared;
    max_align_t alignment;
    unsigned char data[];
} XL6_GeneratorFrame;
/* Private allocation prefix preserves the public V1 control layout. A V1
 * control stays uniquely owned; only explicit V2 creation enables real pins. */
typedef struct GeneratorControl {
    volatile int32_t references;
    const XL6_CaptureLayoutV1* itemLayout;
    const XL6_CaptureLayoutV2* itemLayoutV2;
    const void* claim;
    bool graph, cleared;
    max_align_t alignment;
    unsigned char data[];
} GeneratorControl;
static GeneratorControl* control_header(const XL6_Generator* generator)
{ return (GeneratorControl*)((unsigned char*)generator - offsetof(GeneratorControl,data)); }
static bool frame_managed(const XL6_GeneratorFrame* f) { return f->layout || f->layoutV2; }
static bool control_managed(const GeneratorControl* c) { return c->itemLayout || c->itemLayoutV2; }

#if defined(XL6_GENERATOR_STRING_FRAME) || defined(XL6_GENERATOR_ERROR_FRAME) || defined(XL6_GENERATOR_FUTURE_FRAME)
#define XL6_GENERATOR_OWNED_FRAME
#endif
#if defined(XL6_GENERATOR_STRING_ITEM) || defined(XL6_GENERATOR_ERROR_ITEM) || defined(XL6_GENERATOR_FUTURE_ITEM)
#define XL6_GENERATOR_OWNED_ITEM
#endif
#if defined(XL6_GENERATOR_OWNED_FRAME) || defined(XL6_GENERATOR_OWNED_ITEM)
#include "xl6_capture_slot.h"
#endif
#if defined(XL6_GENERATOR_TRIVIAL) || defined(XL6_GENERATOR_OWNED_FRAME) || defined(XL6_GENERATOR_OWNED_ITEM)
#define XL6_GENERATOR_PRIVATE
/* Only compiler-emitted private layouts reach this path. Each live flag
 * follows its owning field. The cleanup list visits those fields in reverse
 * declaration order, so a single ordered pass proves disjointness. */
static bool generator_private_frame(const XL6_ActivationCaptureLayoutV2* layout,size_t bytes)
{
    if (!layout || layout->size!=sizeof(*layout) || !bytes || layout->bytes!=bytes ||
#ifdef XL6_GENERATOR_OWNED_FRAME
        layout->cleanupCount>layout->count || (!!layout->cleanupCount != !!layout->cleanup) ||
#else
        layout->cleanupCount || layout->cleanup ||
#endif
        (!!layout->count != !!layout->slots) ||
        layout->count>bytes || layout->count>SIZE_MAX/sizeof(*layout->slots)) return false;
#ifdef XL6_GENERATOR_OWNED_FRAME
    size_t remaining=layout->cleanupCount;
#endif
    size_t end=0;
    for (size_t i=0;i<layout->count;++i) {
        const XL6_ActivationCaptureSlotV2* slot=&layout->slots[i];
        const XL6_CaptureSlot* value=&slot->value.value;
#ifdef XL6_GENERATOR_OWNED_FRAME
        if (slot->value.native ||
#else
        if (value->kind!=XL6_CAPTURE_TRIVIAL || slot->value.native || slot->initialized!=SIZE_MAX ||
#endif
            !value->bytes || value->offset<end || value->offset>bytes ||
            value->bytes>bytes-value->offset) return false;
        end=value->offset+value->bytes;
#ifdef XL6_GENERATOR_OWNED_FRAME
#define XL6_GENERATOR_VALIDATE_FIELD(Kind, Type) \
        if (value->kind==(Kind)) { \
            if (value->bytes!=sizeof(Type) || slot->initialized<end || slot->initialized>=bytes || \
                !remaining || layout->cleanup[--remaining]!=i) return false; \
            end=slot->initialized+1; \
            continue; \
        }
#ifdef XL6_GENERATOR_STRING_FRAME
        XL6_GENERATOR_VALIDATE_FIELD(XL6_CAPTURE_STRING,xstrview)
#endif
#ifdef XL6_GENERATOR_ERROR_FRAME
        XL6_GENERATOR_VALIDATE_FIELD(XL6_CAPTURE_ERROR,xerror*)
#endif
#ifdef XL6_GENERATOR_FUTURE_FRAME
        XL6_GENERATOR_VALIDATE_FIELD(XL6_CAPTURE_FUTURE,xfuture*)
#endif
#undef XL6_GENERATOR_VALIDATE_FIELD
        if (value->kind!=XL6_CAPTURE_TRIVIAL || slot->initialized!=SIZE_MAX) return false;
#endif
    }
#ifdef XL6_GENERATOR_OWNED_FRAME
    if (remaining) return false;
#endif
    return true;
}
#ifdef XL6_GENERATOR_OWNED_ITEM
static bool item_owned(const XL6_Generator* generator)
{ return control_header(generator)->itemLayoutV2->slots[0].value.kind!=XL6_CAPTURE_TRIVIAL; }
static void item_release(XL6_Generator* generator)
{
#if defined(XL6_GENERATOR_ERROR_ITEM) || defined(XL6_GENERATOR_FUTURE_ITEM)
    const XL6_CaptureKind kind=control_header(generator)->itemLayoutV2->slots[0].value.kind;
#ifdef XL6_GENERATOR_ERROR_ITEM
    if (kind==XL6_CAPTURE_ERROR) XL6_CAPTURE_DROP_REFERENCE(generator->item,NULL,xerror*,xrtErrorFree);
#endif
#ifdef XL6_GENERATOR_FUTURE_ITEM
    if (kind==XL6_CAPTURE_FUTURE) XL6_CAPTURE_DROP_REFERENCE(generator->item,NULL,xfuture*,xrtFutureDestroy);
#endif
#ifdef XL6_GENERATOR_STRING_ITEM
    if (kind==XL6_CAPTURE_STRING) XL6_CAPTURE_DROP_STRING(generator->item,NULL);
#endif
#else
    if (item_owned(generator)) XL6_CAPTURE_DROP_STRING(generator->item,NULL);
#endif
}
#else
/* TCC keeps even empty inline calls in the per-yield path. */
#define item_owned(generator) false
#define item_release(generator) ((void)0)
#endif
#else
static bool frame_layout_valid(const XL6_GeneratorFrame*);
static bool item_owned(const XL6_Generator*);
static void item_release(XL6_Generator*);
#endif
static void frame_discard(void*);
static void frame_release(void*);
static void generator_destroy(XL6_Generator*);
static XL6_GeneratorFrame* frame_header(const void* data)
{ return (XL6_GeneratorFrame*)((unsigned char*)data - offsetof(XL6_GeneratorFrame,data)); }
static xerror* generator_error(xerrkind kind, const char* name, const char* message)
{
    xerrordesc desc={kind,0,0,"xlang","throw",message,name,NULL};
    xerrorlocation location={"",0,0}; xerror* error=xrtErrorBuildAt(&desc,&location);
    if (!error) { xrtSetErrorKind(XERR_MEMORY); error=xrtTakeError(); }
    return error;
}
static void* frame_allocate_body(size_t size)
{
    XL6_GeneratorFrame* frame;
    if (!size || size>SIZE_MAX-sizeof(*frame)) { xrtSetErrorKind(XERR_ARGUMENT); return NULL; }
    frame=xrtMalloc(sizeof(*frame)+size); if (!frame) return NULL;
    *frame=(XL6_GeneratorFrame){0}; frame->references=1;frame->bytes=size;frame->payloadLive=true;
    return frame->data;
}

static XL6_Generator* generator_create_body(const XL6_CodeOwner* owner,void* data,XL6_GeneratorResume resume,
    XL6_GeneratorFree drop,size_t item_size,XL6_GeneratorFree item_drop,XL6_CodeContextTrace trace,XL6_CodeContextTrace item_trace,
    const XL6_CaptureLayoutV1* item_layout,const XL6_CaptureLayoutV2* item_layout_v2,bool graph)
{
    XL6_Generator* generator; GeneratorControl* control;XL6_CodeLease* lease=NULL; XL6_CodeLeaseAdmission admission;
    if (!data || !resume || !item_size || item_size>SIZE_MAX-sizeof(*generator)-sizeof(*control) ||
        frame_header(data)->owner || frame_header(data)->published ||
        frame_header(data)->references!=1 || frame_header(data)->active ||
        frame_header(data)->cleared || !frame_header(data)->payloadLive ||
#ifdef XL6_GENERATOR_PRIVATE
        graph || item_layout || !frame_header(data)->layoutV2 || !item_layout_v2 ||
        item_layout_v2->size!=sizeof(*item_layout_v2) || item_layout_v2->count!=1 ||
        !item_layout_v2->slots || item_layout_v2->slots[0].native ||
        (item_layout_v2->slots[0].value.kind!=XL6_CAPTURE_TRIVIAL
#ifdef XL6_GENERATOR_ERROR_ITEM
         && (item_layout_v2->slots[0].value.kind!=XL6_CAPTURE_ERROR || item_size!=sizeof(xerror*))
#endif
#ifdef XL6_GENERATOR_FUTURE_ITEM
         && (item_layout_v2->slots[0].value.kind!=XL6_CAPTURE_FUTURE || item_size!=sizeof(xfuture*))
#endif
#ifdef XL6_GENERATOR_STRING_ITEM
         && (item_layout_v2->slots[0].value.kind!=XL6_CAPTURE_STRING || item_size!=sizeof(xstrview))
#endif
        ) ||
        item_layout_v2->slots[0].value.offset || item_layout_v2->slots[0].value.bytes!=item_size) {
#else
        (item_layout_v2 ? item_layout || !frame_header(data)->layoutV2 || !frame_layout_valid(frame_header(data)) ||
            !(graph ? xl6CaptureRuntimeV3Get() : xl6CaptureRuntimeV2Get())->Validate(item_layout_v2,item_size) || frame_header(data)->graph!=graph ||
            item_layout_v2->count!=1 || item_layout_v2->slots[0].value.offset!=0 || item_layout_v2->slots[0].value.bytes!=item_size :
        item_layout ? !frame_header(data)->layout || frame_header(data)->layoutV2 || !xl6CaptureRuntimeV1Get()->Validate(item_layout,item_size) ||
            !frame_layout_valid(frame_header(data)) ||
            item_layout->count!=1 || item_layout->slots[0].offset!=0 || item_layout->slots[0].bytes!=item_size :
            frame_managed(frame_header(data)) || !drop || !trace || !item_trace)) {
#endif
        xrtSetErrorTake(generator_error(XERR_STATE,"RuntimeError","invalid generator machine ABI")); return NULL;
    }
    admission=xl6CodeLeaseAcquireScoped(owner,&lease);
    if (admission!=XL6_CODE_LEASE_ACQUIRED) {
        if (!xrtGetError()) xrtSetErrorKind(admission==XL6_CODE_LEASE_CLOSED?XERR_CLOSED:
            admission==XL6_CODE_LEASE_RESOURCE_FAILURE?XERR_MEMORY:XERR_ARGUMENT);
        return NULL;
    }
    control=xrtMalloc(sizeof(*control)+sizeof(*generator)+item_size);
    if (!control) {
        xl6CodeLeaseRelease(lease);
        xrtSetErrorTake(generator_error(XERR_MEMORY,"MemoryError","generator allocation failed")); return NULL;
    }
    *control=(GeneratorControl){0};control->references=1;control->itemLayout=item_layout;control->itemLayoutV2=item_layout_v2;control->graph=graph;
    generator=(XL6_Generator*)control->data;
    *generator=(XL6_Generator){0}; generator->frame=data; generator->resume=resume;
    generator->frame_free=drop; generator->item_free=item_drop; generator->item_trace=item_trace;
    generator->lease=lease; generator->item_size=item_size;
    frame_header(data)->trace=trace; frame_header(data)->owner=generator;
    if(item_layout || item_layout_v2){frame_header(data)->lease=xl6CodeLeaseRetain(lease);frame_header(data)->published=true;}
    return generator;
}

/* Only transitions are mutations. The resident scope keeps callback code alive
 * while the actual source body, cleanup or native call may wait or park. */
static bool generator_begin_body(XL6_Generator* generator,XL6_CodeScope* scope,bool closing)
{
    GeneratorControl* control=control_header(generator);
    if (generator->running || control->cleared) {
        xrtSetErrorTake(generator_error(XERR_STATE,"RuntimeError","generator is already running")); return false;
    }
    if (control_managed(control)) {
        if (control->references<=0 || control->references==INT32_MAX) {
            xrtSetErrorKind(XERR_STATE); return false;
        }
        /* The executing resident call owns a real reference. Reentrant drops
         * may release other owners, but cannot retire this invocation's data. */
        if (xrtRefRetain(&control->references)<=1) abort();
    }
    xl6CodeScopeEnter(scope,generator->lease); generator->running=true;
    if (closing) generator->closing=true;
    return true;
}
static bool generator_begin(XL6_Generator* generator,XL6_CodeScope* scope,bool closing)
{ XL6_OWNERSHIP_RETURN(bool,generator_begin_body(generator,scope,closing)); }
static void generator_end_body(XL6_Generator* generator)
{ if (!generator->running) abort(); generator->running=false; }
static void generator_end(XL6_Generator* generator,XL6_CodeScope* scope)
{
    xrtownershipscope mutation={0};
    if (!xrtOwnershipMutationBegin(&mutation)) abort();
    generator_end_body(generator);
    if (!xrtOwnershipScopeEnd(&mutation)) abort();
    if (control_managed(control_header(generator))) generator_destroy(generator);
    xl6CodeScopeLeave(scope);
}
static bool generator_put_body(XL6_Generator* generator,const void* item,size_t size)
{
    if (!generator || !generator->running || !item || generator->has_item || size!=generator->item_size) {
        xrtSetErrorTake(generator_error(XERR_STATE,"RuntimeError","generator yielded an invalid item ABI")); return false;
    }
    memcpy(generator->item,item,size); generator->has_item=true; return true;
}
static bool generator_put(XL6_Generator* generator,const void* item,size_t size)
{ XL6_OWNERSHIP_RETURN(bool,generator_put_body(generator,item,size)); }
static void generator_state_body(XL6_Generator* generator,uint32_t state)
{ if (!generator || !generator->running) abort(); generator->state=state; }
static void generator_state(XL6_Generator* generator,uint32_t state)
{ XL6_OWNERSHIP_RETURN_VOID(generator_state_body(generator,state)); }
static void* generator_detach_body(XL6_Generator* generator)
{
    void* frame=generator->frame;
    if (!generator->running) abort();
    generator->done=true; generator->frame=NULL;
    if (frame) frame_header(frame)->owner=NULL;
    return frame;
}
static void* generator_detach(XL6_Generator* generator)
{ XL6_OWNERSHIP_RETURN(void*,generator_detach_body(generator)); }
static void generator_finish(XL6_Generator* generator)
{
    void* frame=generator_detach(generator);
    if (frame){if(frame_managed(frame_header(frame)))frame_discard(frame);else generator->frame_free(frame);}
}
static bool generator_item_detach_body(XL6_Generator* generator)
{
    bool present=generator->has_item;
    if (!generator->running) abort();
    generator->has_item=false; return present;
}
static bool generator_item_detach(XL6_Generator* generator)
{ XL6_OWNERSHIP_RETURN(bool,generator_item_detach_body(generator)); }
static bool generator_advance(XL6_Generator* generator)
{
    bool yielded;
    if (generator_item_detach(generator)) item_release(generator);
    if (generator->done || !generator->frame) return false;
    yielded=generator->resume(generator);
    if (yielded!=generator->has_item) {
        xl6ErrorScopePropagateFailure((xl6_error_result){false,generator_error(XERR_STATE,"RuntimeError","generator resume violated its item ABI")});
        /* Retain any frame for the verified close path, as before. */
        xrtownershipscope mutation={0}; if (!xrtOwnershipMutationBegin(&mutation)) abort();
        generator->done=true; if (!xrtOwnershipScopeEnd(&mutation)) abort(); return false;
    }
    return yielded;
}
static XL6_GeneratorStep generator_next(XL6_Generator* generator)
{
    xl6_error_scope boundary={0}; xl6_error_result outcome; XL6_CodeScope code={0};
    XL6_GeneratorStep step={false,false};
    if (!xl6ErrorScopeBegin(&boundary)) abort();
    if (!generator)
        xl6ErrorScopePropagateFailure((xl6_error_result){false,generator_error(XERR_TYPE,"TypeError","iterate null generator")});
    else if (generator_begin(generator,&code,false)) {
        step.value=generator_advance(generator); generator_end(generator,&code);
    } else xl6ErrorScopeCaptureFailure(&boundary);
    outcome=xl6ErrorScopeEnd(&boundary); step.ok=outcome.ok; xrtSetErrorTake(outcome.error); return step;
}
static bool generator_item_get_body(XL6_Generator* generator,void* output,size_t size,bool take)
{
    if (!generator || !output || generator->running || control_header(generator)->cleared ||
        !generator->has_item || size!=generator->item_size || take!=item_owned(generator)) {
        if (output && size) memset(output,0,size);
        xrtSetErrorTake(generator_error(XERR_STATE,"RuntimeError","generator item transfer violated its ownership ABI")); return false;
    }
    memcpy(output,generator->item,size); if (take) generator->has_item=false; return true;
}
static bool generator_item_get(XL6_Generator* generator,void* output,size_t size,bool take)
{ XL6_OWNERSHIP_RETURN(bool,generator_item_get_body(generator,output,size,take)); }
static void generator_close_item(XL6_Generator* generator,xl6_error_scope* closing)
{
    xl6_error_scope step={0}; xl6_error_result outcome;
    if (!generator_item_detach(generator)) return;
    if (!xl6ErrorScopeBegin(&step)) abort();
    item_release(generator);
    outcome=xl6ErrorScopeEnd(&step);
    if (!outcome.ok) { xrtSetErrorTake(outcome.error); xl6ErrorScopeCaptureFailure(closing); }
}
static xl6_error_result generator_close_active(XL6_Generator* generator)
{
    xl6_error_scope closing={0};
    if (!xl6ErrorScopeBeginCleanup(&closing,false)) abort();
    generator_close_item(generator,&closing);
    while (generator->frame && !generator->done && generator->state) {
        xl6_error_scope step={0}; xl6_error_result outcome; bool yielded;
        if (!xl6ErrorScopeBegin(&step)) abort();
        yielded=generator->resume(generator); outcome=xl6ErrorScopeEnd(&step);
        if (!outcome.ok) { xrtSetErrorTake(outcome.error); xl6ErrorScopeCaptureFailure(&closing); }
        if (yielded!=generator->has_item || (!yielded && !generator->done)) {
            xrtSetErrorTake(generator_error(XERR_STATE,"RuntimeError","generator close violated its continuation ABI"));
            xl6ErrorScopeCaptureFailure(&closing);
            xrtownershipscope mutation={0}; if (!xrtOwnershipMutationBegin(&mutation)) abort();
            generator->done=true; if (!xrtOwnershipScopeEnd(&mutation)) abort();
        }
        generator_close_item(generator,&closing);
    }
    {
        xl6_error_scope step={0}; xl6_error_result outcome;
        if (!xl6ErrorScopeBegin(&step)) abort();
        generator_finish(generator); outcome=xl6ErrorScopeEnd(&step);
        if (!outcome.ok) { xrtSetErrorTake(outcome.error); xl6ErrorScopeCaptureFailure(&closing); }
    }
    return xl6ErrorScopeEnd(&closing);
}
#if defined(XL6_GENERATOR_PRIVATE) && !defined(XL6_GENERATOR_OWNED_ITEM)
#undef item_owned
#undef item_release
#endif
static inline xl6_error_result generator_close(XL6_Generator* generator)
{
    XL6_CodeScope code={0}; xl6_error_result outcome;
    if (!generator) return (xl6_error_result){true,NULL};
    if (!generator_begin(generator,&code,true)) return (xl6_error_result){false,xrtTakeError()};
    outcome=generator_close_active(generator); generator_end(generator,&code); return outcome;
}
static void generator_dispose_body(XL6_Generator* generator)
{
    XL6_CodeLease* lease=generator->lease;
    if (!generator->running || generator->frame || generator->has_item) abort();
    xrtFree(control_header(generator)); xl6CodeLeaseRelease(lease);
}
static void generator_dispose(XL6_Generator* generator)
{ XL6_OWNERSHIP_RETURN_VOID(generator_dispose_body(generator)); }
static void generator_destroy(XL6_Generator* generator)
{
    XL6_CodeScope code={0}; xl6_error_result outcome;
    if (!generator) return;
    GeneratorControl* control=control_header(generator);
    if (control_managed(control)) {
        xrtownershipscope mutation={0};
        if (!xrtOwnershipMutationBegin(&mutation)) abort();
        if (control->references<=0) abort();
        if (control->references>1) {
            xrtRefRelease(&control->references);
            if (!xrtOwnershipScopeEnd(&mutation)) abort();
            return;
        }
        /* A running V2 call still owns its invocation reference; releasing
         * that borrowed reference would be a caller ownership violation. */
        if (generator->running) abort();
        if (control->cleared || (generator->done && !generator->frame && !generator->has_item)) {
            XL6_CodeLease* lease=generator->lease;
            if (generator->frame || generator->has_item || !generator->done) abort();
            if (xrtRefRelease(&control->references)!=0) abort();
            xrtFree(control);
            if (!xrtOwnershipScopeEnd(&mutation)) abort();
            xl6CodeLeaseRelease(lease);
            return;
        }
        /* Transfer the last released owner to the actual close invocation.
         * It remains retainable during finally; resurrection keeps a closed
         * control alive and the collector observes that new external owner. */
        if (!generator_begin_body(generator,&code,true)) abort();
        if (xrtRefRelease(&control->references)!=1) abort();
        if (!xrtOwnershipScopeEnd(&mutation)) abort();
        outcome=generator_close_active(generator);
        generator_end(generator,&code);
        if (!outcome.ok) xl6ErrorScopePropagateFailure(outcome);
        return;
    }
    if (!generator_begin(generator,&code,true)) {
        xl6ErrorScopePropagateFailure((xl6_error_result){false,xrtTakeError()}); return;
    }
    outcome=generator_close_active(generator); generator_dispose(generator);
    xl6CodeScopeLeave(&code); /* after every generated callback has returned */
    if (!outcome.ok) xl6ErrorScopePropagateFailure(outcome);
}

static void* frame_allocate_v3_body(size_t bytes,const XL6_ActivationCaptureLayoutV2* layout)
{
#ifdef XL6_GENERATOR_PRIVATE
    if(!generator_private_frame(layout,bytes)){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
#else
    if(!xl6ActivationCaptureRuntimeV2Get()->Validate(layout,bytes)){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
#endif
    void* data=frame_allocate_body(bytes);
    if(data)frame_header(data)->layoutV2=layout;
    return data;
}
static void* frame_allocate_v3(size_t bytes,const XL6_ActivationCaptureLayoutV2* layout)
{XL6_OWNERSHIP_RETURN(void*,frame_allocate_v3_body(bytes,layout));}
static void frame_release(void* data)
{
    XL6_GeneratorFrame* frame;if(!data)return;frame=frame_header(data);
    xrtownershipscope mutation={0};if(!xrtOwnershipMutationBegin(&mutation))abort();
    if(!frame_managed(frame)||frame->references<=0||(frame->active&&frame->references==1))abort();
    int32_t refs=xrtRefRelease(&frame->references);if(refs<0)abort();
    if(refs){if(!xrtOwnershipScopeEnd(&mutation))abort();return;}
    if(frame->owner||frame->payloadLive)abort();
    XL6_CodeLease* lease=frame->lease;xrtFree(frame);
    if(!xrtOwnershipScopeEnd(&mutation))abort();
    xl6CodeLeaseRelease(lease);
}
static void frame_discard(void* data)
{
    XL6_GeneratorFrame* frame;if(!data)return;frame=frame_header(data);
    XL6_CodeScope code={0};xl6_error_scope cleanup={0};xl6_error_result outcome;
    xrtownershipscope mutation={0};if(!xrtOwnershipMutationBegin(&mutation))abort();
    if(!frame_managed(frame)||frame->owner||frame->active||frame->cleared||frame->references<=0||!frame->payloadLive)abort();
    frame->active=true;xl6CodeScopeEnter(&code,frame->lease);
    if(!xrtOwnershipScopeEnd(&mutation))abort();
    if(!xl6ErrorScopeBeginCleanup(&cleanup,false))abort();
#ifdef XL6_GENERATOR_OWNED_FRAME
    const XL6_ActivationCaptureLayoutV2* layout=frame->layoutV2;
    /* The immutable layout was validated before allocation. Validate every
     * live flag before acting on any of them, including on partial launch. */
    for (size_t i=0;i<layout->cleanupCount;++i) {
        const XL6_ActivationCaptureSlotV2* slot=&layout->slots[layout->cleanup[i]];
        if (((unsigned char*)data)[slot->initialized]>1) {
            xrtSetErrorKind(XERR_ARGUMENT); xl6ErrorScopeCaptureFailure(&cleanup);
            goto finish_cleanup;
        }
    }
    for (size_t i=0;i<layout->cleanupCount;++i) {
        const XL6_ActivationCaptureSlotV2* slot=&layout->slots[layout->cleanup[i]];
        unsigned char* live=(unsigned char*)data+slot->initialized;
        if (!*live) continue;
        /* Validation already proved the kind for a single-policy frame. */
#define XL6_GENERATOR_SLOT_DATA ((char*)data+slot->value.value.offset)
#if (defined(XL6_GENERATOR_ERROR_FRAME) + defined(XL6_GENERATOR_FUTURE_FRAME) + defined(XL6_GENERATOR_STRING_FRAME)) == 1
#define XL6_GENERATOR_SLOT_IS(Kind) true
#else
#define XL6_GENERATOR_SLOT_IS(Kind) (slot->value.value.kind==(Kind))
#endif
#ifdef XL6_GENERATOR_ERROR_FRAME
        if (XL6_GENERATOR_SLOT_IS(XL6_CAPTURE_ERROR))
            XL6_CAPTURE_DROP_REFERENCE(XL6_GENERATOR_SLOT_DATA,live,xerror*,xrtErrorFree);
#endif
#ifdef XL6_GENERATOR_FUTURE_FRAME
        if (XL6_GENERATOR_SLOT_IS(XL6_CAPTURE_FUTURE))
            XL6_CAPTURE_DROP_REFERENCE(XL6_GENERATOR_SLOT_DATA,live,xfuture*,xrtFutureDestroy);
#endif
#ifdef XL6_GENERATOR_STRING_FRAME
        if (XL6_GENERATOR_SLOT_IS(XL6_CAPTURE_STRING))
            XL6_CAPTURE_DROP_STRING(XL6_GENERATOR_SLOT_DATA,live);
#endif
#undef XL6_GENERATOR_SLOT_IS
#undef XL6_GENERATOR_SLOT_DATA
        if (xrtGetError()) xl6ErrorScopeCaptureFailure(&cleanup);
    }
finish_cleanup:
#elif !defined(XL6_GENERATOR_PRIVATE)
    outcome=frame->layoutV2 ? (frame->graph ? xl6ActivationCaptureRuntimeV3Get() : xl6ActivationCaptureRuntimeV2Get())->Cleanup(frame->layoutV2,data,frame->bytes,(xl6_error_result){true,NULL}) :
        xl6ActivationCaptureRuntimeV1Get()->Cleanup(frame->layout,data,(xl6_error_result){true,NULL});
    if(!outcome.ok)xl6ErrorScopePropagateFailure(outcome);
#endif
    outcome=xl6ErrorScopeEnd(&cleanup);
    if(!xrtOwnershipMutationBegin(&mutation))abort();
    frame->payloadLive=false;frame->active=false;
    if(!xrtOwnershipScopeEnd(&mutation))abort();
    frame_release(data);xl6CodeScopeLeave(&code);
    if(!outcome.ok)xl6ErrorScopePropagateFailure(outcome);else xrtSetErrorTake(outcome.error);
}
static XL6_Generator* generator_create_v3(const XL6_CodeOwner* owner,void* frame,XL6_GeneratorResume resume,
    const XL6_CaptureLayoutV2* item)
{
    XL6_OWNERSHIP_RETURN(XL6_Generator*,generator_create_body(owner,frame,resume,NULL,item?item->bytes:0,NULL,NULL,NULL,NULL,item,false));
}
static inline bool control_hold(const void* data)
{
    GeneratorControl* control=control_header(data);
    return control->references>0&&control->references<INT32_MAX&&xrtRefRetain(&control->references)>0;
}
static inline XL6_Generator* generator_retain_body(XL6_Generator* generator)
{
    if(!generator)return NULL;
    GeneratorControl* control=control_header(generator);
    if(!control_managed(control)||control->cleared||!control_hold(generator)){xrtSetErrorKind(XERR_STATE);return NULL;}
    return generator;
}
static inline XL6_Generator* generator_retain(XL6_Generator* generator)
{XL6_OWNERSHIP_RETURN(XL6_Generator*,generator_retain_body(generator));}

#undef XL6_GENERATOR_PRIVATE
#undef XL6_GENERATOR_OWNED_FRAME
#undef XL6_GENERATOR_OWNED_ITEM
#endif
