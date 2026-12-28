#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct xl_ts_tree xl_ts_tree;
int xl_ts_open(int grammar, const char *source, xl_ts_tree **out);
void xl_ts_close(xl_ts_tree *doc);
const char *xl_ts_source(xl_ts_tree *doc);
int xl_ts_has_error(xl_ts_tree *doc);
int xl_ts_edit(xl_ts_tree *doc, int start, int end, const char *replacement);
void xl_ts_changed(xl_ts_tree *doc, int index);
int xl_ts_select(xl_ts_tree *doc, int start, int end, int named);
int xl_ts_query(xl_ts_tree *doc, const char *pattern, int *offset);
int xl_ts_query_limit(xl_ts_tree *doc, const char *pattern, int limit, int *offset);
int xl_ts_next(xl_ts_tree *doc);
void xl_ts_finish(xl_ts_tree *doc);
const char *xl_ts_kind(xl_ts_tree *doc);
const char *xl_ts_capture(xl_ts_tree *doc);
const char *xl_ts_text(xl_ts_tree *doc);
int xl_ts_flags(xl_ts_tree *doc, int *pattern, int *match);
void xl_ts_span(xl_ts_tree *doc, int *start, int *end, int *row, int *column, int *last_row, int *last_column);

#ifdef __cplusplus
}
#endif
