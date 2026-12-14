/* Synthetic COM state tests. --controlled uses only a test-owned window ROI;
 * captured bytes are compared in memory and are never printed or saved. */
#ifdef XBOT_TEST_XRT_IMPLEMENTATION
#define XRT_IMPLEMENTATION
#endif
#include "xrt.h"
#define CINTERFACE
#include <d3d11.h>
#include <dxgi1_2.h>
#include "../native/xbot_win_dxgi.c"
#include <stdio.h>
#define ABI(T,field,SDK,sdkfield) _Static_assert(offsetof(T,field)==offsetof(SDK,sdkfield), "COM slot " #field)
ABI(FV,enumerate,IDXGIFactory1Vtbl,EnumAdapters1);
ABI(AV,enumerate,IDXGIAdapterVtbl,EnumOutputs);
ABI(OV,desc,IDXGIOutputVtbl,GetDesc);
ABI(O1V,duplicate,IDXGIOutput1Vtbl,DuplicateOutput);
ABI(DV,acquire,IDXGIOutputDuplicationVtbl,AcquireNextFrame);
ABI(DV,end,IDXGIOutputDuplicationVtbl,ReleaseFrame);
ABI(TV,desc,ID3D11Texture2DVtbl,GetDesc);
ABI(DevV,texture,ID3D11DeviceVtbl,CreateTexture2D);
ABI(DevV,removed,ID3D11DeviceVtbl,GetDeviceRemovedReason);
ABI(CV,map,ID3D11DeviceContextVtbl,Map);
ABI(CV,unmap,ID3D11DeviceContextVtbl,Unmap);
ABI(CV,copy_region,ID3D11DeviceContextVtbl,CopySubresourceRegion);
ABI(CV,flush,ID3D11DeviceContextVtbl,Flush);
_Static_assert(sizeof(FrameInfo)==sizeof(DXGI_OUTDUPL_FRAME_INFO),"frame size");
_Static_assert(offsetof(FrameInfo,pointer)==offsetof(DXGI_OUTDUPL_FRAME_INFO,PointerPosition),"frame pointer");
_Static_assert(offsetof(FrameInfo,metadata)==offsetof(DXGI_OUTDUPL_FRAME_INFO,TotalMetadataBufferSize),"frame metadata");
_Static_assert(sizeof(TexDesc)==sizeof(D3D11_TEXTURE2D_DESC),"texture desc");
_Static_assert(sizeof(OutputDesc)==sizeof(DXGI_OUTPUT_DESC),"output desc");
_Static_assert(sizeof(Mapped)==sizeof(D3D11_MAPPED_SUBRESOURCE),"map desc");
_Static_assert(sizeof(Box)==sizeof(D3D11_BOX),"box");
_Static_assert(sizeof(G)==sizeof(GUID),"guid");
_Static_assert(offsetof(OutputDesc,rect)==offsetof(DXGI_OUTPUT_DESC,DesktopCoordinates),"output rect");
_Static_assert(offsetof(OutputDesc,monitor)==offsetof(DXGI_OUTPUT_DESC,Monitor),"output monitor");
_Static_assert(offsetof(TexDesc,cpu)==offsetof(D3D11_TEXTURE2D_DESC,CPUAccessFlags),"texture flags");
_Static_assert(offsetof(Mapped,pitch)==offsetof(D3D11_MAPPED_SUBRESOURCE,RowPitch),"map pitch");
#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while(0)
static HRESULT acquisition, map_result, end_result, query_result, texture_result, removed_result;
static int ends,maps,unmaps,releases,acquires,creates,copies,flushes, null_resource,null_texture,null_stage,bad_pitch,null_data,busy_count;
static unsigned int width=2,height=2,format=87; static Box last_box; static unsigned char stage_data[32];
static const unsigned char source[16]={3,2,1,7,6,5,4,8,9,8,7,9,12,11,10,10};
static Texture source_tex,stage_tex; static Resource resource; static Dup fake_dup; static Device device; static Context context;
static ULONG WINAPI rel(U *u) { (void)u; releases++; return 1; }
static HRESULT WINAPI query(Resource *r,const G *g,void **out) { (void)r;(void)g;*out=null_texture?NULL:&source_tex; return query_result; }
static void WINAPI texdesc(Texture *t,TexDesc *d) { (void)t;memset(d,0,sizeof(*d)); d->width=width;d->height=height;d->mips=1;d->array=1;d->format=format;d->sample.count=1; }
static HRESULT WINAPI acquire(Dup *d,unsigned int timeout,FrameInfo *fi,Resource **r) { (void)d;(void)timeout;(void)fi; acquires++; if(acquisition==0 && !null_resource) *r=&resource; return acquisition; }
static HRESULT WINAPI end(Dup *d) { (void)d;ends++;return end_result; }
static HRESULT WINAPI texture(Device *d,const TexDesc *td,const void *initial,Texture **t) { (void)d;(void)initial; creates++; if(td->usage!=3||td->cpu!=0x20000||td->width>2||td->height>2) return E_FAIL; *t=null_stage?NULL:&stage_tex;return texture_result; }
static void WINAPI copy_region(Context *c,void *a,unsigned int as,unsigned int x,unsigned int y,unsigned int z,void *b,unsigned int bs,const Box *box) { unsigned int i,j; (void)c;(void)a;(void)b;(void)as;(void)bs;(void)x;(void)y;(void)z; copies++;last_box=*box; memset(stage_data,0,sizeof(stage_data)); for(i=box->top;i<box->bottom;i++) for(j=box->left;j<box->right;j++) memcpy(stage_data+(i-box->top)*12+(j-box->left)*4,source+i*8+j*4,4); }
static void WINAPI flush(Context *c) { (void)c;flushes++; }
static HRESULT WINAPI map(Context *c,void *t,unsigned int sub,unsigned int type,unsigned int flags,Mapped *m) { (void)c;(void)t;(void)sub;(void)type;(void)flags; maps++;m->data=null_data?NULL:stage_data;m->pitch=bad_pitch?1:12; if(busy_count>0) { busy_count--; return (HRESULT)STILL; } return map_result; }
static void WINAPI unmap(Context *c,void *t,unsigned int sub) { (void)c;(void)t;(void)sub;unmaps++; }
static const RV rv={.qi=query,.release=(ULONG (WINAPI *)(Resource*))rel};
static const TV tv={.release=(ULONG (WINAPI *)(Texture*))rel,.desc=texdesc};
static const DV dv={.release=(ULONG (WINAPI *)(Dup*))rel,.acquire=acquire,.end=end};
static HRESULT WINAPI removed(Device *d) { (void)d; return removed_result; }
static const DevV devv={.release=(ULONG (WINAPI *)(Device*))rel,.texture=texture,.removed=removed};
static const CV cv={.release=(ULONG (WINAPI *)(Context*))rel,.map=map,.unmap=unmap,.copy_region=copy_region,.flush=flush};
static void setup(xbot_dxgi *c) { memset(c,0,sizeof(*c)); c->bounds.left=-2;c->bounds.top=3;c->bounds.right=0;c->bounds.bottom=5; c->dup=&fake_dup;c->dev=&device;c->ctx=&context; }
static int untouched(const unsigned char *p,size_t n) { size_t i; for(i=0;i<n;i++) if(p[i]!=0xa5)return 0; return 1; }
static LRESULT CALLBACK fixture_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_PAINT) {
        PAINTSTRUCT ps; HDC dc=BeginPaint(w,&ps); RECT r; HBRUSH brush;
        GetClientRect(w,&r);
        brush=CreateSolidBrush(RGB(31,127,223));
        if(brush) { FillRect(dc,&r,brush); DeleteObject(brush); }
        EndPaint(w,&ps); return 0;
    }
    return DefWindowProcW(w,msg,wp,lp);
}
/* Verify every sampled point, not only corners: a small topmost overlay can
 * intersect the ROI without covering its corners. This is a best-effort desktop
 * check, not an atomic guarantee against external display changes. */
