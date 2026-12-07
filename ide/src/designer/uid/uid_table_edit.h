#ifndef UID_TABLE_EDIT_H
#define UID_TABLE_EDIT_H

#include "uidesign.h"

#define UID_MAX_TABLE_EDITORS 128
#define UID_MAX_TABLE_EDITOR_ITEMS 32

enum { UID_EDIT_ALPHA=1, UID_EDIT_DATE_MODE=2, UID_EDIT_SECONDS=4, UID_EDIT_DATE_MIN=8,
       UID_EDIT_DATE_MAX=16, UID_EDIT_SPAN=32, UID_EDIT_SELECTED=64, UID_EDIT_USE_VALUE=128,
       UID_EDIT_SELECTED_VALUE=256 };

typedef struct uid_table_editor_choice {
    char *text;
    int value, enabled;
} uid_table_editor_choice;

typedef struct uid_table_editor_rule {
    int row, column, type; /* Stable IDs, zero for any row/column; -1 for any type. */
    uid_table_editor_numbers numbers;
    unsigned present;
    int alpha, date_mode, seconds, selected, use_value, selected_value;
    int64_t date_minimum, date_maximum, span;
    char *action, *filter, *format, *separator;
    int choice_count, palette_count;
    uid_table_editor_choice choices[UID_MAX_TABLE_EDITOR_ITEMS];
    uint32_t palette[UID_MAX_TABLE_EDITOR_ITEMS];
} uid_table_editor_rule;

typedef struct uid_table_editor_rules {
    int count;
    uid_table_editor_rule items[UID_MAX_TABLE_EDITORS];
} uid_table_editor_rules;

int uidTableEditorNumbersValid(const uid_table_editor_numbers *numbers);
int uidTableEditorRulesRead(const char *json, uid_table_editor_rules *rules);
int uidTableEditorRulesWrite(const uid_table_editor_rules *rules, char **out);
int uidTableEditorRuleCopy(const uid_table_editor_rule *source,uid_table_editor_rule *out);
int uidTableEditorRuleValid(const uid_table_editor_rule *rule);
void uidTableEditorRuleClear(uid_table_editor_rule *rule);
void uidTableEditorRulesClear(uid_table_editor_rules *rules);

#endif
