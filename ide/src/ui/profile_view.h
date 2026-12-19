#ifndef XIDE_PROFILE_VIEW_H
#define XIDE_PROFILE_VIEW_H
#include "app/xide_app.h"
int xideProfileCreate(xide_app*);
void xideProfileDestroy(xide_app*);
void xideProfilePoll(xide_app*);
int xideProfileAction(xide_app*,int);
int xideProfileEnabled(xide_app*,int);
int xideProfileActive(xide_app*);
int xideProfileSmokeFrame(xide_app*);
#endif
