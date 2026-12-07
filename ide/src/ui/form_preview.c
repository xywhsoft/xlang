#define _WIN32_WINNT 0x0601
#include "ui/form_preview.h"
#include "designer/uid/uidesign_xui.h"
#include "platform/file_io.h"
#include "platform/path.h"
#include "platform/window_state.h"
#include "services/ui_font.h"
#include "xge.h"
#include "xrt.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

enum { PREVIEW_PATH_BYTES=131072 };

typedef struct preview_packet {
    uint32_t documentBytes, directoryBytes;
    int32_t width, height;
} preview_packet;

typedef struct form_preview {
    uid_context* registry;
    uid_document* document;
    uid_preview* scene;
    xui_context context;
    xui_proxy_t proxy;
    xui_widget host;
    xui_font font;
    xui_surface target;
    const char* assets;
    const char* screenshot;
    int width,height,frames,limit;
    int offscreenWidth,offscreenHeight;
} form_preview;

static int launchPreviewProcess(HANDLE mapping,size_t bytes)
{
    wchar_t exe[32768],command[128];
    DWORD length=GetModuleFileNameW(NULL,exe,(DWORD)(sizeof(exe)/sizeof(*exe)));
    if (!length || length>=sizeof(exe)/sizeof(*exe)) return 0;
    if (swprintf(command,sizeof(command)/sizeof(*command),L"xlang_ide.exe --form-preview-memory %llu %llu",
                 (unsigned long long)(uintptr_t)mapping,(unsigned long long)bytes)<0) return 0;
    SIZE_T listBytes=0;
    InitializeProcThreadAttributeList(NULL,1,0,&listBytes);
    STARTUPINFOEXW startup={.StartupInfo.cb=sizeof(startup)};
    startup.lpAttributeList=malloc(listBytes);
    if (!startup.lpAttributeList) return 0;
    PROCESS_INFORMATION child={0};
    int ready=InitializeProcThreadAttributeList(startup.lpAttributeList,1,0,&listBytes);
    int started=ready && UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                    &mapping,sizeof(mapping),NULL,NULL) &&
        CreateProcessW(exe,command,NULL,NULL,TRUE,EXTENDED_STARTUPINFO_PRESENT,NULL,NULL,&startup.StartupInfo,&child);
    if (started) {
        CloseHandle(child.hThread);
        CloseHandle(child.hProcess);
    }
    if (ready) DeleteProcThreadAttributeList(startup.lpAttributeList);
    free(startup.lpAttributeList);
    return started;
}

static int validSize(int width,int height)
{
    return (!width && !height) ||
        (width>=XIDE_FORM_PREVIEW_MIN_SIZE && width<=XIDE_FORM_PREVIEW_MAX_SIZE &&
         height>=XIDE_FORM_PREVIEW_MIN_SIZE && height<=XIDE_FORM_PREVIEW_MAX_SIZE);
}

int xideFormPreviewLaunch(const uid_document* document,const char* assetDirectory,int width,int height)
{
    char* json=NULL;
    size_t length=0;
    if (!validSize(width,height) || !assetDirectory ||
        uidDocumentSerialize(document,&json,&length)!=UID_OK) return 0;
    size_t directoryBytes=strlen(assetDirectory)+1;
    int started=0;
    if (length<=UID_MAX_DOCUMENT_BYTES && directoryBytes<=PREVIEW_PATH_BYTES) {
        size_t bytes=sizeof(preview_packet)+length+directoryBytes;
        SECURITY_ATTRIBUTES inherit={.nLength=sizeof(inherit),.bInheritHandle=TRUE};
        HANDLE mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,&inherit,PAGE_READWRITE,0,(DWORD)bytes,NULL);
        if (mapping) {
            preview_packet* packet=MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,bytes);
            if (packet) {
                *packet=(preview_packet){(uint32_t)length,(uint32_t)directoryBytes,width,height};
                char* data=(char*)(packet+1);
                memcpy(data,json,length);
                memcpy(data+length,assetDirectory,directoryBytes);
                UnmapViewOfFile(packet);
                started=launchPreviewProcess(mapping,bytes);
            }
            CloseHandle(mapping);
        }
    }
    uidFree(json);
    return started;
}

