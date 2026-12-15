#include "xl6_native_frame_graph.h"
#define XRT_MODULE_MEMORY
#define XRT_MODULE_ATOMIC
#include "src/common/xl6_xrt.h"
#include "src/api/xl_foreign_error.h"
#include "xl6_generator.h"
#include "xl6_ownership_scope.h"
#include <string.h>
#include "xl6_generator_control.h"

static const xrtownershipops frame_managed_ops, generator_managed_ops;
static bool frame_layout_valid(const XL6_GeneratorFrame* f)
{
    return f->layoutV2 ? !f->layout && (f->graph ? xl6ActivationCaptureRuntimeV3Get() : xl6ActivationCaptureRuntimeV2Get())->Validate(f->layoutV2,f->bytes) :
        xl6ActivationCaptureRuntimeV1Get()->Validate(f->layout,f->bytes);
}
static bool item_layout_valid(const GeneratorControl* c,size_t bytes)
{
    return c->itemLayoutV2 ? !c->itemLayout && (c->graph ? xl6CaptureRuntimeV3Get() : xl6CaptureRuntimeV2Get())->Validate(c->itemLayoutV2,bytes) :
        xl6CaptureRuntimeV1Get()->Validate(c->itemLayout,bytes);
}
static void* frame_allocate(size_t size)
{ XL6_OWNERSHIP_RETURN(void*,frame_allocate_body(size)); }
static void frame_free_body(void* data)
{
    if (!data) return;
    if (frame_header(data)->owner || frame_managed(frame_header(data))) abort();
    xrtFree(frame_header(data));
}
static void frame_free(void* data)
{ XL6_OWNERSHIP_RETURN_VOID(frame_free_body(data)); }
static bool generator_count(const void* data,size_t* count)
{
    const XL6_Generator* generator=data;
    if (!generator || !count || generator->running) return false;
    const GeneratorControl* control=control_header(generator);
    if(control_managed(control)){
        if(control->references<=0||control->cleared)return false;
        *count=(size_t)control->references;return true;
    }
    *count=1; return true;
}
static bool frame_count(const void* data,size_t* count)
{
    const XL6_GeneratorFrame* frame=data;
    if(frame&&frame_managed(frame)){
        if(!count||frame->references<=0||!frame->published||frame->active||frame->cleared||
            (frame->owner&&frame->owner->running))return false;
        *count=(size_t)frame->references;return true;
    }
    if (!frame || !count || !frame->owner || frame->owner->frame!=frame->data || frame->owner->running) return false;
    *count=1; return true;
}
static bool frame_trace(const void* data,xrtownershipvisitor visit,void* context)
{
    const XL6_GeneratorFrame* frame=data; size_t count;
    if(!visit||!frame_count(data,&count))return false;
    if(frame_managed(frame))return (!frame->lease||visit(xl6CodeLeaseOwnership(frame->lease),context))&&
        (!frame->payloadLive||(frame->layoutV2 ?
            (frame->graph ? xl6ActivationCaptureRuntimeV3Get() : xl6ActivationCaptureRuntimeV2Get())->Trace(frame->layoutV2,frame->data,frame->bytes,visit,context) :
            xl6ActivationCaptureRuntimeV1Get()->Trace(frame->layout,frame->data,visit,context)));
    return frame->trace&&frame->trace(frame->data,visit,context);
}
static const xrtownershipops frame_ops={frame_count,frame_trace};
static const xrtownershipops frame_managed_ops={frame_count,frame_trace};
static bool generator_trace(const void* data,xrtownershipvisitor visit,void* context)
{
    const XL6_Generator* generator=data; size_t count;
    if (!visit || !generator_count(data,&count)) return false;
    if (generator->lease && !visit(xl6CodeLeaseOwnership(generator->lease),context)) return false;
    if (generator->frame){const XL6_GeneratorFrame* frame=frame_header(generator->frame);
        if(!visit((xrtownershipref){frame,frame_managed(frame)?&frame_managed_ops:&frame_ops},context))return false;}
    const GeneratorControl* control=control_header(generator);
    if(control->itemLayoutV2)return !generator->has_item||(control->graph ? xl6CaptureRuntimeV3Get() : xl6CaptureRuntimeV2Get())->Trace(control->itemLayoutV2,generator->item,generator->item_size,visit,context);
    if(control->itemLayout)return !generator->has_item||xl6CaptureRuntimeV1Get()->Trace(control->itemLayout,generator->item,visit,context);
    return !generator->has_item || (generator->item_trace && generator->item_trace(generator->item,visit,context));
}
static const xrtownershipops generator_ops={generator_count,generator_trace};
static const xrtownershipops generator_managed_ops={generator_count,generator_trace};
static xrtownershipref generator_ownership(const XL6_Generator* generator)
{ return (xrtownershipref){generator,generator ? (control_managed(control_header(generator))?&generator_managed_ops:&generator_ops) : NULL}; }
static XL6_Generator* generator_create(const XL6_CodeOwner* owner,void* data,XL6_GeneratorResume resume,
    XL6_GeneratorFree drop,size_t size,XL6_GeneratorFree item_drop,XL6_CodeContextTrace trace,XL6_CodeContextTrace item_trace)
{ XL6_OWNERSHIP_RETURN(XL6_Generator*,generator_create_body(owner,data,resume,drop,size,item_drop,trace,item_trace,NULL,NULL,false)); }

