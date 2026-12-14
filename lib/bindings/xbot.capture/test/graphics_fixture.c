/* Self-owned Windows graphics readback fixture. No hooks, injection or OP. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <dxgi.h>
#include <GL/gl.h>
#include <stdio.h>
#include <string.h>

#define W 64u
#define H 64u
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); goto cleanup; } } while (0)

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    return DefWindowProcW(h, m, w, l);
}
static HWND make_window(void) {
    static const WCHAR cls[] = L"xbot_capture_owned_fixture";
    WNDCLASSW wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = cls;
    if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return NULL;
    return CreateWindowW(cls, L"xbot self test", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 128, 128, NULL, NULL, wc.hInstance, NULL);
}
static int check_bgra(const unsigned char *p, unsigned pitch) {
    unsigned y, x;
    if (!p || pitch < W * 4) return 0;
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) {
        const unsigned char *q = p + (size_t)y * pitch + x * 4;
        /* Top half red, bottom half blue; alpha is not part of this test. */
        if (q[0] != (y >= H/2 ? 255 : 0) || q[1] != 0 || q[2] != (y < H/2 ? 255 : 0)) return 0;
    }
    return 1;
}
static int d3d9_test(HWND window) {
    IDirect3D9 *d3d = NULL; IDirect3DDevice9 *dev = NULL;
    IDirect3DSurface9 *back = NULL, *read = NULL;
    D3DPRESENT_PARAMETERS pp; D3DSURFACE_DESC desc; D3DLOCKED_RECT lock;
    D3DRECT top = {0,0,W,H/2}; HRESULT hr; int locked = 0, ok = 0;
    memset(&pp, 0, sizeof(pp)); memset(&lock, 0, sizeof(lock));
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = window;
    pp.BackBufferWidth = W; pp.BackBufferHeight = H; pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    d3d = Direct3DCreate9(D3D_SDK_VERSION); CHECK(d3d);
    hr = IDirect3D9_CreateDevice(d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dev);
    CHECK(SUCCEEDED(hr));
    CHECK(SUCCEEDED(IDirect3DDevice9_Clear(dev, 0, NULL, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0,0,255), 1, 0)));
    CHECK(SUCCEEDED(IDirect3DDevice9_Clear(dev, 1, &top, D3DCLEAR_TARGET, D3DCOLOR_XRGB(255,0,0), 1, 0)));
    CHECK(SUCCEEDED(IDirect3DDevice9_GetBackBuffer(dev, 0, 0, D3DBACKBUFFER_TYPE_MONO, &back)));
    CHECK(SUCCEEDED(IDirect3DSurface9_GetDesc(back, &desc)));
    CHECK(desc.Width == W && desc.Height == H && desc.Format == D3DFMT_X8R8G8B8 && desc.MultiSampleType == D3DMULTISAMPLE_NONE);
    CHECK(SUCCEEDED(IDirect3DDevice9_CreateOffscreenPlainSurface(dev, W, H, desc.Format, D3DPOOL_SYSTEMMEM, &read, NULL)));
    CHECK(SUCCEEDED(IDirect3DDevice9_GetRenderTargetData(dev, back, read)));
    CHECK(SUCCEEDED(IDirect3DSurface9_LockRect(read, &lock, NULL, D3DLOCK_READONLY))); locked = 1;
    CHECK(lock.Pitch > 0 && check_bgra((const unsigned char*)lock.pBits, (unsigned)lock.Pitch));
    CHECK(SUCCEEDED(IDirect3DSurface9_UnlockRect(read))); locked = 0;
    CHECK(SUCCEEDED(IDirect3DDevice9_Present(dev, NULL, NULL, NULL, NULL)));
    ok = 1;