static char* resolvePreviewAsset(const char* source,void* user)
{
    return xidePathResolve(((form_preview*)user)->assets,source);
}

static int resizePreview(form_preview* preview,int width,int height)
{
    xui_surface_desc_t desc={.iKind=XUI_SURFACE_KIND_TEXTURE,.iWidth=width,.iHeight=height,
        .iFormat=XUI_SURFACE_FORMAT_RGBA8,.iFlags=XUI_SURFACE_USAGE_TARGET|XUI_SURFACE_ALPHA_PREMULTIPLIED};
    xui_surface next=NULL;
    int result=preview->proxy.surfaceCreate(&preview->proxy,&next,&desc);
    if (result) return result;
    if (preview->target) preview->proxy.surfaceDestroy(&preview->proxy,preview->target);
    preview->target=next;
    preview->width=width;
    preview->height=height;
    xui_rect_t bounds={0,0,width,height};
    result=xuiInputViewport(preview->context,width,height);
    if (!result) result=xuiWidgetSetRect(preview->host,bounds);
    if (!result && preview->scene) result=xuiWidgetSetRect(uidPreviewRoot(preview->scene),bounds);
    return result;
}

static int initializePreview(form_preview* preview,int width,int height)
{
    preview->proxy=xuiProxyXge();
    int result=xuiCreate(&preview->context);
    if (!result) result=xuiSetProxy(preview->context,&preview->proxy);
    if (!result) result=xuiSetLanguage(preview->context,XUI_LANGUAGE_ZH);
    if (!result) result=xuiWidgetCreate(preview->context,&preview->host);
    if (!result) result=xuiSetRootWidget(preview->context,preview->host);
    char* fontPath=xideUiFontDefaultPath();
    if (!result && fontPath)
        result=preview->proxy.fontLoadFile(&preview->proxy,&preview->font,fontPath,18,XUI_FONT_FORMAT_TTF);
    free(fontPath);
    if (!result && preview->font) result=xuiSetDefaultFont(preview->context,preview->font);
    if (!result) result=resizePreview(preview,width,height);
    if (result) return result;

    /* Lay out this private copy before native windows and popups take their startup positions. */
    uid_id root=uidDocumentRoot(preview->document);
    const uid_change dimensions[]={{root,"width",uidNumber(width)},{root,"height",uidNumber(height)}};
    result=uidSetProperties(preview->document,dimensions,sizeof(dimensions)/sizeof(*dimensions));
    uid_snapshot* snapshot=NULL;
    if (!result) result=uidSnapshotCreate(preview->document,&snapshot);
    uid_runtime_host host={.size=sizeof(host),.user=preview,.asset_path=resolvePreviewAsset};
    if (!result) result=uidPreviewCreate(preview->registry,snapshot,preview->context,preview->host,
                                         preview->font,&host,&preview->scene);
    if (snapshot) uidSnapshotDestroy(snapshot);
    return result;
}

static int capturePreview(form_preview* preview)
{
    size_t bytes=(size_t)preview->width*(size_t)preview->height*4;
    unsigned char* pixels=malloc(bytes);
    if (!pixels) return XUI_ERROR_OUT_OF_MEMORY;
    int result=preview->proxy.surfaceReadRGBA(&preview->proxy,preview->target,pixels,preview->width*4);
    if (!result) result=xgeImageSavePNG(preview->screenshot,preview->width,preview->height,pixels,preview->width*4);
    free(pixels);
    return result;
}