static bool item_owned(const XL6_Generator* generator)
{
    const XL6_CaptureLayoutV2* v2=control_header(generator)->itemLayoutV2;
    if(v2)return v2->slots[0].value.kind!=XL6_CAPTURE_TRIVIAL;
    const XL6_CaptureLayoutV1* layout=control_header(generator)->itemLayout;
    return layout?layout->slots[0].kind!=XL6_CAPTURE_TRIVIAL:generator->item_free!=NULL;
}
static void item_release(XL6_Generator* generator)
{
    const XL6_CaptureLayoutV2* v2=control_header(generator)->itemLayoutV2;
    if(v2){
        xl6_error_result r=(control_header(generator)->graph ? xl6CaptureRuntimeV3Get() : xl6CaptureRuntimeV2Get())->Cleanup(v2,generator->item,generator->item_size,(xl6_error_result){true,NULL});
        if(!r.ok)xl6ErrorScopePropagateFailure(r);
        return;
    }
    const XL6_CaptureLayoutV1* layout=control_header(generator)->itemLayout;
    if(layout)xl6CaptureRuntimeV1Get()->Cleanup(layout,generator->item);
    else if(generator->item_free)generator->item_free(generator->item);
}
const XL6_GeneratorRuntimeV1* xl6GeneratorRuntimeV1Get(void)
{
    static const XL6_GeneratorRuntimeV1 api={frame_allocate,frame_free,generator_create,generator_ownership,
        generator_next,generator_item_get,generator_close,generator_destroy,generator_put,generator_state,generator_finish};
    return &api;
}