cleanup:
    if (locked) IDirect3DSurface9_UnlockRect(read);
    if (read) IDirect3DSurface9_Release(read);
    if (back) IDirect3DSurface9_Release(back);
    if (dev) IDirect3DDevice9_Release(dev);
    if (d3d) IDirect3D9_Release(d3d);
    return ok;
}
static int d3d11_test(HWND window) {
    IDXGISwapChain *sc = NULL; ID3D11Device *dev = NULL; ID3D11DeviceContext *ctx = NULL;
    ID3D11Texture2D *back = NULL, *stage = NULL; ID3D11RenderTargetView *rtv = NULL;
    DXGI_SWAP_CHAIN_DESC sd; D3D11_TEXTURE2D_DESC td; D3D11_MAPPED_SUBRESOURCE map;
    D3D11_RECT rect = {0,0,W,H/2}; const FLOAT blue[] = {0,0,1,1}, red[] = {1,0,0,1};
    ID3D11DeviceContext1 *ctx1 = NULL; int mapped = 0, ok = 0; HRESULT hr;
    memset(&sd, 0, sizeof(sd)); memset(&map, 0, sizeof(map));
    sd.BufferDesc.Width=W; sd.BufferDesc.Height=H; sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count=1; sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount=1;
    sd.OutputWindow=window; sd.Windowed=TRUE; sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    hr = D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, NULL, 0,
        D3D11_SDK_VERSION, &sd, &sc, &dev, NULL, &ctx); CHECK(SUCCEEDED(hr));
    CHECK(SUCCEEDED(IDXGISwapChain_GetBuffer(sc, 0, &IID_ID3D11Texture2D, (void**)&back)));
    CHECK(SUCCEEDED(ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource*)back, NULL, &rtv)));
    ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, blue);
    CHECK(SUCCEEDED(ID3D11DeviceContext_QueryInterface(ctx, &IID_ID3D11DeviceContext1, (void**)&ctx1)));
    ID3D11DeviceContext1_ClearView(ctx1, (ID3D11View*)rtv, red, &rect, 1);
    ID3D11Texture2D_GetDesc(back, &td);
    CHECK(td.Width==W && td.Height==H && td.Format==DXGI_FORMAT_B8G8R8A8_UNORM && td.SampleDesc.Count==1);
    td.Usage=D3D11_USAGE_STAGING; td.BindFlags=0; td.CPUAccessFlags=D3D11_CPU_ACCESS_READ; td.MiscFlags=0;
    CHECK(SUCCEEDED(ID3D11Device_CreateTexture2D(dev, &td, NULL, &stage)));
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource*)stage, (ID3D11Resource*)back);
    CHECK(SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource*)stage, 0, D3D11_MAP_READ, 0, &map))); mapped=1;
    CHECK(check_bgra((const unsigned char*)map.pData, map.RowPitch));
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource*)stage, 0); mapped=0;
    CHECK(SUCCEEDED(IDXGISwapChain_Present(sc, 0, 0))); ok=1;
cleanup:
    if (mapped) ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource*)stage, 0);
    if (ctx1) ID3D11DeviceContext1_Release(ctx1);
    if (rtv) ID3D11RenderTargetView_Release(rtv);
    if (stage) ID3D11Texture2D_Release(stage);
    if (back) ID3D11Texture2D_Release(back);
    if (sc) IDXGISwapChain_Release(sc);
    if (ctx) ID3D11DeviceContext_Release(ctx);
    if (dev) ID3D11Device_Release(dev);
    return ok;
}
static int wgl_test(HWND window) {
    HDC dc = NULL; HGLRC rc = NULL; PIXELFORMATDESCRIPTOR pfd;
    unsigned char pixels[W*H*4]; unsigned x, y; int fmt, ok=0;
    GLint old_read=0, old_pack=0;
    memset(&pfd, 0, sizeof(pfd)); pfd.nSize=sizeof(pfd); pfd.nVersion=1;
    pfd.dwFlags=PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType=PFD_TYPE_RGBA; pfd.cColorBits=24; pfd.iLayerType=PFD_MAIN_PLANE;
    dc=GetDC(window); CHECK(dc); fmt=ChoosePixelFormat(dc, &pfd); CHECK(fmt);
    CHECK(SetPixelFormat(dc, fmt, &pfd)); rc=wglCreateContext(dc); CHECK(rc);
    CHECK(wglMakeCurrent(dc, rc));
    glViewport(0,0,W,H); glDisable(GL_DITHER); glDisable(GL_SCISSOR_TEST);
    glClearColor(0,0,1,1); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST); glScissor(0,H/2,W,H/2);
    glClearColor(1,0,0,1); glClear(GL_COLOR_BUFFER_BIT); glDisable(GL_SCISSOR_TEST);
    glGetIntegerv(GL_READ_BUFFER, &old_read); glGetIntegerv(GL_PACK_ALIGNMENT, &old_pack);
    glReadBuffer(GL_BACK); glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0,0,W,H,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    glReadBuffer((GLenum)old_read); glPixelStorei(GL_PACK_ALIGNMENT, old_pack);
    CHECK(glGetError() == GL_NO_ERROR);
    for (y=0; y<H; ++y) for (x=0; x<W; ++x) {
        const unsigned char *p=pixels+((size_t)y*W+x)*4;
        /* OpenGL readback starts at bottom. */
        CHECK(p[0] == (y>=H/2 ? 255 : 0) && p[1]==0 && p[2]==(y<H/2 ? 255 : 0));
    }
    CHECK(SwapBuffers(dc)); ok=1;
cleanup:
    if (rc) { wglMakeCurrent(NULL,NULL); wglDeleteContext(rc); }
    if (dc) ReleaseDC(window,dc);
    return ok;
}
int main(void) {
    HWND window; int d9, d11, gl;
    /* Each backend gets a fresh owned window; pixel format is set only once. */
    window=make_window(); if (!window) return 2; d9=d3d9_test(window); DestroyWindow(window);
    window=make_window(); if (!window) return 2; d11=d3d11_test(window); DestroyWindow(window);
    window=make_window(); if (!window) return 2; gl=wgl_test(window); DestroyWindow(window);
    UnregisterClassW(L"xbot_capture_owned_fixture", GetModuleHandleW(NULL));
    printf("D3D9=%s D3D11-WARP=%s WGL=%s\n",d9?"PASS":"FAIL",d11?"PASS":"FAIL",gl?"PASS":"FAIL");
    return (d9 && d11 && gl) ? 0 : 1;
}