static int previewFrame(void* user)
{
    form_preview* preview=user;
    int width=preview->offscreenWidth ? preview->offscreenWidth : xgeGetWidth();
    int height=preview->offscreenHeight ? preview->offscreenHeight : xgeGetHeight();
    if (width<=0 || height<=0) return XGE_OK;
    int result=xgeBegin();
    if (result) return result;
    if (!preview->scene) result=initializePreview(preview,width,height);
    else if (width!=preview->width || height!=preview->height) result=resizePreview(preview,width,height);
    if (!result) result=xuiProxyXgePumpInput(preview->context);
    if (!result) result=xuiDispatchPendingEvents(preview->context);
    if (!result) result=xuiLayout(preview->context);
    if (!result) result=xuiUpdate(preview->context,xgeGetDelta());
    const xui_rect_i_t dirty={0,0,width,height};
    const xui_rect_t rect={0,0,width,height};
    if (!result) result=preview->proxy.surfaceClear(&preview->proxy,preview->target,0xFFFFFFFFu);
    if (!result) result=xuiRender(preview->context,preview->target,&dirty,1);
    if (!result) {
        xgeClear(0xFFFFFFFFu);
        result=preview->proxy.surfaceDraw(&preview->proxy,preview->target,rect,rect,0xFFFFFFFFu,XUI_SURFACE_DRAW_SCREEN_SPACE);
    }
    int finished=!result && preview->limit && ++preview->frames==preview->limit;
    if (finished && preview->screenshot) result=capturePreview(preview);
    int end=xgeEnd();
    if (finished) xgeQuit();
    return result ? result : end;
}

static int showPreview(const char* json,size_t length,const char* assets,int width,int height,
                       int frames,int hidden,const char* screenshot)
{
    form_preview preview={.assets=assets,.limit=frames,.screenshot=screenshot};
    int result=uidContextCreate(&preview.registry);
    if (!result) result=uidXuiRegisterBuiltins(preview.registry);
    if (!result) result=uidDocumentLoad(preview.registry,json,length,&preview.document);
    int initialized=0;
    if (!result) {
        uid_value authored={0};
        uid_id root=uidDocumentRoot(preview.document);
        if (!width && uidGetProperty(preview.document,root,"width",&authored)==UID_OK) width=(int)authored.number;
        if (!height && uidGetProperty(preview.document,root,"height",&authored)==UID_OK) height=(int)authored.number;
        xge_desc_t desc={0};
        desc.iWidth=width>XIDE_FORM_PREVIEW_MIN_SIZE ? width : XIDE_FORM_PREVIEW_MIN_SIZE;
        desc.iHeight=height>XIDE_FORM_PREVIEW_MIN_SIZE ? height : XIDE_FORM_PREVIEW_MIN_SIZE;
        if (hidden) {
            /* Use the requested render size even when the native backend clamps its window. */
            preview.offscreenWidth=desc.iWidth;
            preview.offscreenHeight=desc.iHeight;
        }
        desc.sTitle="xlang IDE - 窗体预览";
        desc.iFlags=hidden ? XGE_INIT_OFFSCREEN : XGE_INIT_WINDOW|XGE_INIT_VSYNC;
        desc.iRunMode=XGE_RUN_GAME_LOOP;
        desc.iTargetFPS=30;
        result=xgeInit(&desc);
        if (!result) {
            initialized=1;
            if (!hidden) xideWindowSetApplicationIcon(xgePlatformNativeHandle());
            result=xgeRun(previewFrame,&preview);
            if (!result && (!preview.scene || (frames && preview.frames<frames))) result=XGE_ERROR;
        }
    }
    if (preview.scene) uidPreviewDestroy(preview.scene);
    if (preview.context) xuiDestroy(preview.context);
    if (preview.font) preview.proxy.fontDestroy(&preview.proxy,preview.font);
    if (preview.target) preview.proxy.surfaceDestroy(&preview.proxy,preview.target);
    if (initialized) xgeUnit();
    if (result) fprintf(stderr,"Form preview failed (%d): %s\n",result,
                        preview.registry ? uidLastError(preview.registry) : "initialization");
    if (preview.document) uidDocumentDestroy(preview.document);
    if (preview.registry) uidContextDestroy(preview.registry);
    if (result && !frames)
        MessageBoxW(NULL,L"无法加载或显示窗体预览。",L"xlang IDE",MB_OK|MB_ICONERROR);
    return result ? 1 : 0;
}