static int fixture_visible(HWND win,RECT roi) {
    LONG x,y; CURSORINFO ci; ci.cbSize=sizeof(ci);
    if(GetCursorInfo(&ci) && (ci.flags&CURSOR_SHOWING) &&
       ci.ptScreenPos.x>=roi.left-64 && ci.ptScreenPos.x<roi.right+64 &&
       ci.ptScreenPos.y>=roi.top-64 && ci.ptScreenPos.y<roi.bottom+64) return 0;
    for(y=roi.top;y<roi.bottom;y++) for(x=roi.left;x<roi.right;x++) {
        POINT p={x,y}; if(WindowFromPoint(p)!=win) return 0;
    }
    return 1;
}
static int controlled_test(int child_argc,char **child_argv) {
    const wchar_t *cls=L"xbot_dxgi_owned_fixture"; WNDCLASSW wc; HWND win=NULL,active;
    RECT bounds,client,roi; POINT p; MSG msg; unsigned char pixels[16*16*4];
    xbot_dxgi *capture=NULL; xbot_dxgi_error e; xbot_dxgi_status s; int i,ok=0;
    SetProcessDPIAware(); memset(&wc,0,sizeof(wc)); wc.lpfnWndProc=fixture_proc;
    wc.hInstance=GetModuleHandleW(NULL); wc.lpszClassName=cls;
    if(!RegisterClassW(&wc)) { fprintf(stderr,"controlled: class registration failed\n"); return 2; }
    s=xbot_dxgi_open(0,0,&capture,&e);
    if(s!=XBOT_DXGI_OK || xbot_dxgi_bounds(capture,&bounds,&e)!=XBOT_DXGI_OK ||
       (int64_t)bounds.right-bounds.left<100 || (int64_t)bounds.bottom-bounds.top<100) {
        fprintf(stderr,"controlled: output unavailable (status %d hr %lx)\n",(int)s,(unsigned long)e.hresult); goto done;
    }
    active=GetForegroundWindow();
    win=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,cls,L"xbot DXGI fixture",
        WS_POPUP,bounds.left+32,bounds.top+32,64,64,NULL,NULL,wc.hInstance,NULL);
    if(!win) { fprintf(stderr,"controlled: window creation failed\n"); goto done; }
    ShowWindow(win,SW_SHOWNOACTIVATE); UpdateWindow(win); GdiFlush();
    GetClientRect(win,&client); p.x=client.left; p.y=client.top;
    if(!ClientToScreen(win,&p) || GetForegroundWindow()!=active) { fprintf(stderr,"controlled: foreground/coordinates changed\n"); goto done; }
    roi.left=p.x+24; roi.top=p.y+24; roi.right=roi.left+16; roi.bottom=roi.top+16;
    for(i=0;i<30;i++) {
        while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        if(!fixture_visible(win,roi) || GetForegroundWindow()!=active) {
            fprintf(stderr,"controlled: fixture occluded or foreground changed; skipped\n"); goto done;
        }
        InvalidateRect(win,NULL,FALSE); UpdateWindow(win); GdiFlush();
        s=xbot_dxgi_capture(capture,roi,100,pixels,sizeof(pixels),16*4,&e);
        if(s==XBOT_DXGI_OK) {
            size_t j; ok=1;
            for(j=0;j<sizeof(pixels);j+=4) if(pixels[j]!=31 || pixels[j+1]!=127 || pixels[j+2]!=223 || pixels[j+3]!=255) { ok=0; break; }
            if(ok) break;
        } else if(s!=XBOT_DXGI_TIMEOUT && s!=XBOT_DXGI_BUSY) {
            fprintf(stderr,"controlled: capture status %d hr %lx\n",(int)s,(unsigned long)e.hresult); goto done;
        }
        Sleep(50);
    }
    if(!ok) fprintf(stderr,"controlled: expected fixture pixels not observed\n");
    else puts("controlled DXGI owned-window pixel comparison passed");
    if(ok && child_argc) {
        char cmd[8192], value[32]; size_t used=0; STARTUPINFOA si; PROCESS_INFORMATION pi; DWORD started;
        xbot_dxgi_close(capture); capture=NULL;
        for(i=0;i<child_argc;i++) {
            int n;
            if(strchr(child_argv[i],'\"')) { ok=0; goto done; }
            n=snprintf(cmd+used,sizeof(cmd)-used,"%s\"%s\"",i?" ":"",child_argv[i]);
            if(n<0 || (size_t)n>=sizeof(cmd)-used) { ok=0; goto done; }
            used+=(size_t)n;
        }
        snprintf(value,sizeof(value),"%ld",(long)roi.left); SetEnvironmentVariableA("XBOT_DXGI_FIXTURE_X",value);
        snprintf(value,sizeof(value),"%ld",(long)roi.top); SetEnvironmentVariableA("XBOT_DXGI_FIXTURE_Y",value);
        memset(&si,0,sizeof(si)); si.cb=sizeof(si); memset(&pi,0,sizeof(pi));
        if(!CreateProcessA(NULL,cmd,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi)) { fprintf(stderr,"controlled: child launch failed\n"); ok=0; goto done; }
        started=GetTickCount();
        for(;;) {
            DWORD state=WaitForSingleObject(pi.hProcess,20);
            while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            if(!fixture_visible(win,roi) || GetForegroundWindow()!=active || (DWORD)(GetTickCount()-started)>30000) {
                TerminateProcess(pi.hProcess,2); WaitForSingleObject(pi.hProcess,1000); ok=0; break;
            }
            if(state==WAIT_OBJECT_0) { DWORD code=1; GetExitCodeProcess(pi.hProcess,&code); ok=(code==0); break; }
            if(state!=WAIT_TIMEOUT) { ok=0; break; }
            InvalidateRect(win,NULL,FALSE); UpdateWindow(win); GdiFlush();
        }
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        if(!ok) fprintf(stderr,"controlled: child failed or fixture became unsafe\n");
    }
 done:
    if(win) DestroyWindow(win);
    xbot_dxgi_close(capture); UnregisterClassW(cls,wc.hInstance);
    return ok?0:2;
}
int main(int argc,char **argv) {
    xbot_dxgi c; xbot_dxgi_error e; RECT r,small; unsigned char dst[24]; xbot_dxgi *out=(xbot_dxgi*)1;
    if(argc>1 && strcmp(argv[1],"--controlled")!=0) { fprintf(stderr,"usage: windows_dxgi_test [--controlled [program args...]]\n"); return 2; }
    resource.v=&rv; source_tex.v=&tv;stage_tex.v=&tv;fake_dup.v=&dv;device.v=&devv;context.v=&cv; setup(&c); r=c.bounds;
    small=r; small.left=-1;small.top=4;
    CHECK(xbot_dxgi_open(0,0,NULL,&e)==XBOT_DXGI_ARGUMENT);
    CHECK(xbot_dxgi_open(0xffffffffu,0,&out,&e)!=XBOT_DXGI_OK && out==NULL);
    CHECK(xbot_dxgi_bounds(&c,&r,&e)==XBOT_DXGI_OK && r.left==-2);
    memset(dst,0xa5,sizeof(dst));
    CHECK(xbot_dxgi_capture(&c,r,1001,dst,sizeof(dst),12,&e)==XBOT_DXGI_ARGUMENT);
    CHECK(xbot_dxgi_capture(&c,r,0,dst,19,12,&e)==XBOT_DXGI_BUFFER && untouched(dst,sizeof(dst)));
    CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),SIZE_MAX,&e)==XBOT_DXGI_BUFFER && untouched(dst,sizeof(dst)));
    CHECK(xbot_dxgi_capture(&c,r,0,(void*)(UINTPTR_MAX-2),sizeof(dst),12,&e)==XBOT_DXGI_BUFFER);
    { RECT bad=r; bad.left--; CHECK(xbot_dxgi_capture(&c,bad,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_BOUNDS && untouched(dst,sizeof(dst))); }
    CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_OK);
    CHECK(dst[0]==1 && dst[1]==2 && dst[2]==3 && dst[3]==255 && dst[4]==4 && dst[7]==255);
    CHECK(dst[8]==0xa5 && dst[12]==7 && dst[13]==8 && dst[14]==9 && dst[16]==10 && dst[19]==255 && dst[20]==0xa5);
    CHECK(ends==1 && maps==1 && unmaps==1 && creates==1 && copies==1 && flushes==1);
    memset(dst,0xa5,sizeof(dst)); map_result=(HRESULT)STILL;
    CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_BUSY && c.pending && ends==2 && creates==1 && untouched(dst,sizeof(dst)));
    CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_BUSY && acquires==2 && maps==2);
    acquisition=(HRESULT)TIMEOUT;
    CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_BUSY && c.pending && acquires==2 && untouched(dst,sizeof(dst)));
    map_result=0;
    CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_OK && !c.pending && acquires==2 && ends==2 && creates==1);
    memset(dst,0xa5,sizeof(dst));
    CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_TIMEOUT && untouched(dst,sizeof(dst)));
    acquisition=0; busy_count=2; CHECK(xbot_dxgi_capture(&c,small,100,dst,sizeof(dst),4,&e)==XBOT_DXGI_OK && busy_count==0 && creates==2 && dst[0]==10 && dst[1]==11 && dst[2]==12 && dst[3]==255);
    CHECK(last_box.left==1 && last_box.top==1 && last_box.right==2 && last_box.bottom==2 && last_box.back==1);
    memset(dst,0xa5,sizeof(dst)); bad_pitch=1;
    CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && untouched(dst,sizeof(dst)) && !c.pending); bad_pitch=0;
    null_data=1; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && untouched(dst,sizeof(dst)) && !c.pending); null_data=0;
    removed_result=E_FAIL; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && e.hresult==E_FAIL && untouched(dst,sizeof(dst))); removed_result=0;
    query_result=S_FALSE; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && e.hresult==E_FAIL && untouched(dst,sizeof(dst))); query_result=0;
    null_texture=1; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && e.hresult==E_FAIL && untouched(dst,sizeof(dst))); null_texture=0;
    map_result=S_FALSE; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && e.hresult==E_FAIL && untouched(dst,sizeof(dst))); map_result=0;
    acquisition=S_FALSE; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && e.hresult==E_FAIL && untouched(dst,sizeof(dst))); acquisition=0;
    null_resource=1; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && untouched(dst,sizeof(dst))); null_resource=0;
    format=28; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_UNSUPPORTED && untouched(dst,sizeof(dst))); format=87;
    end_result=E_FAIL; CHECK(xbot_dxgi_capture(&c,small,0,dst,sizeof(dst),4,&e)==XBOT_DXGI_SYSTEM && c.dup==NULL && untouched(dst,sizeof(dst)));
    setup(&c); end_result=0; null_stage=1; CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_SYSTEM && e.hresult==E_FAIL && untouched(dst,sizeof(dst))); null_stage=0;
    map_result=(HRESULT)LOST; end_result=0; CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_ACCESS_LOST && c.dup==NULL && untouched(dst,sizeof(dst)));
    setup(&c); map_result=0; acquisition=(HRESULT)LOST; CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_ACCESS_LOST && c.dup==NULL && untouched(dst,sizeof(dst)));
    setup(&c); acquisition=0; map_result=(HRESULT)STILL; CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_BUSY && c.pending); c.adapter=0xffffffffu; CHECK(xbot_dxgi_reset(&c,&e)!=XBOT_DXGI_OK && !c.pending && !c.stage && !c.dup);
    setup(&c); map_result=0; texture_result=S_FALSE; CHECK(xbot_dxgi_capture(&c,r,0,dst,sizeof(dst),12,&e)==XBOT_DXGI_SYSTEM && e.hresult==E_FAIL && untouched(dst,sizeof(dst))); cleanup(&c); texture_result=0;
    CHECK(xbot_dxgi_bounds(&c,&r,&e)==XBOT_DXGI_ACCESS_LOST && releases>0);
    puts("DXGI synthetic state and SDK ABI tests passed");
    if(argc>=2) return controlled_test(argc-2,argv+2);
    return 0;
}
