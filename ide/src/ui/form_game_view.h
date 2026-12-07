#ifndef XIDE_FORM_GAME_VIEW_H
#define XIDE_FORM_GAME_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uid_game.h"

enum { XIDE_GAME_JOYSTICK, XIDE_GAME_SLOTS, XIDE_GAME_SELECTION };
typedef struct xide_form_game_view xide_form_game_view;
int xideFormGameViewOpen(xide_form_game_view **owner,xide_app *app,uid_document *model,uid_id node,
                         int part,const char *form_path,xui_widget focus,int slot);
int xideFormGameViewIsOpen(const xide_form_game_view *view);
void xideFormGameViewDestroy(xide_form_game_view *view);

#endif