static int parseNumber(const char* argument,unsigned long long max,unsigned long long* value)
{
    if (!argument || argument[0]<'0' || argument[0]>'9') return 0;
    char* end=NULL;
    errno=0;
    *value=strtoull(argument,&end,10);
    return !errno && !*end && *value<=max;
}

static int previewMemory(int argc,char** argv)
{
    unsigned long long handle,bytes;
    if (argc!=4 || !parseNumber(argv[2],UINTPTR_MAX,&handle) || !handle ||
        !parseNumber(argv[3],UID_MAX_DOCUMENT_BYTES+PREVIEW_PATH_BYTES+sizeof(preview_packet),&bytes) ||
        bytes<sizeof(preview_packet)) return 2;
    HANDLE mapping=(HANDLE)(uintptr_t)handle;
    const preview_packet* packet=MapViewOfFile(mapping,FILE_MAP_READ,0,0,(size_t)bytes);
    CloseHandle(mapping);
    if (!packet) return 1;
    int status=2;
    if (packet->documentBytes && packet->documentBytes<=UID_MAX_DOCUMENT_BYTES &&
        packet->directoryBytes && packet->directoryBytes<=PREVIEW_PATH_BYTES &&
        validSize(packet->width,packet->height) &&
        sizeof(*packet)+(size_t)packet->documentBytes+packet->directoryBytes==bytes) {
        const char* json=(const char*)(packet+1);
        const char* assets=json+packet->documentBytes;
        if (!assets[packet->directoryBytes-1])
            status=showPreview(json,packet->documentBytes,assets,packet->width,packet->height,0,0,NULL);
    }
    UnmapViewOfFile(packet);
    return status;
}

int xideFormPreviewCommand(int argc,char** argv)
{
    if (argc<2) return -1;
    if (!strcmp(argv[1],"--form-preview-memory")) return previewMemory(argc,argv);
    if (strcmp(argv[1],"--preview-form")) return -1;
    if (argc<3) return 2;
    unsigned long long width=0,height=0,frames=0;
    int hidden=0;
    const char* screenshot=NULL;
    for (int i=3;i<argc;++i) {
        if (!strcmp(argv[i],"--size") && i+2<argc) {
            if (!parseNumber(argv[++i],XIDE_FORM_PREVIEW_MAX_SIZE,&width) || width<XIDE_FORM_PREVIEW_MIN_SIZE ||
                !parseNumber(argv[++i],XIDE_FORM_PREVIEW_MAX_SIZE,&height) || height<XIDE_FORM_PREVIEW_MIN_SIZE) return 2;
        } else if (!strcmp(argv[i],"--frames") && i+1<argc) {
            if (!parseNumber(argv[++i],10000,&frames) || !frames) return 2;
        } else if (!strcmp(argv[i],"--hidden")) hidden=1;
        else if (!strcmp(argv[i],"--screenshot") && i+1<argc) screenshot=argv[++i];
        else return 2;
    }
    if ((hidden || screenshot) && !frames) return 2;
    char* path=xidePathResolve(NULL,argv[2]);
    char* assets=path ? xidePathDirectory(path) : NULL;
    size_t length=0;
    unsigned char* json=path ? xideIoReadAllLimit(path,UID_MAX_DOCUMENT_BYTES,&length) : NULL;
    int result=json && assets ? showPreview((const char*)json,length,assets,(int)width,(int)height,(int)frames,hidden,screenshot) : 1;
    xrtFree(json);
    free(assets);
    free(path);
    return result;
}
