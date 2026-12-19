#ifndef XIDE_DEBUG_VIEW_H
#define XIDE_DEBUG_VIEW_H
#include "app/xide_app.h"
int xideDebugCreate(xide_app*);
void xideDebugDestroy(xide_app*);
void xideDebugPoll(xide_app*);
int xideDebugSmokeFrame(xide_app*);
int xideDebugAction(xide_app*,int);
int xideDebugActive(xide_app*);
int xideDebugEnabled(xide_app*,int);
int xideDebugGutter(xide_app*,xui_widget);
xvalue* xideDebugCapture(xide_app*);
void xideDebugRestore(xide_app*,const xvalue*);
#endif
