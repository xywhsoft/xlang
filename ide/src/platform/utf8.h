#ifndef XLANG_IDE_PLATFORM_UTF8_H
#define XLANG_IDE_PLATFORM_UTF8_H
#include "app_xrt.h"
#ifdef _WIN32
#include <windows.h>
/* Fixed-size validators use an INT_MAX-or-smaller view on this platform. */
#define xidePlatformUtf8(text,length) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,(int)(length),NULL,0)
#else
static inline int xidePlatformUtf8(const char* text,size_t length)
{ return xrtUtf8Valid((xstrview){text,length},NULL); }
#endif
#endif