static void* frame_allocate_v2_body(size_t bytes,const XL6_ActivationCaptureLayoutV1* layout)
{
    if(!xl6ActivationCaptureRuntimeV1Get()->Validate(layout,bytes)){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    void* data=frame_allocate_body(bytes);
    if(data)frame_header(data)->layout=layout;
    return data;
}
static void* frame_allocate_v2(size_t bytes,const XL6_ActivationCaptureLayoutV1* layout)
{XL6_OWNERSHIP_RETURN(void*,frame_allocate_v2_body(bytes,layout));}
static XL6_Generator* generator_create_v2(const XL6_CodeOwner* owner,void* frame,XL6_GeneratorResume resume,
    const XL6_CaptureLayoutV1* item)
{
    XL6_OWNERSHIP_RETURN(XL6_Generator*,generator_create_body(owner,frame,resume,NULL,item?item->bytes:0,NULL,NULL,NULL,item,NULL,false));
}
static bool frame_hold(const void* data)
{
    XL6_GeneratorFrame* frame=(XL6_GeneratorFrame*)data;
    return frame->references>0&&frame->references<INT32_MAX&&xrtRefRetain(&frame->references)>0;
}
static void* frame_retain_body(void* data)
{
    if(!data)return NULL;
    XL6_GeneratorFrame* frame=frame_header(data);
    if(!frame_managed(frame)||!frame->published||frame->cleared||!frame_hold(frame)){xrtSetErrorKind(XERR_STATE);return NULL;}
    return data;
}
static void* frame_retain(void* data){XL6_OWNERSHIP_RETURN(void*,frame_retain_body(data));}
static xrtownershipref frame_ownership(const void* data)
{
    if(!data)return (xrtownershipref){0};
    const XL6_GeneratorFrame* frame=frame_header(data);
    return (xrtownershipref){frame,frame_managed(frame)?&frame_managed_ops:&frame_ops};
}
const XL6_GeneratorRuntimeV2* xl6GeneratorRuntimeV2Get(void)
{
    static const XL6_GeneratorRuntimeV2 api={frame_allocate_v2,frame_discard,generator_create_v2,
        generator_retain,frame_retain,frame_release,frame_ownership};return &api;
}
const XL6_GeneratorRuntimeV3* xl6GeneratorRuntimeV3Get(void)
{
    static const XL6_GeneratorRuntimeV3 api={frame_allocate_v3,frame_discard,generator_create_v3,
        generator_retain,frame_retain,frame_release,frame_ownership};return &api;
}
static void control_drop(const void* data){generator_destroy((XL6_Generator*)data);}
static void frame_drop(const void* data){frame_release(((XL6_GeneratorFrame*)data)->data);}
static bool control_claim(const void* data,const void* token)
{
    XL6_Generator* generator=(XL6_Generator*)data;GeneratorControl* control=control_header(generator);
    if(!token||control->cleared||generator->running||(control->claim&&control->claim!=token))return false;
    control->claim=token;return true;
}
static void control_restore(const void* data,const void* token)
{
    GeneratorControl* control=control_header(data);
    if(!token||control->claim!=token||control->cleared)abort();
    control->claim=NULL;
}
static bool control_ready(const void* data)
{
    const XL6_Generator* generator=data;
    return !generator->running&&generator->done&&!generator->frame&&!generator->has_item;
}
static xrtownershipprepareresult control_prepare(const void* data,const void* token)
{
    XL6_Generator* generator=(XL6_Generator*)data;GeneratorControl* control=control_header(generator);
    xrtownershipscope mutation={0};XL6_CodeScope code={0};
    if(!xrtOwnershipMutationBegin(&mutation))abort();
    if(!token||control->claim!=token||control->cleared)abort();
    if(generator->running){if(!xrtOwnershipScopeEnd(&mutation))abort();return XRT_OWNERSHIP_PREPARE_BUSY;}
    if(control_ready(data)){if(!xrtOwnershipScopeEnd(&mutation))abort();return XRT_OWNERSHIP_PREPARE_READY;}
    if(!generator_begin_body(generator,&code,true))abort();
    if(!xrtOwnershipScopeEnd(&mutation))abort();
    xl6_error_result outcome=generator_close_active(generator);generator_end(generator,&code);
    if(!outcome.ok){xrtSetErrorTake(outcome.error);return XRT_OWNERSHIP_PREPARE_FAILED;}
    return XRT_OWNERSHIP_PREPARE_READY;
}
static void control_clear(const void* data,const void* token)
{
    GeneratorControl* control=control_header(data);
    if(!token||control->claim!=token||control->cleared||!control_ready(data))abort();
    control->cleared=true; /* Physical lease remains until the final real Drop. */
}
static bool frame_claim(const void* data,const void* token)
{
    XL6_GeneratorFrame* frame=(XL6_GeneratorFrame*)data;
    if(!token||frame->cleared||frame->active||(frame->owner&&frame->owner->running)||(frame->claim&&frame->claim!=token))return false;
    frame->claim=token;return true;
}
static void frame_restore(const void* data,const void* token)
{
    XL6_GeneratorFrame* frame=(XL6_GeneratorFrame*)data;
    if(!token||frame->claim!=token||frame->cleared)abort();
    frame->claim=NULL;
}
static bool frame_ready(const void* data)
{
    const XL6_GeneratorFrame* frame=data;
    return !frame->owner&&!frame->active&&!frame->payloadLive;
}
static xrtownershipprepareresult frame_prepare(const void* data,const void* token)
{
    const XL6_GeneratorFrame* frame=data;xrtownershipscope mutation={0};
    if(!xrtOwnershipMutationBegin(&mutation))abort();
    if(!token||frame->claim!=token||frame->cleared)abort();
    bool ready=frame_ready(data);
    if(!xrtOwnershipScopeEnd(&mutation))abort();
    /* Only the owning control's normal close may run this payload's duties. */
    return ready?XRT_OWNERSHIP_PREPARE_READY:XRT_OWNERSHIP_PREPARE_BUSY;
}
static void frame_clear(const void* data,const void* token)
{
    XL6_GeneratorFrame* frame=(XL6_GeneratorFrame*)data;
    if(!token||frame->claim!=token||frame->cleared||!frame_ready(data))abort();
    frame->cleared=true;
}
const xrtownershipadapterv1* xl6GeneratorOwnershipAdapterV1(xrtownershipref ref,const xrtownershippreparationv1** preparation)
{
    static const xrtownershipadapterv1 control={sizeof(control),control_hold,control_drop,control_claim,control_restore,NULL,control_clear,NULL};
    static const xrtownershippreparationv1 controlPreparation={sizeof(controlPreparation),&control,control_ready,control_prepare};
    static const xrtownershipadapterv1 frame={sizeof(frame),frame_hold,frame_drop,frame_claim,frame_restore,NULL,frame_clear,NULL};
    static const xrtownershippreparationv1 framePreparation={sizeof(framePreparation),&frame,frame_ready,frame_prepare};
    size_t count;if(!preparation||!ref.Data)return NULL;
    if(ref.Ops==&generator_managed_ops){
        const GeneratorControl* header=control_header(ref.Data);
        if(!generator_count(ref.Data,&count)||!item_layout_valid(header,((const XL6_Generator*)ref.Data)->item_size))return NULL;
        *preparation=&controlPreparation;return &control;
    }
    if(ref.Ops==&frame_managed_ops){
        const XL6_GeneratorFrame* header=ref.Data;
        if(!frame_count(ref.Data,&count)||!frame_layout_valid(header))return NULL;
        *preparation=&framePreparation;return &frame;
    }
    return NULL;
}

void* xl6GeneratorFrameAllocateGraphV1(size_t bytes,const XL6_ActivationCaptureLayoutV2* layout)
{
    if(!xl6ActivationCaptureRuntimeV3Get()->Validate(layout,bytes)){xrtSetErrorKind(XERR_ARGUMENT);return NULL;}
    xrtownershipscope mutation={0};if(!xrtOwnershipMutationBegin(&mutation))return NULL;
    void* data=frame_allocate_body(bytes);
    if(data){frame_header(data)->layoutV2=layout;frame_header(data)->graph=true;}
    if(!xrtOwnershipScopeEnd(&mutation))abort();
    return data;
}
XL6_Generator* xl6GeneratorCreateGraphV1(const XL6_CodeOwner* owner,void* frame,XL6_GeneratorResume resume,const XL6_CaptureLayoutV2* item)
{XL6_OWNERSHIP_RETURN(XL6_Generator*,generator_create_body(owner,frame,resume,NULL,item?item->bytes:0,NULL,NULL,NULL,NULL,item,true));}
