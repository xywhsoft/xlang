#ifndef XIDE_FORM_SECTIONS_VIEW_H
#define XIDE_FORM_SECTIONS_VIEW_H

#include "app/xide_app.h"
#include "designer/uid/uidesign.h"

typedef struct xide_form_sections_view xide_form_sections_view;
int xideFormSectionsViewOpen(xide_form_sections_view**, xide_app*, uid_document*, uid_id, int,
                             const char* formPath, xui_widget focus, int sectionId);
int xideFormSectionsViewIsOpen(const xide_form_sections_view*);
void xideFormSectionsViewDestroy(xide_form_sections_view*);

#endif
