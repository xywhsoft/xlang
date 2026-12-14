/* Independent Desktop Duplication backend. Minimal COM layouts and the
 * staging/readback sequence are adapted from release/win_x64/extlibs/op/
 * op_dxgi_defs.h and op_native.c. No OP runtime dependency. Unlike OP, output
 * selection is explicit and timeout never returns an already published frame. */
#include "../include/xbot_win_dxgi.h"
#include "xrt.h"
#include <stdint.h>
#include <string.h>
#include <stddef.h>

typedef struct { unsigned long a; unsigned short b,c; unsigned char d[8]; } G;
static const G iid_factory = {0x770aae78,0xf26f,0x4dba,{0xa8,0x29,0x25,0x3c,0x83,0xd1,0xb3,0x87}};
static const G iid_output1 = {0x00cddea8,0x939b,0x4b83,{0xa3,0x40,0xa6,0x85,0x22,0x66,0x66,0xcc}};
static const G iid_texture = {0x6f15aaf2,0xd208,0x4e89,{0x9a,0xb4,0x48,0x95,0x35,0xd3,0x4f,0x9c}};
typedef struct U U; typedef struct Factory Factory; typedef struct Adapter Adapter;
typedef struct Output Output; typedef struct Output1 Output1; typedef struct Dup Dup;
typedef struct Device Device; typedef struct Context Context; typedef struct Texture Texture;
typedef struct Resource Resource;
#define BASE(T) HRESULT (WINAPI *qi)(T*,const G*,void**); ULONG (WINAPI *add)(T*); ULONG (WINAPI *release)(T*)
typedef struct { BASE(U); } UV; struct U { const UV *v; };
typedef struct { BASE(Factory); void *p[9]; HRESULT (WINAPI *enumerate)(Factory*,unsigned int,Adapter**); } FV; struct Factory { const FV *v; };
typedef struct { BASE(Adapter); void *p[4]; HRESULT (WINAPI *enumerate)(Adapter*,unsigned int,Output**); } AV; struct Adapter { const AV *v; };
typedef struct { WCHAR name[32]; RECT rect; BOOL attached; unsigned int rotation; HMONITOR monitor; } OutputDesc;
typedef struct { BASE(Output); void *p[4]; HRESULT (WINAPI *desc)(Output*,OutputDesc*); } OV; struct Output { const OV *v; };
typedef struct { BASE(Output1); void *p[19]; HRESULT (WINAPI *duplicate)(Output1*,U*,Dup**); } O1V; struct Output1 { const O1V *v; };
typedef struct { long long present, mouse; unsigned int accumulated; int coalesced, protected_content; struct { POINT position; int visible; } pointer; unsigned int metadata, shape; } FrameInfo;
typedef struct { BASE(Dup); void *p[5]; HRESULT (WINAPI *acquire)(Dup*,unsigned int,FrameInfo*,Resource**); void *q[5]; HRESULT (WINAPI *end)(Dup*); } DV; struct Dup { const DV *v; };
typedef struct { unsigned int width,height,mips,array,format; struct { unsigned int count,quality; } sample; unsigned int usage,bind,cpu,misc; } TexDesc;
typedef struct { BASE(Texture); void *p[7]; void (WINAPI *desc)(Texture*,TexDesc*); } TV; struct Texture { const TV *v; };
typedef struct { BASE(Resource); } RV; struct Resource { const RV *v; };
typedef struct { void *data; unsigned int pitch, depth; } Mapped;
typedef struct { unsigned int left,top,front,right,bottom,back; } Box;
typedef struct { BASE(Context); void *p[11]; HRESULT (WINAPI *map)(Context*,void*,unsigned int,unsigned int,unsigned int,Mapped*); void (WINAPI *unmap)(Context*,void*,unsigned int); void *q[30]; void (WINAPI *copy_region)(Context*,void*,unsigned int,unsigned int,unsigned int,unsigned int,void*,unsigned int,const Box*); void *r[64]; void (WINAPI *flush)(Context*); } CV; struct Context { const CV *v; };
typedef struct { BASE(Device); void *p[2]; HRESULT (WINAPI *texture)(Device*,const TexDesc*,const void*,Texture**); void *q[33]; HRESULT (WINAPI *removed)(Device*); } DevV; struct Device { const DevV *v; };
typedef char check_frame[(sizeof(FrameInfo)==48)?1:-1];
typedef char check_copy[(offsetof(CV,copy_region)/sizeof(void*)==46)?1:-1];
typedef char check_flush[(offsetof(CV,flush)/sizeof(void*)==111)?1:-1];
typedef char check_removed[(offsetof(DevV,removed)/sizeof(void*)==39)?1:-1];
typedef char check_duplicate[(offsetof(O1V,duplicate)/sizeof(void*)==22)?1:-1];
typedef char check_factory[(offsetof(FV,enumerate)/sizeof(void*)==12)?1:-1];
#define RELEASE(p) do { if (p) { ((U*)(p))->v->release((U*)(p)); (p)=NULL; } } while (0)
#define LOST ((unsigned long)0x887a0026u)
#define TIMEOUT ((unsigned long)0x887a0027u)
#define STILL ((unsigned long)0x887a000au)
struct xbot_dxgi { unsigned int adapter,output; HMODULE dxgi,d3d; Device *dev; Context *ctx; Dup *dup; Texture *stage; unsigned int stage_width,stage_height; int pending; RECT pending_roi; RECT bounds; };
typedef HRESULT (WINAPI *CreateFactory)(const G*,void**);
typedef HRESULT (WINAPI *CreateDevice)(Adapter*,unsigned int,HMODULE,unsigned int,const unsigned int*,unsigned int,unsigned int,Device**,unsigned int*,Context**);
static xbot_dxgi_status result(xbot_dxgi_error *e,xbot_dxgi_status s,HRESULT h) { if(e){e->code=s;e->hresult=(long)h;} return s; }
static void cleanup(xbot_dxgi *c) { c->pending=0; RELEASE(c->stage); c->stage_width=c->stage_height=0; RELEASE(c->dup); RELEASE(c->ctx); RELEASE(c->dev); if(c->d3d) FreeLibrary(c->d3d); if(c->dxgi) FreeLibrary(c->dxgi); c->d3d=NULL; c->dxgi=NULL; memset(&c->bounds,0,sizeof(c->bounds)); }
static xbot_dxgi_status fail(xbot_dxgi *c,xbot_dxgi_error *e,HRESULT h) { if((unsigned long)h==LOST) { cleanup(c); return result(e,XBOT_DXGI_ACCESS_LOST,h); } return result(e,XBOT_DXGI_SYSTEM,h); }

