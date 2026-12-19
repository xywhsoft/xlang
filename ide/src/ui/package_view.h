#ifndef XIDE_PACKAGE_VIEW_H
#define XIDE_PACKAGE_VIEW_H
#include "app/xide_app.h"

int xidePackageCreate(xide_app*);
int xidePackageCanOpen(xide_app*);
int xidePackageOpen(xide_app*);
int xidePackageIsOpen(xide_app*);
xui_widget xidePackageWindow(xide_app*);
void xidePackageLayout(xide_app*);
void xidePackagePoll(xide_app*);
void xidePackageStop(xide_app*);
void xidePackageDestroy(xide_app*);
int xidePackageSmokeFrame(xide_app*);
#endif
