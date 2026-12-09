#ifndef XIDE_FORM_CODEGEN_H
#define XIDE_FORM_CODEGEN_H

#include "designer/uid/uidesign.h"

typedef struct xide_form_sources {
    char *designer;
    char *events;
} xide_form_sources;

/* The two outputs contain UTF-8 source and are published together on success. */
int xideFormGenerate(const uid_snapshot* snapshot, const char* stem, xide_form_sources* out);
/* Regenerate the previous table-focus output to recognize untouched generated files. */
int xideFormGenerateBeforeTableFocus(const uid_snapshot*,const char* stem,xide_form_sources*);
void xideFormSourcesClear(xide_form_sources* sources);

typedef struct xide_form_seed {
    char* document;
    xide_form_sources generated;
} xide_form_seed;

int xideFormSeedCreate(xide_form_seed* seed);
void xideFormSeedClear(xide_form_seed* seed);
const char* xideFormSeedContent(const xide_form_seed* seed, const char* path);

#endif
