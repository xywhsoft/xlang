/* In-process, single-threaded owned fixture only. Not a reusable hook API. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <dxgi.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "../native/frame_store.h"
#include "../../minhook/include/xlang_minhook.h"

#define W 64u
#define H 64u
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x); goto cleanup; } } while (0)
static xbc_store store;
static void *owned;
static uint64_t target, trampoline;
static int active, calls, original_calls, captured;
static HRESULT original_hr;
static BOOL original_bool;
typedef HRESULT (WINAPI *present9_fn)(IDirect3DDevice9*,const RECT*,const RECT*,HWND,const RGNDATA*);
typedef HRESULT (WINAPI *present11_fn)(IDXGISwapChain*,UINT,UINT);
typedef BOOL (WINAPI *swap_fn)(HDC);

/* Every entry point and original is invoked only by this fixture's main
 * thread. No other thread may call a patched target during install/removal. */
static void fatal_hook(const char *op, int status) {
    fprintf(stderr,"hook %s failed: %d; terminating without freeing live hook resources\n",op,status);
    fflush(stderr); ExitProcess(3);
}
static int begin_hook(void *p, void *detour, void *object) {
    int s;
    target=(uint64_t)(uintptr_t)p; owned=object; trampoline=0; calls=0; original_calls=0; captured=0;
    s=xlmh_create(target,(uint64_t)(uintptr_t)detour,&trampoline);
    if (s) { fprintf(stderr,"hook create failed: %d\n",s); return 0; }
    /* A failed enable may have left uncertain code state: do not clean up. */
    s=xlmh_enable(target); if (s) fatal_hook("enable",s);
    active=1; return 1;
}
static void end_hook(void) {
    int s;
    if (!active) return;
    /* The only target caller has returned; no concurrent or future callers. */
    s=xlmh_disable(target); if (s) fatal_hook("disable",s);
    s=xlmh_remove(target); if (s) fatal_hook("remove",s);
    active=0; owned=NULL; trampoline=0; target=0;
}
static int publish9(IDirect3DDevice9 *d) {
    IDirect3DSurface9 *b=NULL,*r=NULL; D3DSURFACE_DESC desc; D3DLOCKED_RECT lock;
    int locked=0, ok=0;
    if (FAILED(IDirect3DDevice9_GetBackBuffer(d,0,0,D3DBACKBUFFER_TYPE_MONO,&b))) goto out;
    if (FAILED(IDirect3DSurface9_GetDesc(b,&desc)) || desc.Width!=W || desc.Height!=H ||
        desc.Format!=D3DFMT_X8R8G8B8 || desc.MultiSampleType!=D3DMULTISAMPLE_NONE) goto out;
    if (FAILED(IDirect3DDevice9_CreateOffscreenPlainSurface(d,W,H,desc.Format,D3DPOOL_SYSTEMMEM,&r,NULL))) goto out;
    if (FAILED(IDirect3DDevice9_GetRenderTargetData(d,b,r))) goto out;
    if (FAILED(IDirect3DSurface9_LockRect(r,&lock,NULL,D3DLOCK_READONLY))) goto out;
    locked=1;
    if (lock.Pitch < (int)(W*4)) goto out;
    ok=xbc_publish(&store,W,H,(size_t)lock.Pitch,lock.pBits,(size_t)lock.Pitch*(H-1)+W*4)==XBC_OK;
out:
    if (locked && FAILED(IDirect3DSurface9_UnlockRect(r))) ok=0;
    if (r) IDirect3DSurface9_Release(r);
    if (b) IDirect3DSurface9_Release(b);
    return ok;
}
static int publish11(IDXGISwapChain *sc) {
    ID3D11Texture2D *b=NULL,*stage=NULL; ID3D11Device *d=NULL; ID3D11DeviceContext *ctx=NULL;
    D3D11_TEXTURE2D_DESC td; D3D11_MAPPED_SUBRESOURCE m; int mapped=0,ok=0;
    if (FAILED(IDXGISwapChain_GetBuffer(sc,0,&IID_ID3D11Texture2D,(void**)&b))) goto out;
    ID3D11Texture2D_GetDesc(b,&td);
    if (td.Width!=W || td.Height!=H || td.Format!=DXGI_FORMAT_B8G8R8A8_UNORM || td.SampleDesc.Count!=1 || td.ArraySize!=1 || td.MipLevels!=1) goto out;
    ID3D11Texture2D_GetDevice(b,&d); if (!d) goto out;
    ID3D11Device_GetImmediateContext(d,&ctx); if (!ctx) goto out;
    td.Usage=D3D11_USAGE_STAGING; td.BindFlags=0; td.CPUAccessFlags=D3D11_CPU_ACCESS_READ; td.MiscFlags=0;
    if (FAILED(ID3D11Device_CreateTexture2D(d,&td,NULL,&stage))) goto out;
    ID3D11DeviceContext_CopyResource(ctx,(ID3D11Resource*)stage,(ID3D11Resource*)b);
    if (FAILED(ID3D11DeviceContext_Map(ctx,(ID3D11Resource*)stage,0,D3D11_MAP_READ,0,&m))) goto out;
    mapped=1;
    if (m.RowPitch < W*4) goto out;
    ok=xbc_publish(&store,W,H,m.RowPitch,m.pData,(size_t)m.RowPitch*(H-1)+W*4)==XBC_OK;
out:
    if (mapped) ID3D11DeviceContext_Unmap(ctx,(ID3D11Resource*)stage,0);
    if (stage) ID3D11Texture2D_Release(stage);
    if (b) ID3D11Texture2D_Release(b);
    if (ctx) ID3D11DeviceContext_Release(ctx);
    if (d) ID3D11Device_Release(d);
    return ok;
}
static int publish_gl(void) {
    unsigned char rgba[W*H*4], bgra[W*H*4]; unsigned x,y; GLint read,pack;
    /* Only the known fresh fixture context with default pack/FBO/PBO state. */
    if (glGetError()!=GL_NO_ERROR) return 0;
    glGetIntegerv(GL_READ_BUFFER,&read); glGetIntegerv(GL_PACK_ALIGNMENT,&pack);
    glReadBuffer(GL_BACK); glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    glReadBuffer((GLenum)read); glPixelStorei(GL_PACK_ALIGNMENT,pack);
    if (glGetError()!=GL_NO_ERROR) return 0;
    for (y=0;y<H;y++) for (x=0;x<W;x++) {
        const unsigned char *p=rgba+((size_t)(H-1-y)*W+x)*4;
        unsigned char *q=bgra+((size_t)y*W+x)*4;
        q[0]=p[2]; q[1]=p[1]; q[2]=p[0]; q[3]=p[3];
    }
    return xbc_publish(&store,W,H,W*4,bgra,sizeof(bgra))==XBC_OK;
}
static HRESULT WINAPI hook9(IDirect3DDevice9 *d,const RECT *a,const RECT *b,HWND w,const RGNDATA *r) {
    calls++; if (d==owned) captured=publish9(d);
    original_calls++; original_hr=((present9_fn)(uintptr_t)trampoline)(d,a,b,w,r); return original_hr;
}
static HRESULT WINAPI hook11(IDXGISwapChain *sc,UINT sync,UINT flags) {
    calls++; if (sc==owned) captured=publish11(sc);
    original_calls++; original_hr=((present11_fn)(uintptr_t)trampoline)(sc,sync,flags); return original_hr;
}
static BOOL WINAPI hookgl(HDC dc) {
    calls++; if (dc==owned && wglGetCurrentDC()==dc && wglGetCurrentContext()) captured=publish_gl();
    original_calls++; original_bool=((swap_fn)(uintptr_t)trampoline)(dc); return original_bool;
}
static int verify(void) {
    unsigned char pixels[W*H*4]; uint64_t seen=0; unsigned w=0,h=0,x,y;
    if (calls!=1 || original_calls!=1 || !captured || xbc_snapshot(&store,pixels,sizeof(pixels),&seen,&w,&h)!=XBC_OK || w!=W || h!=H || seen!=1) return 0;
    for (y=0;y<H;y++) for (x=0;x<W;x++) {
        const unsigned char *p=pixels+((size_t)y*W+x)*4;
        if (p[0]!=(y>=H/2?255:0) || p[1]!=0 || p[2]!=(y<H/2?255:0)) return 0;
    }
    return xbc_snapshot(&store,pixels,sizeof(pixels),&seen,&w,&h)==XBC_NO_FRAME;
}
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l) { return DefWindowProcW(h,m,w,l); }
static HWND make_window(void) {
    static const WCHAR cls[]=L"xbot_owned_hook_fixture"; WNDCLASSW wc;
    memset(&wc,0,sizeof(wc)); wc.lpfnWndProc=proc; wc.hInstance=GetModuleHandleW(NULL); wc.lpszClassName=cls;
    if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return NULL;
    return CreateWindowW(cls,L"owned hook test",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,128,128,NULL,NULL,wc.hInstance,NULL);
}
static int test9(HWND window) {
    IDirect3D9 *d=NULL; IDirect3DDevice9 *dev=NULL; D3DPRESENT_PARAMETERS pp; D3DRECT top={0,0,W,H/2}; HRESULT result; int ok=0;
    xbc_init(&store); memset(&pp,0,sizeof(pp)); pp.Windowed=TRUE; pp.SwapEffect=D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow=window;
    pp.BackBufferWidth=W; pp.BackBufferHeight=H; pp.BackBufferFormat=D3DFMT_X8R8G8B8;
    d=Direct3DCreate9(D3D_SDK_VERSION); CHECK(d);
    CHECK(SUCCEEDED(IDirect3D9_CreateDevice(d,D3DADAPTER_DEFAULT,D3DDEVTYPE_HAL,window,D3DCREATE_SOFTWARE_VERTEXPROCESSING,&pp,&dev)));
    CHECK(SUCCEEDED(IDirect3DDevice9_Clear(dev,0,NULL,D3DCLEAR_TARGET,D3DCOLOR_XRGB(0,0,255),1,0)));
    CHECK(SUCCEEDED(IDirect3DDevice9_Clear(dev,1,&top,D3DCLEAR_TARGET,D3DCOLOR_XRGB(255,0,0),1,0)));
    CHECK(begin_hook((void*)dev->lpVtbl->Present,(void*)hook9,dev));
    result=IDirect3DDevice9_Present(dev,NULL,NULL,NULL,NULL); CHECK(SUCCEEDED(result) && result==original_hr);
    CHECK(verify()); ok=1;
cleanup:
    end_hook(); if (dev) IDirect3DDevice9_Release(dev); if (d) IDirect3D9_Release(d); xbc_close(&store); return ok;
}
static int test11(HWND window) {
    IDXGISwapChain *sc=NULL; ID3D11Device *dev=NULL; ID3D11DeviceContext *ctx=NULL; ID3D11DeviceContext1 *ctx1=NULL;
    ID3D11Texture2D *back=NULL; ID3D11RenderTargetView *rtv=NULL; DXGI_SWAP_CHAIN_DESC sd;
    D3D11_RECT rect={0,0,W,H/2}; const FLOAT blue[]={0,0,1,1},red[]={1,0,0,1}; HRESULT result; int ok=0;
    xbc_init(&store); memset(&sd,0,sizeof(sd)); sd.BufferDesc.Width=W; sd.BufferDesc.Height=H; sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count=1; sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount=1; sd.OutputWindow=window; sd.Windowed=TRUE; sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    CHECK(SUCCEEDED(D3D11CreateDeviceAndSwapChain(NULL,D3D_DRIVER_TYPE_WARP,NULL,0,NULL,0,D3D11_SDK_VERSION,&sd,&sc,&dev,NULL,&ctx)));
    CHECK(SUCCEEDED(IDXGISwapChain_GetBuffer(sc,0,&IID_ID3D11Texture2D,(void**)&back)));
    CHECK(SUCCEEDED(ID3D11Device_CreateRenderTargetView(dev,(ID3D11Resource*)back,NULL,&rtv)));
    ID3D11DeviceContext_ClearRenderTargetView(ctx,rtv,blue);
    CHECK(SUCCEEDED(ID3D11DeviceContext_QueryInterface(ctx,&IID_ID3D11DeviceContext1,(void**)&ctx1)));
    ID3D11DeviceContext1_ClearView(ctx1,(ID3D11View*)rtv,red,&rect,1);
    CHECK(begin_hook((void*)sc->lpVtbl->Present,(void*)hook11,sc));
    result=IDXGISwapChain_Present(sc,0,0); CHECK(SUCCEEDED(result) && result==original_hr); CHECK(verify()); ok=1;
cleanup:
    end_hook(); if (ctx1) ID3D11DeviceContext1_Release(ctx1); if (rtv) ID3D11RenderTargetView_Release(rtv);
    if (back) ID3D11Texture2D_Release(back);
    if (sc) IDXGISwapChain_Release(sc);
    if (ctx) ID3D11DeviceContext_Release(ctx);
    if (dev) ID3D11Device_Release(dev);
    xbc_close(&store); return ok;
}
static int testgl(HWND window) {
    HDC dc=NULL; HGLRC rc=NULL; PIXELFORMATDESCRIPTOR pfd; int fmt,ok=0; BOOL result; swap_fn swap;
    xbc_init(&store); memset(&pfd,0,sizeof(pfd)); pfd.nSize=sizeof(pfd); pfd.nVersion=1;
    pfd.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER; pfd.iPixelType=PFD_TYPE_RGBA; pfd.cColorBits=24; pfd.iLayerType=PFD_MAIN_PLANE;
    dc=GetDC(window); CHECK(dc); fmt=ChoosePixelFormat(dc,&pfd); CHECK(fmt); CHECK(SetPixelFormat(dc,fmt,&pfd));
    rc=wglCreateContext(dc); CHECK(rc); CHECK(wglMakeCurrent(dc,rc));
    glViewport(0,0,W,H); glDisable(GL_DITHER); glDisable(GL_SCISSOR_TEST); glClearColor(0,0,1,1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST); glScissor(0,H/2,W,H/2); glClearColor(1,0,0,1); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST);
    swap=(swap_fn)(uintptr_t)GetProcAddress(GetModuleHandleW(L"gdi32.dll"),"SwapBuffers"); CHECK(swap);
    CHECK(begin_hook((void*)swap,(void*)hookgl,dc)); result=swap(dc); CHECK(result && result==original_bool); CHECK(verify()); ok=1;
cleanup:
    end_hook(); if (rc) { wglMakeCurrent(NULL,NULL); wglDeleteContext(rc); } if (dc) ReleaseDC(window,dc); xbc_close(&store); return ok;
}
int main(void) {
    HWND w; int a,b,c;
    w=make_window(); if (!w) return 2; a=test9(w); DestroyWindow(w);
    w=make_window(); if (!w) return 2; b=test11(w); DestroyWindow(w);
    w=make_window(); if (!w) return 2; c=testgl(w); DestroyWindow(w);
    UnregisterClassW(L"xbot_owned_hook_fixture",GetModuleHandleW(NULL));
    printf("D3D9 hook=%s D3D11-WARP hook=%s WGL hook=%s\n",a?"PASS":"FAIL",b?"PASS":"FAIL",c?"PASS":"FAIL");
    return a && b && c ? 0 : 1;
}
