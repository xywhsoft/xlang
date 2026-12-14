#ifndef XIDE_FORM_VIEW_H
#define XIDE_FORM_VIEW_H

#include "app/xide_app.h"

int xideFormViewPath(const char* path);
int xideFormImportAction(xide_app*, int action);
int xideFormViewShow(xide_app* app, xide_document* document);
xui_widget xideFormViewFocus(const xide_document* document);
int xideFormViewIsDesign(const xide_document* document);
void xideFormViewStatus(const xide_document* document, char* text, size_t capacity);
int xideFormViewCanLeave(xide_app*, xide_document* next);
int xideFormAction(xide_app*, int action);
int xideFormActionAvailable(xide_app*, int action);
int xideFormActionChecked(xide_app*, int action);
int xideFormViewsHasModal(const xide_app*);
int xideFormViewFlush(xide_document* document, xide_model_error* error);
int xideFormViewSave(xide_app* app, xide_document* document, xide_model_error* error);
int xideFormViewCopyAs(xide_app*, xide_document*, const char* destination, xide_model_error*);
int xideFormCheckProjectFile(xide_app*, const char* path, xide_model_error*);
int xideFormViewUndo(xide_document* document, int redo);
void xideFormViewsPoll(xide_app* app);
void xideFormViewsAfterLayout(xide_app* app);
int xideFormViewsRestoreStacking(xui_widget root, xui_rect_t content, void* user);
void xideFormViewClose(xide_app* app, xide_document* document);

#endif
