#ifndef XIDE_FORM_PREVIEW_H
#define XIDE_FORM_PREVIEW_H
#include "designer/uid/uidesign.h"

enum { XIDE_FORM_PREVIEW_MIN_SIZE=8, XIDE_FORM_PREVIEW_MAX_SIZE=4096 };

/* A zero pair uses the form's authored size. */
int xideFormPreviewLaunch(const uid_document* document,const char* assetDirectory,
                          int width,int height);
int xideFormPreviewCommand(int argc,char** argv);

#endif
