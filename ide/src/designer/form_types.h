#ifndef XIDE_FORM_TYPES_H
#define XIDE_FORM_TYPES_H

typedef struct xide_form_event_argument {
    const char *type, *name;
} xide_form_event_argument;

typedef struct xide_form_control {
    const char *id, *type, *factory, *textSetter, *colorSetter;
    const char *eventId, *eventSetter;
    const xide_form_event_argument *eventArguments;
    int container;
} xide_form_control;

const xide_form_control* xideFormControl(const char* id);
const xide_form_control* xideFormEventControl(const char* id,const char* event);
const char* xideFormEventSender(const xide_form_control* control);
const char* xideFormEventDefaultReturn(const xide_form_control* control);

#endif
