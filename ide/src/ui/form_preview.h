#ifndef XIDE_FORM_PREVIEW_H
#define XIDE_FORM_PREVIEW_H
#include "designer/uid/uidesign.h"

int xideFormPreviewLaunch(const uid_document* document,const char* assetDirectory);
int xideFormPreviewCommand(int argc,char** argv);

#endif
