#pragma once
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include "xui.h"

/* Desktops share a clipboard. Create the test desktop only after switching
 * this process to a new, private window station. */
static int isolateClipboard(void)
{
    HWINSTA station=CreateWindowStationW(NULL,0,WINSTA_ALL_ACCESS,NULL);
    if (!station) return 0;
    if (SetProcessWindowStation(station)) return 1;
    CloseWindowStation(station);
    return 0;
}

static int clipboardEquals(xui_context context,const char* expected)
{
    size_t bytes=strlen(expected)+1;
    char* text=calloc(bytes+1,1);
    if (!text) return 0;
    int okay=xuiClipboardGetText(context,text,(int)bytes)>=0 && !strcmp(text,expected);
    free(text);
    return okay;
}
