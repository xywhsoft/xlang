#ifndef XIDE_FORM_LAYOUT_VIEW_H
#define XIDE_FORM_LAYOUT_VIEW_H
#include "app/xide_app.h"
#include "designer/uid/uid_layout.h"

typedef struct xide_form_layout_view xide_form_layout_view;
int xideFormLayoutViewOpen(xide_form_layout_view **,xide_app *,uid_document *,uid_id,int,xui_widget focus,int track);
int xideFormLayoutViewIsOpen(const xide_form_layout_view *);
void xideFormLayoutViewDestroy(xide_form_layout_view *);

typedef struct xide_form_slot_view xide_form_slot_view;
int xideFormSlotViewOpen(xide_form_slot_view **,xide_app *,uid_document *,uid_id,
                         const uid_property_desc *,xui_widget focus);
int xideFormSlotViewIsOpen(const xide_form_slot_view *);
void xideFormSlotViewDestroy(xide_form_slot_view *);

typedef struct xide_form_child_destination {
    xui_widget choice;
    int source, count;
    uid_slot_move moves[UID_MAX_TABS_PAGES];
} xide_form_child_destination;

int xideFormChildDestinationCreate(xide_form_child_destination *,xide_app *,xui_widget form);
void xideFormChildDestinationLoad(xide_form_child_destination *,const uid_document *,uid_id,
                                  int (*slotId)(const char *));
int xideFormChildDestinationReserved(const xide_form_child_destination *,int id);
void xideFormChildDestinationUpdate(xide_form_child_destination *,int source,const int *ids,
                                    const char *const *titles,int count);
int xideFormChildDestinationStage(xide_form_child_destination *,int source);
#endif
