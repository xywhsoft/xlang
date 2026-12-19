#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

/* OPENFILENAMEW layout. The embedded Win32 headers omit commdlg.h. */
typedef struct XL_FileDialog {
    DWORD size;
    HWND owner;
    HINSTANCE instance;
    const WCHAR* filter;
    WCHAR* customFilter;
    DWORD maxFilter, index;
    WCHAR* file;
    DWORD capacity;
    WCHAR* titleBuffer;
    DWORD titleCapacity;
    const WCHAR *initialDir, *title;
    DWORD flags;
    WORD offset, extension;
    const WCHAR* defaultExt;
    LPARAM data;
    void* hook;
    const WCHAR* templateName;
    void* reserved;
    DWORD reservedCount, extendedFlags;
} XL_FileDialog;

static int xl_platform_has(const char* key)
{
    return !strcmp(key,"clipboardText") || !strcmp(key,"setClipboardText") || !strcmp(key,"pickFile");
}

static char* xl_win_text(const WCHAR* text)
{
    int size=WideCharToMultiByte(CP_UTF8,0,text,-1,NULL,0,NULL,NULL);
    if (!size) return NULL;
    char* buffer=xrtMalloc((size_t)size);
    if (buffer && !WideCharToMultiByte(CP_UTF8,0,text,-1,buffer,size,NULL,NULL)) {
        xrtFree(buffer);
        buffer=NULL;
    }
    return buffer;
}

static char* xl_win_pick(void)
{
    /* LOAD_LIBRARY_SEARCH_SYSTEM32, no dependency on a host import library. */
    HMODULE module=LoadLibraryExW(L"comdlg32.dll",NULL,0x800);
    if (!module) return NULL;
    typedef BOOL (WINAPI *XL_Pick)(XL_FileDialog*);
    typedef DWORD (WINAPI *XL_PickError)(void);
    XL_Pick pick=(XL_Pick)GetProcAddress(module,"GetOpenFileNameW");
    XL_PickError error=(XL_PickError)GetProcAddress(module,"CommDlgExtendedError");
    char* result=NULL;
    XL_FileDialog dialog={0};
    dialog.size=sizeof(dialog);
    dialog.capacity=32768;
    dialog.file=xrtMalloc(dialog.capacity*sizeof(WCHAR));
    /* FILEMUSTEXIST | PATHMUSTEXIST | NOCHANGEDIR | EXPLORER | HIDEREADONLY */
    dialog.flags=0x1000|0x800|8|0x80000|4;
    if (dialog.file && pick && error) {
        dialog.file[0]=0;
        if (pick(&dialog)) result=xl_win_text(dialog.file);
        else if (!error()) result=xrtStrDup("");
    }
    xrtFree(dialog.file);
    FreeLibrary(module);
    return result;
}

/* Resolve user32 through the system loader for embedded and AOT runtimes. */
typedef struct XL_Clipboard {
    HMODULE lib;
    BOOL (WINAPI *open)(HWND);
    BOOL (WINAPI *close)(void);
    BOOL (WINAPI *empty)(void);
    BOOL (WINAPI *available)(UINT);
    HANDLE (WINAPI *get)(UINT);
    HANDLE (WINAPI *set)(UINT,HANDLE);
    HWND (WINAPI *create)(DWORD,const WCHAR*,const WCHAR*,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,void*);
    BOOL (WINAPI *destroy)(HWND);
} XL_Clipboard;

static int xl_win_api(XL_Clipboard* w)
{
    w->lib=LoadLibraryExW(L"user32.dll",NULL,0x800);
    if (!w->lib) return 0;
    w->open=(BOOL (WINAPI *)(HWND))GetProcAddress(w->lib,"OpenClipboard");
    w->close=(BOOL (WINAPI *)(void))GetProcAddress(w->lib,"CloseClipboard");
    w->empty=(BOOL (WINAPI *)(void))GetProcAddress(w->lib,"EmptyClipboard");
    w->available=(BOOL (WINAPI *)(UINT))GetProcAddress(w->lib,"IsClipboardFormatAvailable");
    w->get=(HANDLE (WINAPI *)(UINT))GetProcAddress(w->lib,"GetClipboardData");
    w->set=(HANDLE (WINAPI *)(UINT,HANDLE))GetProcAddress(w->lib,"SetClipboardData");
    w->create=(HWND (WINAPI *)(DWORD,const WCHAR*,const WCHAR*,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,void*))
        GetProcAddress(w->lib,"CreateWindowExW");
    w->destroy=(BOOL (WINAPI *)(HWND))GetProcAddress(w->lib,"DestroyWindow");
    if (w->open && w->close && w->empty && w->available && w->get && w->set && w->create && w->destroy) return 1;
    FreeLibrary(w->lib);
    return 0;
}

static char* xl_platform_read(const char* key)
{
    if (!strcmp(key,"pickFile")) return xl_win_pick();
    XL_Clipboard w;
    if (strcmp(key,"clipboardText") || !xl_win_api(&w)) return NULL;
    char* result=NULL;
    if (w.open(NULL)) {
        if (!w.available(13)) result=xrtStrDup("");
        else {
            HANDLE mem=w.get(13); /* CF_UNICODETEXT */
            const WCHAR* text=mem?GlobalLock(mem):NULL;
            if (text) {
                size_t count=GlobalSize(mem)/sizeof(WCHAR);
                for (size_t i=0;i<count;++i) {
                    if (!text[i]) { result=xl_win_text(text);break; }
                }
                GlobalUnlock(mem);
            }
        }
        w.close();
    }
    FreeLibrary(w.lib);
    return result;
}

static int xl_platform_write(const char* text)
{
    XL_Clipboard w;
    int count=MultiByteToWideChar(CP_UTF8,8,text,-1,NULL,0);
    if (!count || !xl_win_api(&w)) return 0;
    int ok=0;
    HANDLE mem=GlobalAlloc(2,(size_t)count*sizeof(WCHAR)); /* GMEM_MOVEABLE */
    WCHAR* buffer=mem?GlobalLock(mem):NULL;
    if (buffer) {
        int copied=MultiByteToWideChar(CP_UTF8,8,text,-1,buffer,count);
        GlobalUnlock(mem);
        /* An owner is required before EmptyClipboard transfers the handle. */
        HWND owner=copied?w.create(0,L"STATIC",L"",0,0,0,0,0,(HWND)(LONG_PTR)-3,NULL,NULL,NULL):NULL;
        if (owner && w.open(owner)) {
            ok=w.empty() && w.set(13,mem)!=NULL;
            w.close();
        }
        if (owner) w.destroy(owner);
    }
    if (mem && !ok) GlobalFree(mem);
    FreeLibrary(w.lib);
    return ok;
}
