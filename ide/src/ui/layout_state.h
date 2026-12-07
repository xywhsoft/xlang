#ifndef XLANG_IDE_LAYOUT_STATE_H
#define XLANG_IDE_LAYOUT_STATE_H
#include "app/xide_app.h"
xvalue* xideLayoutCapture(xide_app* app,xide_model_error* error);
int xideLayoutRestore(xide_app* app,const xvalue* state,xide_model_error* error);
xvalue* xideLayoutWithTools(const xvalue* current,const xvalue* tools);
xvalue* xideLayoutCaptureSession(xide_app*,xide_model_error*);
int xideLayoutRestoreSession(xide_app*,const xvalue*,xide_model_error*);
#endif