xbot_dxgi_status xbot_dxgi_reset(xbot_dxgi *c,xbot_dxgi_error *e) {
    Factory *f=NULL; Adapter *a=NULL; Output *o=NULL; Output1 *o1=NULL;
    OutputDesc d; HRESULT h=E_FAIL; CreateFactory cf; CreateDevice cd;
    xbot_dxgi_status s=XBOT_DXGI_SYSTEM;
    if(!c) return result(e,XBOT_DXGI_ARGUMENT,0);
    cleanup(c); memset(&d,0,sizeof(d));
    c->dxgi=LoadLibraryW(L"dxgi.dll"); c->d3d=LoadLibraryW(L"d3d11.dll");
    if(!c->dxgi || !c->d3d) goto done;
    cf=(CreateFactory)(void*)GetProcAddress(c->dxgi,"CreateDXGIFactory1");
    cd=(CreateDevice)(void*)GetProcAddress(c->d3d,"D3D11CreateDevice");
    if(!cf || !cd) goto done;
    h=cf(&iid_factory,(void**)&f); if(h!=S_OK||!f) goto done;
    h=f->v->enumerate(f,c->adapter,&a); if(h!=S_OK||!a) goto done;
    h=a->v->enumerate(a,c->output,&o); if(h!=S_OK||!o) goto done;
    h=o->v->desc(o,&d); if(h!=S_OK) goto done;
    if(!d.attached || d.rect.right<=d.rect.left || d.rect.bottom<=d.rect.top || d.rotation!=1) { s=XBOT_DXGI_UNSUPPORTED; goto done; }
    h=cd(a,0,NULL,0,NULL,0,7,&c->dev,NULL,&c->ctx); if(h!=S_OK||!c->dev||!c->ctx) goto done;
    h=o->v->qi(o,&iid_output1,(void**)&o1); if(h!=S_OK||!o1) goto done;
    h=o1->v->duplicate(o1,(U*)c->dev,&c->dup); if(h!=S_OK||!c->dup) goto done;
    c->bounds=d.rect; s=XBOT_DXGI_OK;
done:
    RELEASE(o1); RELEASE(o); RELEASE(a); RELEASE(f);
    if(s!=XBOT_DXGI_OK) { cleanup(c); if((unsigned long)h==LOST) s=XBOT_DXGI_ACCESS_LOST; else if(s==XBOT_DXGI_SYSTEM && SUCCEEDED(h)) h=E_FAIL; }
    return result(e,s,h);
}
xbot_dxgi_status xbot_dxgi_open(unsigned int a,unsigned int o,xbot_dxgi **out,xbot_dxgi_error *e) {
    xbot_dxgi *c; xbot_dxgi_status s;
    if(!out) return result(e,XBOT_DXGI_ARGUMENT,0);
    *out=NULL;
    c=(xbot_dxgi*)xrtCalloc(1,sizeof(*c)); if(!c) return result(e,XBOT_DXGI_MEMORY,0);
    c->adapter=a; c->output=o; s=xbot_dxgi_reset(c,e);
    if(s!=XBOT_DXGI_OK) { xrtFree(c); return s; } *out=c; return s;
}
void xbot_dxgi_close(xbot_dxgi *c) { if(c) { cleanup(c); xrtFree(c); } }
xbot_dxgi_status xbot_dxgi_bounds(xbot_dxgi *c,RECT *r,xbot_dxgi_error *e) {
    if(!c||!r) return result(e,XBOT_DXGI_ARGUMENT,0);
    if(!c->dup) return result(e,XBOT_DXGI_ACCESS_LOST,0);
    *r=c->bounds; return result(e,XBOT_DXGI_OK,0);
}
xbot_dxgi_status xbot_dxgi_capture(xbot_dxgi *c,RECT roi,unsigned int timeout,void *pixels,size_t size,size_t stride,xbot_dxgi_error *e) {
    Resource *res=NULL; Texture *src=NULL; FrameInfo fi; TexDesc td,sd; Mapped m; Box box;
    HRESULT h=S_OK, end=S_OK; xbot_dxgi_status s=XBOT_DXGI_SYSTEM;
    size_t w,ht,row,need,x,y; int acquired=0,mapped=0; int64_t wi,he; DWORD start;
    if(!c||!pixels||timeout>1000) return result(e,XBOT_DXGI_ARGUMENT,0);
    if(!c->dup) return result(e,XBOT_DXGI_ACCESS_LOST,0);
    if(!c->ctx || !c->dev || (c->pending && !c->stage)) return result(e,XBOT_DXGI_SYSTEM,E_FAIL);
    wi=(int64_t)roi.right-roi.left; he=(int64_t)roi.bottom-roi.top;
    if(wi<=0||he<=0||roi.left<c->bounds.left||roi.top<c->bounds.top||roi.right>c->bounds.right||roi.bottom>c->bounds.bottom) return result(e,XBOT_DXGI_BOUNDS,0);
    if((uint64_t)wi>SIZE_MAX/4 || (uint64_t)he>SIZE_MAX || (uint64_t)wi>UINT32_MAX || (uint64_t)he>UINT32_MAX) return result(e,XBOT_DXGI_BUFFER,0);
    w=(size_t)wi; ht=(size_t)he; row=w*4;
    if(stride<row || (ht-1 && stride>(SIZE_MAX-row)/(ht-1))) return result(e,XBOT_DXGI_BUFFER,0);
    need=(ht-1)*stride+row;
    if(size<need || !xrtMemRangeValid(pixels,need) || ht>SIZE_MAX/row) return result(e,XBOT_DXGI_BUFFER,0);
    /* A pending GPU copy belongs to exactly one ROI; never silently substitute it. */
    if(c->pending && (roi.left!=c->pending_roi.left || roi.top!=c->pending_roi.top || roi.right!=c->pending_roi.right || roi.bottom!=c->pending_roi.bottom)) return result(e,XBOT_DXGI_BUSY,(HRESULT)STILL);
    start=GetTickCount();
    if(!c->pending) {
        memset(&fi,0,sizeof(fi)); h=c->dup->v->acquire(c->dup,timeout,&fi,&res);
        if(h!=S_OK) { s=(unsigned long)h==TIMEOUT?XBOT_DXGI_TIMEOUT:XBOT_DXGI_SYSTEM; goto done; }
        acquired=1; if(!res) { h=E_FAIL; goto done; }
        h=res->v->qi(res,&iid_texture,(void**)&src); if(h!=S_OK||!src) { if(SUCCEEDED(h)) h=E_FAIL; goto done; }
        memset(&td,0,sizeof(td)); src->v->desc(src,&td);
        if(td.format!=87 || td.width!=(uint64_t)((int64_t)c->bounds.right-c->bounds.left) || td.height!=(uint64_t)((int64_t)c->bounds.bottom-c->bounds.top) || td.mips!=1 || td.array!=1 || td.sample.count!=1) { s=XBOT_DXGI_UNSUPPORTED; h=E_FAIL; goto done; }
        if(!c->stage || c->stage_width!=w || c->stage_height!=ht) {
            RELEASE(c->stage); c->stage_width=c->stage_height=0;
            memset(&sd,0,sizeof(sd)); sd.width=(unsigned int)w; sd.height=(unsigned int)ht; sd.mips=1; sd.array=1; sd.format=87; sd.sample.count=1; sd.usage=3; sd.cpu=0x20000;
            h=c->dev->v->texture(c->dev,&sd,NULL,&c->stage); if(h!=S_OK||!c->stage) { RELEASE(c->stage); if(SUCCEEDED(h)) h=E_FAIL; goto done; }
            c->stage_width=(unsigned int)w; c->stage_height=(unsigned int)ht;
        }
        box.left=(unsigned int)((int64_t)roi.left-c->bounds.left); box.top=(unsigned int)((int64_t)roi.top-c->bounds.top); box.front=0;
        box.right=box.left+(unsigned int)w; box.bottom=box.top+(unsigned int)ht; box.back=1;
        c->ctx->v->copy_region(c->ctx,c->stage,0,0,0,0,src,0,&box);
        /* DO_NOT_WAIT alone may not submit a queued copy on an idle desktop. */
        c->ctx->v->flush(c->ctx);
        RELEASE(src); RELEASE(res);
        end=c->dup->v->end(c->dup); acquired=0;
        if(end!=S_OK) { h=SUCCEEDED(end)?E_FAIL:end; cleanup(c); goto done; }
        c->pending=1; c->pending_roi=roi;
    }
    memset(&m,0,sizeof(m));
    do {
        h=c->ctx->v->map(c->ctx,c->stage,0,1,0x100000,&m);
        if((unsigned long)h!=STILL) break;
        if((DWORD)(GetTickCount()-start)>=timeout) break;
        Sleep(1);
    } while(1);
    if(h!=S_OK) { if((unsigned long)h==STILL) s=XBOT_DXGI_BUSY; else { c->pending=0; if(SUCCEEDED(h)) h=E_FAIL; } goto done; }
    mapped=1; c->pending=0;
    h=c->dev->v->removed(c->dev); if(h!=S_OK) { if(SUCCEEDED(h)) h=E_FAIL; goto done; }
    if(!m.data || (uint64_t)m.pitch < (uint64_t)row || ht>SIZE_MAX/m.pitch || !xrtMemRangeValid(m.data,(ht-1)*(size_t)m.pitch+row)) { h=E_FAIL; goto done; }
    /* All fallible operations and source-range checks are complete. Converting
     * directly into the destination avoids an allocation and a full extra copy
     * on every frame while preserving the untouched-on-error contract. */
    for(y=0;y<ht;y++) { const unsigned char *p=(const unsigned char*)m.data+y*(size_t)m.pitch; unsigned char *q=(unsigned char*)pixels+y*stride;
        for(x=0;x<w;x++) { q[x*4]=p[x*4+2]; q[x*4+1]=p[x*4+1]; q[x*4+2]=p[x*4]; q[x*4+3]=255; }
    }
    s=XBOT_DXGI_OK;
done:
    if(mapped) c->ctx->v->unmap(c->ctx,c->stage,0);
    RELEASE(src); RELEASE(res);
    if(acquired) { end=c->dup->v->end(c->dup); if(end!=S_OK) {
        if((unsigned long)h!=LOST) h=SUCCEEDED(end)?E_FAIL:end;
        s=XBOT_DXGI_SYSTEM; cleanup(c);
    } }
    if((unsigned long)h==LOST) s=fail(c,e,h);
    else if(s==XBOT_DXGI_OK) result(e,s,0);
    else { if(s==XBOT_DXGI_SYSTEM && SUCCEEDED(h)) h=E_FAIL; result(e,s,h); }
    return s;
}
