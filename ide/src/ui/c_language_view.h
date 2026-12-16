#ifndef XIDE_C_LANGUAGE_VIEW_H
#define XIDE_C_LANGUAGE_VIEW_H
#include "app/xide_app.h"
struct xide_c_completion_job;
/* Borrowed until the next UI dispatch. Epoch invalidates tokens on any edit. */
struct xide_c_completion_job* xideCLanguageViewCompletion(xide_app* app,uint64_t* epoch);
int xideCLanguageViewCreate(xide_app* app);
void xideCLanguageViewStop(xide_app* app);
void xideCLanguageViewDestroy(xide_app* app);
void xideCLanguageViewReset(xide_app* app);
void xideCLanguageViewPoll(xide_app* app);
int xideCLanguageViewCanCheck(xide_app* app);
int xideCLanguageViewCanQuery(xide_app* app,int query);
int xideCLanguageViewCanCancel(xide_app* app);
int xideCLanguageViewAction(xide_app* app,int action);
int xideCLanguageViewBindEditor(xide_app* app,xui_widget editor);
int xideCLanguageViewHintOpen(xide_app* app);
size_t xideCLanguageViewDiagnosticCount(xide_app* app);
const char* xideCLanguageViewMessage(xide_app* app);
#endif
