#pragma once
#include <__xl_runtime/xrt_decl.h>

#ifdef __cplusplus
extern "C" {
#endif

const char *xl_icu_version(void);
const char *xl_icu_script(int codepoint);
void *xl_icu_transform(xstrview text, int mode, const char *locale);
void *xl_icu_segments(xstrview text, int kind, const char *locale, int base);
void *xl_icu_collator(const char *locale, int strength, int numeric);
int xl_icu_compare(void *collator, xstrview left, xstrview right);
void *xl_icu_key(void *collator, xstrview text);
void *xl_icu_find(void *collator, xstrview input, xstrview pattern, int overlap, int limit);
void *xl_icu_number(double value, long long exact, int integral, int style, const char *locale, const char *currency);
void *xl_icu_date(long long millis, const char *pattern, const char *locale, const char *zone);
void xl_icu_close(void *result);
const char *xl_icu_error(void *result);
xstrview xl_icu_text(void *result);
xbytesview xl_icu_data(void *result);
int xl_icu_count(void *result);
int xl_icu_range(void *result, int index, int *start, int *end);
xstrview xl_icu_piece(void *result, int index);

#ifdef __cplusplus
}
#endif
