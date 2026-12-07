#ifndef UID_TABLE_EDIT_XUI_H
#define UID_TABLE_EDIT_XUI_H

#include "uid_table_edit.h"
#include "xui.h"

void uidTableEditorConfigureRule(const uid_table_editor_rule *,int native_type,xui_table_grid_editor_config_t *,xui_combobox_item_t *);
int uidTableEditorsConfigure(const uid_table_editor_rules *, const uid_table_editor_numbers *,
    int row, int column, int native_type, xui_table_grid_editor_config_t *, xui_combobox_item_t *choices);
int uidTableEditorParseDate(const char *text, int mode, int64_t *out);
int uidParseDuration(const char *text,int64_t unit,int64_t *out);
int uidTableEditorParseSpan(const char *text, int64_t *out);
void uidTableEditorFormatDate(int64_t value, int mode, char *text, size_t capacity);

#endif
