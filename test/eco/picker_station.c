/* Exercise the Win32 dialog implementation without touching a user's desktop.
 * Only dismiss the current process's own picker on the private test station. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define xrtMalloc malloc
#define xrtFree free
#define xrtStrDup _strdup
#include <__xl_runtime/xl_app_win.h>

static DWORD ui_thread;
static BOOL CALLBACK find_picker(HWND window, LPARAM param)
{
    DWORD owner=0;
    WCHAR type[32];
    if (GetWindowThreadProcessId(window,&owner)!=ui_thread || owner!=GetCurrentProcessId()) return TRUE;
    if (!GetClassNameW(window,type,32) || wcscmp(type,L"#32770") || !GetDlgItem(window,IDCANCEL)) return TRUE;
    *(int*)param=PostMessageW(window, WM_COMMAND, IDCANCEL, 0);
    return FALSE;
}
static DWORD WINAPI cancel_picker(void* unused)
{
    for (int i=0;i<100;++i) {
        Sleep(100);
        int sent=0;
        EnumThreadWindows(ui_thread,find_picker,(LPARAM)&sent);
        if (sent) return 0;
    }
    return 1;
}
int main(void)
{
    WCHAR desktop[128];
    DWORD size=0;
    ui_thread=GetCurrentThreadId();
    if (!GetUserObjectInformationW(GetThreadDesktop(ui_thread),UOI_NAME,desktop,sizeof(desktop),&size)
        || wcscmp(desktop,L"clipboard-test")) return 2;
    HANDLE worker=CreateThread(NULL,0,cancel_picker,NULL,0,NULL);
    if (!worker) return 3;
    char* path=xl_platform_read("pickFile");
    DWORD code=1;
    WaitForSingleObject(worker,11000);
    GetExitCodeThread(worker,&code);
    CloseHandle(worker);
    if (!path || *path || code) return 4;
    free(path);
    if (!xl_platform_write("after")) return 5;
    puts("WIN_PICK_CANCEL_OK");
    return 0;
}
