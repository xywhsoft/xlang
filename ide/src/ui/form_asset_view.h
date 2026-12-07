#ifndef XIDE_FORM_ASSET_VIEW_H
#define XIDE_FORM_ASSET_VIEW_H

#include "app/xide_app.h"

typedef struct xide_form_asset_view xide_form_asset_view;
typedef int (*xide_form_asset_apply_proc)(const char *path,void *user);

typedef struct xide_form_asset_desc {
    const char *title,*path,*directory,*filter,*action;
    xui_widget focus;
    size_t maxBytes;
    int image;
} xide_form_asset_desc;

int xideFormAssetViewOpen(xide_form_asset_view **,xide_app *,const xide_form_asset_desc *,xide_form_asset_apply_proc,void *);
int xideFormAssetViewIsOpen(const xide_form_asset_view *);
void xideFormAssetViewClose(xide_form_asset_view *);
void xideFormAssetViewDestroy(xide_form_asset_view *);

#endif
